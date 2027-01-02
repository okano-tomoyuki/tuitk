/*
 * tuitk_attach.c -- 動いているアプリに、同じマシンの別の端末からつなぎ、コマンドを実行する
 *
 * アプリ側:
 *   tuitk::attach listen 名前 ?-auth password|none|generate? ?-password パスワード?
 *   tuitk::attach stop
 *   tuitk::attach detach        表示側を、端末を戻すまで待って切り離す(待ち受けは続ける)。いたかどうかを返す
 *   tuitk::attach status        {listening 0|1 name 名前 attached 0|1 auth 方式}
 * つなぐ側(終わるまで待つ):
 *   tuitk::attach list          このユーザーが待ち受けている名前
 *   tuitk::attach connect 名前  {ハンドル 言語 認証の方式 アプリの名前}
 *   tuitk::attach login ハンドル パスワード
 *   tuitk::attach send ハンドル ソース    {ok|error 出力 続きが要るか}
 *   tuitk::attach view ハンドル ?-takeover?   表示側になる(端末を使う)。ほかの表示側がいれば{viewing 秒数}を返す
 *   tuitk::attach disconnect ハンドル
 *   tuitk::attach secret 案内   端末から表示せずに読む(パスワード)
 *   tuitk::attach ask 案内      標準エラーに尋ね、端末から1行読む(Windowsではまだ使えない)
 *   tuitk::attach terminal      標準入力と標準出力が端末なら1
 *
 * やり取りは「種類 長さ\n中身」の並び(中身はUTF-8)。
 *   アプリ → HELLO {tuitk-attach 1 言語 認証の方式 アプリの名前}、BUSY 理由、OK、DENY 理由、RESULT {状態 出力 続き}
 *   つなぐ側 → AUTH パスワード、EVAL ソース
 * 評価は、コンソールと同じ ::tuitk::console::evaluator で、イベントループの合間に1つずつ行う。
 * 同じユーザーかはOSに確かめる(ipc.h)。パスワードを間違えたら1秒待たせて切り、5回続いたら1分受け付けない。
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "tuitk_int.h"
#include "platform/ipc.h"
#include "platform/platform.h"
#include "backend/vtin.h"
#include "backend/vtout.h"

#define MAX_FRAME (16 * 1024 * 1024)
#define MAX_UNAUTHED 1024          /* 認証の前に受け取る中身の上限 */
#define MAX_CLIENTS 4              /* 同時に繋げる数(命令を送る相手、表示側、認証の途中のもの) */
#define LOCK_FAILURES 5
#define LOCK_SECONDS 60
#define GOODBYE_MS 1000            /* 終わるときに、表示側が端末を戻すのを待つ上限 */
#define SHOW_PASSWORD_MS 120000    /* 自動生成したパスワードを画面に出しておく時間 */

enum { AUTH_PASSWORD, AUTH_NONE };

static const char *const authNames[] = {"password", "none"};

enum { ROLE_NONE, ROLE_COMMANDS, ROLE_VIEW };

typedef struct Client {
    int serial;
    TuiIpcConn *conn;
    Tcl_DString in;
    int authed;
    int closing;                   /* 断る返事を送るのを待っている */
    int role;                      /* 最初の要求(EVALかVIEW)で決まる */
    Tcl_Time lastInput;            /* 表示側: 最後に入力が届いた(繋いだ)時刻 */
} Client;

static struct {
    App *app;
    TuiIpcServer *server;
    char name[48];
    int auth;
    char password[256];
    int showPassword;              /* 自動生成したパスワードを画面に出している */
    Tcl_TimerToken hideTimer;
    int commands, display;         /* 命令を受けるか、表示側を受けるか */
    Client *clients[MAX_CLIENTS];
    Client *client;                /* 命令を送ってくる相手 */
    Client *viewer;                /* 画面を見せている相手 */
    int clientSerial;
    int failures;
    Tcl_Time lockedUntil;
    Tcl_Obj *queue;                /* 評価を待っているソース */
    int evaluating;
    Tcl_TimerToken retry;
    int exitHandler;
} S;

/* ------------------------------------------------------------ 画面の表示 */

static void UpdateNote(void)
{
    App *app = S.app;
    if (!app) {
        return;
    }
    if (S.client && S.client->authed) {
        snprintf(app->attachNote, sizeof app->attachNote, " attached ");
    } else if (S.server && S.showPassword) {
        snprintf(app->attachNote, sizeof app->attachNote, " attach password: %.40s ",
                 S.password);   /* 自動生成したものは12文字 */
    } else {
        app->attachNote[0] = '\0';
    }
    TuiApp_Redraw(app);
}

static void HidePassword(ClientData cd)
{
    (void)cd;
    S.hideTimer = NULL;
    S.showPassword = 0;
    UpdateNote();
}

/* ------------------------------------------------------------ やり取り */

static int SendFrame(TuiIpcConn *c, const char *type, const char *data, size_t n)
{
    char head[64];
    int len = snprintf(head, sizeof head, "%s %lu\n", type, (unsigned long)n);
    return TuiIpc_Send(c, head, (size_t)len) && (n == 0 || TuiIpc_Send(c, data, n));
}

static int SendText(TuiIpcConn *c, const char *type, const char *text)
{
    return SendFrame(c, type, text, strlen(text));
}

/* bufの先頭に1つ揃っていれば、種類と中身を取り出し、使った長さを返す。足りなければ0、壊れていれば-1 */
static long ParseFrame(const char *buf, size_t n, char *type, size_t typelen, const char **data, size_t *len,
                       size_t limit)
{
    const char *nl = memchr(buf, '\n', n < 64 ? n : 64);
    char head[64];
    unsigned long size;
    if (!nl) {
        return n >= 64 ? -1 : 0;
    }
    memcpy(head, buf, (size_t)(nl - buf));
    head[nl - buf] = '\0';
    if (sscanf(head, "%15s %lu", type, &size) != 2 || strlen(type) >= typelen || size > limit) {
        return -1;
    }
    if ((size_t)(nl - buf) + 1 + size > n) {
        return 0;
    }
    *data = nl + 1;
    *len = size;
    return (long)((size_t)(nl - buf) + 1 + size);
}

/* dsの先頭からnバイトを捨てる */
static void Consume(Tcl_DString *ds, long n)
{
    Tcl_DString rest;
    Tcl_DStringInit(&rest);
    Tcl_DStringAppend(&rest, Tcl_DStringValue(ds) + n, Tcl_DStringLength(ds) - n);
    Tcl_DStringFree(ds);
    Tcl_DStringAppend(ds, Tcl_DStringValue(&rest), Tcl_DStringLength(&rest));
    Tcl_DStringFree(&rest);
}

/* ------------------------------------------------------------ アプリ側 */

static Client *FindConn(TuiIpcConn *c)
{
    int i;
    for (i = 0; i < MAX_CLIENTS; i++) {
        if (S.clients[i] && S.clients[i]->conn == c) {
            return S.clients[i];
        }
    }
    return NULL;
}

static Client *FindSerial(int serial)
{
    int i;
    for (i = 0; i < MAX_CLIENTS; i++) {
        if (S.clients[i] && S.clients[i]->serial == serial) {
            return S.clients[i];
        }
    }
    return NULL;
}

static int Count(void)
{
    int i, n = 0;
    for (i = 0; i < MAX_CLIENTS; i++) {
        n += S.clients[i] != NULL;
    }
    return n;
}

static void DropClient(Client *cl)
{
    int i;
    if (!cl) {
        return;
    }
    for (i = 0; i < MAX_CLIENTS; i++) {
        if (S.clients[i] == cl) {
            S.clients[i] = NULL;
        }
    }
    if (S.client == cl) {
        S.client = NULL;
        if (S.queue) {
            Tcl_SetListObj(S.queue, 0, NULL);
        }
    }
    if (S.viewer == cl) {
        S.viewer = NULL;
        TuiDisplay_Detach();   /* 画面を作り続け、送らずにおく */
    }
    if (cl->conn) {
        TuiIpc_Close(cl->conn);
    }
    Tcl_DStringFree(&cl->in);
    ckfree(cl);
    UpdateNote();
}

static void DropAll(void)
{
    int i;
    for (i = 0; i < MAX_CLIENTS; i++) {
        DropClient(S.clients[i]);
    }
}

static void Deny(ClientData cd)
{
    Client *cl = FindSerial((int)(intptr_t)cd);
    if (!cl) {
        return;   /* 待っている間に、相手が切った */
    }
    SendText(cl->conn, "DENY", "wrong password");
    DropClient(cl);
}

static int Locked(void)
{
    Tcl_Time now;
    Tcl_GetTime(&now);
    return now.sec < S.lockedUntil.sec;
}

/* 長さも中身も、違いに関わらず同じ時間をかけて比べる */
static int SameSecret(const char *a, size_t na, const char *b)
{
    size_t nb = strlen(b), i, n = na > nb ? na : nb;
    unsigned diff = (unsigned)(na ^ nb);
    for (i = 0; i < n; i++) {
        unsigned char x = i < na ? (unsigned char)a[i] : 0, y = i < nb ? (unsigned char)b[i] : 0;
        diff |= (unsigned)(x ^ y);
    }
    return diff == 0;
}

static void Login(Client *cl, const char *data, size_t n)
{
    if (Locked()) {
        SendText(cl->conn, "DENY", "too many wrong passwords: try again later");
        DropClient(cl);
        return;
    }
    if (S.auth == AUTH_NONE || SameSecret(data, n, S.password)) {
        S.failures = 0;
        cl->authed = 1;
        SendFrame(cl->conn, "OK", NULL, 0);
        if (S.showPassword) {
            S.showPassword = 0;   /* 1度つながったら、もう出しておかない */
        }
        UpdateNote();
        return;
    }
    if (++S.failures >= LOCK_FAILURES) {
        Tcl_GetTime(&S.lockedUntil);
        S.lockedUntil.sec += LOCK_SECONDS;
        S.failures = 0;
    }
    cl->closing = 1;
    Tcl_CreateTimerHandler(1000, Deny, (ClientData)(intptr_t)cl->serial);
}

static void ProcessQueue(ClientData cd);

static void Schedule(int ms)
{
    if (!S.retry) {
        S.retry = Tcl_CreateTimerHandler(ms, ProcessQueue, NULL);
    }
}

static void ProcessQueue(ClientData cd)
{
    Tcl_Interp *interp;
    Tcl_Obj *cmd, *src, *res;
    Tcl_Size n;
    int code;
    (void)cd;
    S.retry = NULL;
    if (!S.app || !S.queue || !S.client) {
        return;
    }
    if (Tcl_ListObjLength(NULL, S.queue, &n) != TCL_OK || n == 0) {
        return;
    }
    if (S.evaluating) {
        Schedule(50);   /* 評価の中の入れ子のイベントループからは、次を始めない */
        return;
    }
    interp = S.app->interp;
    Tcl_ListObjIndex(NULL, S.queue, 0, &src);
    Tcl_IncrRefCount(src);
    Tcl_ListObjReplace(NULL, S.queue, 0, 1, 0, NULL);
    cmd = Tcl_NewListObj(0, NULL);
    Tcl_ListObjAppendElement(NULL, cmd, Tcl_NewStringObj("::tuitk::attach::Evaluate", -1));
    Tcl_ListObjAppendElement(NULL, cmd, src);
    Tcl_IncrRefCount(cmd);
    S.evaluating = 1;
    Tcl_Preserve(interp);
    code = Tcl_EvalObjEx(interp, cmd, TCL_EVAL_GLOBAL);
    S.evaluating = 0;
    res = Tcl_GetObjResult(interp);
    Tcl_IncrRefCount(res);
    Tcl_ResetResult(interp);
    Tcl_Release(interp);
    Tcl_DecrRefCount(cmd);
    if (code == TCL_OK && strcmp(Tcl_GetString(res), "busy") == 0) {
        /* コンソールで評価している最中。後でやり直す */
        Tcl_ListObjReplace(NULL, S.queue, 0, 0, 1, &src);
        Schedule(50);
    } else if (S.client) {
        Tcl_Obj *reply = res;
        if (code != TCL_OK) {
            reply = Tcl_NewListObj(0, NULL);
            Tcl_ListObjAppendElement(NULL, reply, Tcl_NewStringObj("error", -1));
            Tcl_ListObjAppendElement(NULL, reply, res);
            Tcl_ListObjAppendElement(NULL, reply, Tcl_NewIntObj(0));
        }
        Tcl_IncrRefCount(reply);
        {
            Tcl_Size len;
            const char *s = Tcl_GetStringFromObj(reply, &len);
            if (!SendFrame(S.client->conn, "RESULT", s, (size_t)len)) {
                DropClient(S.client);
            }
        }
        Tcl_DecrRefCount(reply);
        if (S.queue) {
            Schedule(0);
        }
    }
    Tcl_DecrRefCount(res);
    Tcl_DecrRefCount(src);
}

/* 表示側に送れなかった(相手が読まない、切れた)。描いている途中なので、後で切る */
static void DropViewerLater(ClientData cd)
{
    Client *cl = FindSerial((int)(intptr_t)cd);
    if (cl && cl == S.viewer) {
        DropClient(cl);
    }
}

static void ViewerSend(const char *data, size_t n)
{
    Client *cl = S.viewer;
    if (cl && !cl->closing && !SendFrame(cl->conn, "OUT", data, n)) {
        cl->closing = 1;
        TuiDisplay_Detach();
        Tcl_DoWhenIdle(DropViewerLater, (ClientData)(intptr_t)cl->serial);
    }
}

/*
 * VIEW 幅 高さ 色数 UTF-8か 引き継ぐか。ほかの表示側が繋がっていて、引き継ぐ印が無ければ、VIEWING 最後の入力からの
 * 秒数 を返して待つ(表示側が使う人に尋ね、印を付けて送り直す)。印があれば、前の表示側から引き継ぐ
 */
static void View(Client *cl, const char *data)
{
    int w = 0, h = 0, colors = 16, utf8 = 1, takeover = 0;
    if (!S.display) {
        SendText(cl->conn, "DENY",
                 "this program does not show its screen to viewers (start it with "
                 "TUITK_OPTS=display:NAME)");
        DropClient(cl);
        return;
    }
    if (sscanf(data, "%d %d %d %d %d", &w, &h, &colors, &utf8, &takeover) < 2 || w < 1 || h < 1 || w > 10000 ||
        h > 10000) {
        DropClient(cl);
        return;
    }
    if (S.viewer && !takeover) {
        Tcl_Time now;
        char idle[32];
        Tcl_GetTime(&now);
        snprintf(idle, sizeof idle, "%ld", (long)(now.sec - S.viewer->lastInput.sec));
        SendText(cl->conn, "VIEWING", idle);
        return;
    }
    if (S.viewer) {
        SendText(S.viewer->conn, "BYE", "another viewer took over");
        DropClient(S.viewer);
    }
    cl->role = ROLE_VIEW;
    S.viewer = cl;
    Tcl_GetTime(&cl->lastInput);
    if (!SendFrame(cl->conn, "OK", NULL, 0)) {
        DropClient(cl);
        return;
    }
    TuiIpc_FinishOnSignal(cl->conn, GOODBYE_MS);
    TuiDisplay_Attach(ViewerSend, w, h, colors, utf8 != 0);
}

/* 命令を送ってくる相手になる。なれなければ断って切り、0を返す */
static int BecomeCommands(Client *cl)
{
    if (cl->role == ROLE_COMMANDS) {
        return 1;
    }
    if (cl->role == ROLE_NONE && S.commands && !S.client) {
        cl->role = ROLE_COMMANDS;
        S.client = cl;
        UpdateNote();
        return 1;
    }
    if (cl->role == ROLE_NONE && S.commands) {
        SendText(cl->conn, "BUSY", "another client is attached");
    } else if (cl->role == ROLE_NONE) {
        SendText(cl->conn, "DENY", "this program does not accept commands (start it with TUITK_OPTS=attach)");
    }
    DropClient(cl);
    return 0;
}

static void Handle(Client *cl, const char *type, const char *data, size_t n)
{
    if (strcmp(type, "AUTH") == 0 && !cl->authed && !cl->closing) {
        Login(cl, data, n);
    } else if (strcmp(type, "EVAL") == 0 && cl->authed) {
        if (BecomeCommands(cl)) {
            Tcl_ListObjAppendElement(NULL, S.queue, Tcl_NewStringObj(data, (Tcl_Size)n));
            Schedule(0);
        }
    } else if (strcmp(type, "VIEW") == 0 && cl->authed && cl->role != ROLE_VIEW) {
        View(cl, data);
    } else if (strcmp(type, "IN") == 0 && cl->role == ROLE_VIEW) {
        Tcl_GetTime(&cl->lastInput);
        TuiDisplay_Input(data, n);
    } else if (strcmp(type, "SIZE") == 0 && cl->role == ROLE_VIEW) {
        int w, h;
        if (sscanf(data, "%d %d", &w, &h) == 2 && w > 0 && h > 0 && w <= 10000 && h <= 10000) {
            TuiDisplay_Resize(w, h);
        }
    } else if (!cl->closing) {
        DropClient(cl);   /* 順番の違う要求は、つなぎ直してもらう */
    }
}

static void OnAccepted(void *cd, TuiIpcConn *c)
{
    Client *cl;
    Tcl_Obj *hello;
    Tcl_Size len;
    const char *s;
    int i;
    (void)cd;
    if (!S.display && S.client) {
        SendText(c, "BUSY", "another client is attached");
        TuiIpc_Close(c);
        return;
    }
    if (Count() >= MAX_CLIENTS) {
        SendText(c, "BUSY", "too many connections");
        TuiIpc_Close(c);
        return;
    }
    cl = (Client *)ckalloc(sizeof *cl);
    memset(cl, 0, sizeof *cl);
    cl->conn = c;
    cl->serial = ++S.clientSerial;
    Tcl_DStringInit(&cl->in);
    for (i = 0; S.clients[i]; i++) {
    }
    S.clients[i] = cl;
    if (!S.display) {
        cl->role = ROLE_COMMANDS;   /* 命令だけを受けるなら、つないだ相手がそのまま命令を送ってくる */
        S.client = cl;
    }
    hello = Tcl_NewListObj(0, NULL);
    Tcl_ListObjAppendElement(NULL, hello, Tcl_NewStringObj("tuitk-attach", -1));
    Tcl_ListObjAppendElement(NULL, hello, Tcl_NewIntObj(1));
    s = Tcl_GetVar(S.app->interp, "::tuitk::console::language", TCL_GLOBAL_ONLY);
    Tcl_ListObjAppendElement(NULL, hello, Tcl_NewStringObj(s ? s : "tcl", -1));
    Tcl_ListObjAppendElement(NULL, hello, Tcl_NewStringObj(authNames[S.auth], -1));
    Tcl_ListObjAppendElement(NULL, hello, Tcl_NewStringObj(S.app->appName, -1));
    Tcl_IncrRefCount(hello);
    s = Tcl_GetStringFromObj(hello, &len);
    if (!SendFrame(c, "HELLO", s, (size_t)len)) {
        DropClient(cl);
    } else if (S.auth == AUTH_NONE) {
        cl->authed = 1;   /* パスワードなしでは、つないだらすぐ使える */
        UpdateNote();
    }
    Tcl_DecrRefCount(hello);
}

static void OnReceived(void *cd, TuiIpcConn *c, const char *data, size_t n)
{
    Client *cl = FindConn(c);
    int serial;
    (void)cd;
    if (!cl) {
        return;
    }
    serial = cl->serial;
    Tcl_DStringAppend(&cl->in, data, (Tcl_Size)n);
    for (;;) {
        char type[16];
        const char *body;
        size_t len;
        char *copy;
        long used = ParseFrame(Tcl_DStringValue(&cl->in), (size_t)Tcl_DStringLength(&cl->in), type, sizeof type, &body,
                               &len, cl->authed ? MAX_FRAME : MAX_UNAUTHED);
        if (used < 0) {
            DropClient(cl);
            return;
        }
        if (used == 0) {
            return;
        }
        /* Handleの中でcl(とその中身)が消えることがあるので、写してから渡す */
        copy = (char *)ckalloc(len + 1);
        memcpy(copy, body, len);
        copy[len] = '\0';
        Consume(&cl->in, used);
        Handle(cl, type, copy, len);
        ckfree(copy);
        if (FindSerial(serial) != cl) {
            return;
        }
    }
}

static void OnClosed(void *cd, TuiIpcConn *c)
{
    Client *cl = FindConn(c);
    (void)cd;
    if (cl) {
        cl->conn = NULL;
        DropClient(cl);
    }
}

static const TuiIpcHandlers handlers = {OnAccepted, OnReceived, OnClosed};

static void Stop(void)
{
    DropAll();
    if (S.server) {
        TuiIpc_Stop(S.server);
        S.server = NULL;
    }
    if (S.hideTimer) {
        Tcl_DeleteTimerHandler(S.hideTimer);
        S.hideTimer = NULL;
    }
    if (S.retry) {
        Tcl_DeleteTimerHandler(S.retry);
        S.retry = NULL;
    }
    S.showPassword = 0;
    S.commands = S.display = 0;
    memset(S.password, 0, sizeof S.password);
    UpdateNote();
}

/*
 * 表示側に理由を伝え、端末を戻して切るのを待つ。待たずに終わると、コンテナの終わりなどで表示側が先に強制終了され、
 * 端末が戻らないことがある。表示側がいなければ(もう伝えていれば)0
 */
static int Goodbye(const char *why)
{
    Client *cl = S.viewer;
    if (!cl || !cl->conn || cl->closing) {
        return 0;
    }
    cl->closing = 1;
    if (SendText(cl->conn, "BYE", why)) {
        TuiIpc_Finish(cl->conn, GOODBYE_MS);
    }
    return 1;
}

/* プロセスが終わる。Tclの終了処理の後にも呼ばれるので、接続の後始末はしない */
void TuiAttach_Exiting(void)
{
    Goodbye("the program exited");
}

static void ExitHandler(ClientData cd)
{
    (void)cd;
    S.app = NULL;
    Goodbye("the program exited");
    S.viewer = NULL;
    if (S.server) {
        TuiIpc_Stop(S.server);   /* macOSでは、ソケットのファイルを消す */
        S.server = NULL;
    }
}

/* 主窓が無くなった(アプリの終わり)。表示側に知らせ、待ち受けをやめる。Pythonでは、この後Tclの終了処理が走らない */
void TuiAttach_AppGone(App *app)
{
    if (S.app != app) {
        return;
    }
    Goodbye("the program exited");
    S.app = NULL;   /* 消えていくアプリの画面には書かない */
    Stop();
}

static void Generate(char *out, size_t n)
{
    static const char alphabet[] = "23456789abcdefghjkmnpqrstuvwxyz";   /* 見間違えやすい文字は除く */
    unsigned char r[12];
    size_t i;
    if (!TuiPlatform_Random(r, sizeof r)) {
        out[0] = '\0';
        return;
    }
    for (i = 0; i < sizeof r && i + 1 < n; i++) {
        out[i] = alphabet[r[i] % (sizeof alphabet - 1)];
    }
    out[i] = '\0';
}

/*
 * listen 名前 ?-auth 方式? ?-password パスワード? ?-commands 真偽? ?-display 真偽?
 * 命令(-commands、既定は真)と表示側(-display、既定は偽)は、同じ名前なら後から足せる(認証は最初のものを使う)
 */
static int Listen(App *app, Tcl_Interp *interp, int objc, Tcl_Obj *const objv[])
{
    static const char *const opts[] = {"-auth", "-password", "-commands", "-display", NULL};
    static const char *const modes[] = {"password", "none", "generate", NULL};
    const char *name, *password = NULL;
    int i, mode = 0, k, commands = 1, display = 0;
    char err[256];

    if (objc < 3 || objc % 2 == 0) {
        Tcl_WrongNumArgs(interp, 2, objv,
                         "name ?-auth password|none|generate? ?-password password? ?-commands bool? ?-display bool?");
        return TCL_ERROR;
    }
    name = Tcl_GetString(objv[2]);
    for (i = 3; i < objc; i += 2) {
        if (Tcl_GetIndexFromObj(interp, objv[i], opts, "option", 0, &k) != TCL_OK) {
            return TCL_ERROR;
        }
        if (k == 0) {
            if (Tcl_GetIndexFromObj(interp, objv[i + 1], modes, "auth", 0, &mode) != TCL_OK) {
                return TCL_ERROR;
            }
        } else if (k == 1) {
            password = Tcl_GetString(objv[i + 1]);
        } else if (Tcl_GetBooleanFromObj(interp, objv[i + 1], k == 2 ? &commands : &display) != TCL_OK) {
            return TCL_ERROR;
        }
    }
    if (!commands && !display) {
        Tcl_SetObjResult(interp, Tcl_NewStringObj("nothing to accept: give -commands or -display", -1));
        return TCL_ERROR;
    }
    if (S.server) {
        if ((commands && S.commands) || (display && S.display)) {
            Tcl_SetObjResult(interp, Tcl_NewStringObj("already accepting attach", -1));
            return TCL_ERROR;
        }
        if (strcmp(name, S.name) != 0) {
            Tcl_SetObjResult(interp, Tcl_ObjPrintf("already accepting attach as \"%s\"", S.name));
            return TCL_ERROR;
        }
        S.commands |= commands;
        S.display |= display;
        return TCL_OK;
    }
    if (mode == 0 && (!password || !*password)) {
        Tcl_SetObjResult(interp, Tcl_NewStringObj("attach needs a password: set TUITK_ATTACH_PASSWORD or "
                                                  "TUITK_ATTACH_PASSWORD_FILE, or set TUITK_ATTACH_AUTH to "
                                                  "generate or none",
                                                  -1));
        return TCL_ERROR;
    }
    if (password && strlen(password) >= sizeof S.password) {
        Tcl_SetObjResult(interp, Tcl_NewStringObj("the password is too long", -1));
        return TCL_ERROR;
    }
    S.app = app;
    S.server = TuiIpc_Listen(name, &handlers, NULL, err, sizeof err);
    if (!S.server) {
        Tcl_SetObjResult(interp, Tcl_NewStringObj(err, -1));
        return TCL_ERROR;
    }
    snprintf(S.name, sizeof S.name, "%s", name);
    S.auth = mode == 1 ? AUTH_NONE : AUTH_PASSWORD;
    S.commands = commands;
    S.display = display;
    S.failures = 0;
    S.lockedUntil.sec = 0;
    if (mode == 2) {
        Generate(S.password, sizeof S.password);
        S.showPassword = 1;
        S.hideTimer = Tcl_CreateTimerHandler(SHOW_PASSWORD_MS, HidePassword, NULL);
        if (display) {
            /* 表示側が繋がるまで画面は誰にも見えないので、標準エラー(サービスのログ)に出す */
            fprintf(stderr, "tuitk: attach password for \"%s\": %s\n", S.name, S.password);
            fflush(stderr);
        }
    } else {
        snprintf(S.password, sizeof S.password, "%s", password ? password : "");
    }
    if (!S.queue) {
        S.queue = Tcl_NewListObj(0, NULL);
        Tcl_IncrRefCount(S.queue);
    }
    if (!S.exitHandler) {
        Tcl_CreateExitHandler(ExitHandler, NULL);
        S.exitHandler = 1;
    }
    UpdateNote();
    return TCL_OK;
}

/* ------------------------------------------------------------ つなぐ側 */

typedef struct Remote {
    TuiIpcConn *conn;
    Tcl_DString in;
} Remote;

static Tcl_HashTable remotes;
static int remotesInit, remoteSerial;

static Remote *GetRemote(Tcl_Interp *interp, Tcl_Obj *o)
{
    Tcl_HashEntry *e = remotesInit ? Tcl_FindHashEntry(&remotes, Tcl_GetString(o)) : NULL;
    if (!e) {
        Tcl_SetObjResult(interp, Tcl_ObjPrintf("no attach connection \"%s\"", Tcl_GetString(o)));
        return NULL;
    }
    return (Remote *)Tcl_GetHashValue(e);
}

static void FreeRemote(Tcl_Obj *handle)
{
    Tcl_HashEntry *e = Tcl_FindHashEntry(&remotes, Tcl_GetString(handle));
    if (e) {
        Remote *r = (Remote *)Tcl_GetHashValue(e);
        TuiIpc_Close(r->conn);
        Tcl_DStringFree(&r->in);
        ckfree(r);
        Tcl_DeleteHashEntry(e);
    }
}

/* 1つ受け取る。typeと中身(objに入れる)。閉じられたり壊れていたりしたらエラー */
static int ReadFrame(Tcl_Interp *interp, Remote *r, char *type, Tcl_Obj **body)
{
    for (;;) {
        const char *data;
        size_t len;
        char buf[4096];
        int got;
        long used =
            ParseFrame(Tcl_DStringValue(&r->in), (size_t)Tcl_DStringLength(&r->in), type, 16, &data, &len, MAX_FRAME);
        if (used < 0) {
            Tcl_SetObjResult(interp, Tcl_NewStringObj("the program sent a broken reply", -1));
            return TCL_ERROR;
        }
        if (used > 0) {
            *body = Tcl_NewStringObj(data, (Tcl_Size)len);
            Consume(&r->in, used);
            return TCL_OK;
        }
        got = TuiIpc_Recv(r->conn, buf, sizeof buf);
        if (got <= 0) {
            Tcl_SetObjResult(interp, Tcl_NewStringObj("the program closed the connection", -1));
            return TCL_ERROR;
        }
        Tcl_DStringAppend(&r->in, buf, got);
    }
}

static int Connect(Tcl_Interp *interp, Tcl_Obj *name)
{
    char err[256], type[16], key[32];
    Remote *r;
    Tcl_Obj *body, *res;
    TuiIpcConn *c = TuiIpc_Connect(Tcl_GetString(name), err, sizeof err);
    Tcl_HashEntry *e;
    int isNew;
    if (!c) {
        Tcl_SetObjResult(interp, Tcl_NewStringObj(err, -1));
        return TCL_ERROR;
    }
    if (!remotesInit) {
        Tcl_InitHashTable(&remotes, TCL_STRING_KEYS);
        remotesInit = 1;
    }
    r = (Remote *)ckalloc(sizeof *r);
    r->conn = c;
    Tcl_DStringInit(&r->in);
    snprintf(key, sizeof key, "attach%d", ++remoteSerial);
    e = Tcl_CreateHashEntry(&remotes, key, &isNew);
    Tcl_SetHashValue(e, r);
    if (ReadFrame(interp, r, type, &body) != TCL_OK) {
        FreeRemote(Tcl_NewStringObj(key, -1));
        return TCL_ERROR;
    }
    Tcl_IncrRefCount(body);
    if (strcmp(type, "HELLO") != 0) {
        Tcl_SetObjResult(interp,
                         strcmp(type, "BUSY") == 0
                             ? Tcl_ObjPrintf("cannot attach to \"%s\": %s", Tcl_GetString(name), Tcl_GetString(body))
                             : Tcl_NewStringObj("the program sent an unexpected reply", -1));
        Tcl_DecrRefCount(body);
        FreeRemote(Tcl_NewStringObj(key, -1));
        return TCL_ERROR;
    }
    {
        Tcl_Size n;
        Tcl_Obj **v;
        if (Tcl_ListObjGetElements(NULL, body, &n, &v) != TCL_OK || n < 5 ||
            strcmp(Tcl_GetString(v[0]), "tuitk-attach") != 0) {
            Tcl_SetObjResult(interp, Tcl_NewStringObj("the program does not speak the attach protocol", -1));
            Tcl_DecrRefCount(body);
            FreeRemote(Tcl_NewStringObj(key, -1));
            return TCL_ERROR;
        }
        res = Tcl_NewListObj(0, NULL);
        Tcl_ListObjAppendElement(NULL, res, Tcl_NewStringObj(key, -1));
        Tcl_ListObjAppendElement(NULL, res, v[2]);
        Tcl_ListObjAppendElement(NULL, res, v[3]);
        Tcl_ListObjAppendElement(NULL, res, v[4]);
    }
    Tcl_DecrRefCount(body);
    Tcl_SetObjResult(interp, res);
    return TCL_OK;
}

static int Request(Tcl_Interp *interp, Tcl_Obj *handle, const char *type, Tcl_Obj *payload, const char *expect)
{
    Remote *r = GetRemote(interp, handle);
    Tcl_Size len;
    const char *s;
    char got[16];
    Tcl_Obj *body;
    if (!r) {
        return TCL_ERROR;
    }
    s = Tcl_GetStringFromObj(payload, &len);
    if (!SendFrame(r->conn, type, s, (size_t)len)) {
        Tcl_SetObjResult(interp, Tcl_NewStringObj("the program closed the connection", -1));
        return TCL_ERROR;
    }
    if (ReadFrame(interp, r, got, &body) != TCL_OK) {
        return TCL_ERROR;
    }
    if (strcmp(got, expect) != 0) {
        Tcl_SetObjResult(interp, strcmp(got, "DENY") == 0 || strcmp(got, "BUSY") == 0
                                     ? body
                                     : Tcl_NewStringObj("the program sent an unexpected reply", -1));
        return TCL_ERROR;
    }
    Tcl_SetObjResult(interp, body);
    return TCL_OK;
}

/*
 * 表示側(tuish --view)。端末を1文字ずつ読める状態にし、アプリから届いた並びを端末へ書き、端末から届いたバイトを
 * アプリへ送る。切り離しのキー(TUITK_OPTSのdetach-key、既定はCtrl-])はアプリへ送らずに、ここで終える。
 * 戻り値はdetached(キーで離れた)かclosed(アプリが切った)と、その理由。
 */
#define VIEW_ESC_WAIT 50     /* Escで始まる並びの、続きを待つ時間(ミリ秒) */
#define VIEW_SIZE_WAIT 100   /* 端末の大きさを確かめ直す間隔(ミリ秒) */

#ifdef _WIN32
static int Ask(Tcl_Interp *interp, const char *prompt)
{
    (void)prompt;
    Tcl_SetObjResult(interp, Tcl_NewStringObj("--view is not available on Windows yet", -1));
    return TCL_ERROR;
}

static int ViewRemote(Tcl_Interp *interp, Remote *r, int takeover)
{
    (void)r;
    (void)takeover;
    Tcl_SetObjResult(interp, Tcl_NewStringObj("--view is not available on Windows yet", -1));
    return TCL_ERROR;
}
#else
/*
 * 標準エラーに尋ね、端末(標準入力)から1行読む。Tclのstdinのチャネルは通さず、1バイトずつ読む(行より先を
 * 読み込んでしまわないように。続く入力は表示側がアプリへ送る)。端末が閉じられたらエラー
 */
static int Ask(Tcl_Interp *interp, const char *prompt)
{
    Tcl_DString line;
    unsigned char b;
    int got;
    fputs(prompt, stderr);
    fflush(stderr);
    Tcl_DStringInit(&line);
    while ((got = TuiPlatform_ReadTerminal(&b, -1)) >= 0 && b != '\n') {
        if (got > 0 && b != '\r') {
            Tcl_DStringAppend(&line, (const char *)&b, 1);
        }
    }
    if (got < 0) {
        Tcl_DStringFree(&line);
        Tcl_SetObjResult(interp, Tcl_NewStringObj("the terminal was closed", -1));
        return TCL_ERROR;
    }
    Tcl_DStringResult(interp, &line);
    return TCL_OK;
}

/* ctrl-文字 か off。文字は小文字にする(vtinはCtrlと英字を小文字で返す)。指定が無ければCtrl-]。誤りなら-1 */
static int ParseDetachKey(const char *s, unsigned *key)
{
    *key = ']';
    if (!s || !*s) {
        return 0;
    }
    if (strcmp(s, "off") == 0) {
        *key = 0;
        return 0;
    }
    if (strncmp(s, "ctrl-", 5) == 0 && s[5] > ' ' && s[5] < 0x7f && s[6] == '\0') {
        *key = (unsigned)(s[5] >= 'A' && s[5] <= 'Z' ? s[5] - 'A' + 'a' : s[5]);
        return 0;
    }
    return -1;
}

/* 届いた入力を読み終えたものから確かめる。切り離しのキーがあれば1 */
static int Drain(unsigned key)
{
    TuiInput in;
    int detach = 0;
    while (TuiVtIn_Next(&in)) {
        if (in.type == TUI_IN_KEY && key && in.ch == key && (in.mods & TUI_CONTROL) && !(in.mods & TUI_ALT)) {
            detach = 1;
        }
        if (in.type == TUI_IN_PASTE) {
            free(in.text);
        }
    }
    return detach;
}

static int ViewRemote(Tcl_Interp *interp, Remote *r, int takeover)
{
    unsigned key;
    int w, h, sentW, sentH, detached = 0;
    char buf[4096], type[16];
    const char *opt = TuiOpts_Get("detach-key");
    Tcl_Obj *body, *reason = NULL;
    Tcl_DString pending;
    if (ParseDetachKey(opt, &key) != 0) {
        Tcl_SetObjResult(interp,
                         Tcl_ObjPrintf("bad detach-key \"%s\": use ctrl- and a key, such as ctrl-], or off", opt));
        return TCL_ERROR;
    }
    if (!TuiPlatform_IsTerminal()) {
        Tcl_SetObjResult(interp, Tcl_NewStringObj("--view needs a terminal", -1));
        return TCL_ERROR;
    }
    if (!TuiPlatform_TermSize(&w, &h)) {
        /* シリアルの線などで大きさが分からない。sizeの指定か、80x24とみなす */
        const char *size = TuiOpts_Get("size");
        if (!size || sscanf(size, "%dx%d", &w, &h) != 2 || w < 1 || h < 1) {
            w = 80;
            h = 24;
        }
    }
    snprintf(buf, sizeof buf, "%d %d %d %d %d", w, h, TuiVtOut_Colors(getenv("TERM")), TuiPlatform_IsUtf8(), takeover);
    if (!SendText(r->conn, "VIEW", buf)) {
        Tcl_SetObjResult(interp, Tcl_NewStringObj("the program closed the connection", -1));
        return TCL_ERROR;
    }
    if (ReadFrame(interp, r, type, &body) != TCL_OK) {
        return TCL_ERROR;
    }
    if (strcmp(type, "VIEWING") == 0) {
        /* ほかの表示側が繋がっている。尋ねてから、-takeoverを付けて呼び直してもらう */
        Tcl_Obj *res = Tcl_NewListObj(0, NULL);
        Tcl_ListObjAppendElement(NULL, res, Tcl_NewStringObj("viewing", -1));
        Tcl_ListObjAppendElement(NULL, res, body);
        Tcl_SetObjResult(interp, res);
        return TCL_OK;
    }
    if (strcmp(type, "OK") != 0) {
        Tcl_SetObjResult(interp, strcmp(type, "DENY") == 0 || strcmp(type, "BUSY") == 0
                                     ? body
                                     : Tcl_NewStringObj("the program sent an unexpected reply", -1));
        return TCL_ERROR;
    }
    fflush(stdout);
    if (!TuiPlatform_OpenTerminal(TUI_VT_ENTER, TUI_VT_LEAVE)) {
        Tcl_SetObjResult(interp, Tcl_NewStringObj("cannot change the terminal settings", -1));
        return TCL_ERROR;
    }
    TuiVtIn_Reset();
    Tcl_DStringInit(&pending);
    sentW = w;
    sentH = h;
    while (!reason && !detached) {
        int ready;
        if (TuiPlatform_TermSize(&w, &h) && (w != sentW || h != sentH)) {
            snprintf(buf, sizeof buf, "%d %d", w, h);
            SendText(r->conn, "SIZE", buf);
            sentW = w;
            sentH = h;
        }
        ready = TuiIpc_WaitWithTerminal(r->conn, TuiVtIn_Waiting() ? VIEW_ESC_WAIT : VIEW_SIZE_WAIT);
        if (ready < 0) {
            reason = Tcl_NewStringObj("cannot wait for input", -1);
            break;
        }
        if (ready & 1) {
            int got = TuiIpc_Recv(r->conn, buf, sizeof buf);
            long used;
            const char *data;
            size_t len;
            if (got <= 0) {
                reason = Tcl_NewStringObj("the program closed the connection", -1);
                break;
            }
            Tcl_DStringAppend(&r->in, buf, got);
            while (!reason && (used = ParseFrame(Tcl_DStringValue(&r->in), (size_t)Tcl_DStringLength(&r->in), type,
                                                 sizeof type, &data, &len, MAX_FRAME)) > 0) {
                if (strcmp(type, "OUT") == 0) {
                    TuiPlatform_WriteTerminal(data, len);
                } else if (strcmp(type, "BYE") == 0) {
                    reason = Tcl_NewStringObj(data, (Tcl_Size)len);
                }
                Consume(&r->in, used);
            }
            if (!reason && used < 0) {
                reason = Tcl_NewStringObj("the program sent a broken reply", -1);
            }
        }
        if (ready & 2) {
            unsigned char b;
            int got = 0, count = 0;
            while (!detached && count++ < (int)sizeof buf && (got = TuiPlatform_ReadTerminal(&b, 0)) > 0) {
                Tcl_DStringAppend(&pending, (const char *)&b, 1);
                TuiVtIn_Feed(b);
                if (!TuiVtIn_Waiting()) {
                    /* 1つの入力(並び)が揃ってから送る。切り離しのキーは送らない */
                    detached = Drain(key);
                    if (!detached &&
                        !SendFrame(r->conn, "IN", Tcl_DStringValue(&pending), (size_t)Tcl_DStringLength(&pending))) {
                        reason = Tcl_NewStringObj("the program closed the connection", -1);
                        break;
                    }
                    Tcl_DStringSetLength(&pending, 0);
                }
            }
            if (got < 0) {
                reason = Tcl_NewStringObj("the terminal was closed", -1);
            }
        } else if (ready == 0 && TuiVtIn_Waiting()) {
            TuiVtIn_Timeout();   /* Escだけが押された */
            detached = Drain(key);
            if (!detached) {
                SendFrame(r->conn, "IN", Tcl_DStringValue(&pending), (size_t)Tcl_DStringLength(&pending));
            }
            Tcl_DStringSetLength(&pending, 0);
        }
    }
    Tcl_DStringFree(&pending);
    TuiPlatform_CloseTerminal();
    body = Tcl_NewListObj(0, NULL);
    Tcl_ListObjAppendElement(NULL, body, Tcl_NewStringObj(detached ? "detached" : "closed", -1));
    Tcl_ListObjAppendElement(NULL, body, reason ? reason : Tcl_NewObj());
    Tcl_SetObjResult(interp, body);
    return TCL_OK;
}
#endif

static void AddName(void *cd, const char *name)
{
    Tcl_Obj *list = (Tcl_Obj *)cd;
    Tcl_ListObjAppendElement(NULL, list, Tcl_NewStringObj(name, -1));
}

/* ------------------------------------------------------------ コマンド */

int TuiAttach_Cmd(ClientData cd, Tcl_Interp *interp, int objc, Tcl_Obj *const objv[])
{
    static const char *const subs[] = {"listen", "stop",       "status", "list", "connect",  "login",  "send",
                                       "view",   "disconnect", "secret", "ask",  "terminal", "detach", NULL};

    enum { LISTEN, STOP, STATUS, LIST, CONNECT, LOGIN, SEND, VIEW, DISCONNECT, SECRET, ASK, TERMINAL, DETACH };

    static const int argc[] = {-1, 2, 2, 2, 3, 4, 4, -1, 3, 3, 3, 2, 2};
    static const char *const usage[] = {
        NULL, "", "", "", "name", "handle password", "handle source", "handle", "handle", "prompt", "prompt", "", ""};
    App *app = (App *)cd;
    int k;

    if (objc < 2) {
        Tcl_WrongNumArgs(interp, 1, objv, "subcommand ?arg ...?");
        return TCL_ERROR;
    }
    if (Tcl_GetIndexFromObj(interp, objv[1], subs, "subcommand", 0, &k) != TCL_OK) {
        return TCL_ERROR;
    }
    if (argc[k] >= 0 && objc != argc[k]) {
        Tcl_WrongNumArgs(interp, 2, objv, *usage[k] ? usage[k] : NULL);
        return TCL_ERROR;
    }
    switch (k) {
    case LISTEN:
        return Listen(app, interp, objc, objv);
    case STOP:
        Stop();
        return TCL_OK;
    case DETACH:
        k = Goodbye("the program closed this view");
        if (k) {
            DropClient(S.viewer);
        }
        Tcl_SetObjResult(interp, Tcl_NewBooleanObj(k));
        return TCL_OK;
    case STATUS: {
        Tcl_Obj *d = Tcl_NewDictObj();
        Tcl_DictObjPut(NULL, d, Tcl_NewStringObj("listening", -1), Tcl_NewBooleanObj(S.server != NULL));
        Tcl_DictObjPut(NULL, d, Tcl_NewStringObj("name", -1), Tcl_NewStringObj(S.server ? S.name : "", -1));
        Tcl_DictObjPut(NULL, d, Tcl_NewStringObj("attached", -1),
                       Tcl_NewBooleanObj(S.client != NULL && S.client->authed));
        Tcl_DictObjPut(NULL, d, Tcl_NewStringObj("auth", -1), Tcl_NewStringObj(S.server ? authNames[S.auth] : "", -1));
        Tcl_DictObjPut(NULL, d, Tcl_NewStringObj("commands", -1), Tcl_NewBooleanObj(S.server && S.commands));
        Tcl_DictObjPut(NULL, d, Tcl_NewStringObj("display", -1), Tcl_NewBooleanObj(S.server && S.display));
        Tcl_DictObjPut(NULL, d, Tcl_NewStringObj("viewing", -1), Tcl_NewBooleanObj(S.viewer != NULL));
        Tcl_SetObjResult(interp, d);
        return TCL_OK;
    }
    case LIST: {
        Tcl_Obj *list = Tcl_NewListObj(0, NULL);
        TuiIpc_List(AddName, list);
        Tcl_SetObjResult(interp, list);
        return TCL_OK;
    }
    case CONNECT:
        return Connect(interp, objv[2]);
    case LOGIN:
        return Request(interp, objv[2], "AUTH", objv[3], "OK");
    case SEND:
        return Request(interp, objv[2], "EVAL", objv[3], "RESULT");
    case VIEW: {
        Remote *r;
        if ((objc != 3 && objc != 4) || (objc == 4 && strcmp(Tcl_GetString(objv[3]), "-takeover") != 0)) {
            Tcl_WrongNumArgs(interp, 2, objv, "handle ?-takeover?");
            return TCL_ERROR;
        }
        r = GetRemote(interp, objv[2]);
        return r ? ViewRemote(interp, r, objc == 4) : TCL_ERROR;
    }
    case DISCONNECT:
        if (!GetRemote(interp, objv[2])) {
            return TCL_ERROR;
        }
        FreeRemote(objv[2]);
        return TCL_OK;
    case SECRET: {
        char *s = TuiIpc_ReadSecret(Tcl_GetString(objv[2]));
        if (!s) {
            Tcl_SetObjResult(interp, Tcl_NewStringObj("cannot read a password from the terminal", -1));
            return TCL_ERROR;
        }
        Tcl_SetObjResult(interp, Tcl_NewStringObj(s, -1));
        memset(s, 0, strlen(s));
        free(s);
        return TCL_OK;
    }
    case ASK:
        return Ask(interp, Tcl_GetString(objv[2]));
    case TERMINAL:
        Tcl_SetObjResult(interp, Tcl_NewBooleanObj(TuiPlatform_IsTerminal()));
        return TCL_OK;
    }
    return TCL_OK;
}
