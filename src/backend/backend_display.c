/*
 * backend_display.c -- 別の端末の表示側(tuish --view)に描くバックエンド
 *
 *   TUITK_OPTS=display:名前   その名前で待ち受け、表示側が繋がるまで端末には何も出さない
 *
 * 待ち受けと認証はtuitk_attach.cが行い、繋がった表示側との間で、端末へ送る並び(vtoutで作る)と、端末から
 * 届いたバイト(vtinで読む)をやり取りする。OSには触れない。
 * 表示側が繋がっていない間は、配置の計算とアプリの処理は続け、画面を組み立てない(TuiScreen_Visible。誰も見て
 * いない間のCPUを使わない)。繋がったら全体を描いて送る。
 * 画面の大きさは、最初はTUITK_OPTSのsize(既定80x24)、一度繋がった後は最後の表示側の大きさを保つ。
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <tcl.h>
#include "backend.h"
#include "vtin.h"
#include "vtout.h"

/* Escで始まる並びの、続きを待つ時間(ミリ秒)。ネットワークを通るので、端末で直接動かすときより長くする。 */
#define ESC_DELAY 50

static void (*sendProc)(const char *data, size_t n);   /* NULLなら繋がっていない */
static void (*readyProc)(void);
static int scrW, scrH;               /* 0ならTUITK_OPTSのsizeに従う */
static int resized;                  /* 大きさが変わったか、表示側が繋がった。全体を描き直す */
static int readyPending;
static Tcl_TimerToken escTimer;
static char title[256];

static void CallReady(ClientData cd)
{
    (void)cd;
    readyPending = 0;
    if (readyProc) {
        readyProc();
    }
}

static void Ready(void)
{
    if (!readyPending && readyProc) {
        readyPending = 1;
        Tcl_DoWhenIdle(CallReady, NULL);
    }
}

static void Send(void)
{
    size_t n;
    const char *s = TuiVtOut_Take(&n);
    if (n && sendProc) {
        sendProc(s, n);
    }
}

static void SendTitle(void)
{
    if (sendProc && title[0]) {
        TuiVtOut_Add("\033]2;");
        TuiVtOut_Add(title);
        TuiVtOut_Add("\007");
        Send();
    }
}

void TuiDisplay_Attach(void (*send)(const char *data, size_t n), int w, int h, int colors, int utf8)
{
    sendProc = send;
    if (w > 0 && h > 0) {
        scrW = w;
        scrH = h;
    }
    TuiVtOut_Init(colors, utf8);
    TuiVtIn_Reset();
    resized = 1;
    SendTitle();
    Ready();
}

void TuiDisplay_Detach(void)
{
    sendProc = NULL;
    if (escTimer) {
        Tcl_DeleteTimerHandler(escTimer);
        escTimer = NULL;
    }
    TuiVtIn_Reset();
}

int TuiDisplay_Attached(void)
{
    return sendProc != NULL;
}

void TuiDisplay_Resize(int w, int h)
{
    if (w > 0 && h > 0 && (w != scrW || h != scrH)) {
        scrW = w;
        scrH = h;
        resized = 1;
        Ready();
    }
}

static void EscTimeout(ClientData cd)
{
    (void)cd;
    escTimer = NULL;
    if (TuiVtIn_Waiting()) {
        TuiVtIn_Timeout();
        Ready();
    }
}

void TuiDisplay_Input(const char *data, size_t n)
{
    size_t i;
    if (!sendProc) {
        return;
    }
    for (i = 0; i < n; i++) {
        TuiVtIn_Feed((unsigned char)data[i]);
    }
    if (escTimer) {
        Tcl_DeleteTimerHandler(escTimer);
        escTimer = NULL;
    }
    if (TuiVtIn_Waiting()) {
        escTimer = Tcl_CreateTimerHandler(ESC_DELAY, EscTimeout, NULL);
    }
    Ready();
}

static int Start(char *err, size_t errlen)
{
    (void)err;
    (void)errlen;
    return 0;
}

static void Stop(void)
{
    TuiDisplay_Detach();
    TuiVtOut_Free();
    title[0] = '\0';
}

static void Size(int *w, int *h)
{
    const char *s;
    if (scrW > 0 && scrH > 0) {
        *w = scrW;
        *h = scrH;
        return;
    }
    s = TuiOpts_Get("size");
    if (!s || sscanf(s, "%dx%d", w, h) != 2 || *w < 1 || *h < 1) {
        *w = 80;
        *h = 24;
    }
}

static void Put(int x, int y, const TuiCell *cells, int n)
{
    if (sendProc) {
        TuiVtOut_Put(x, y, cells, n);
    }
}

static void Flush(int cx, int cy)
{
    if (sendProc) {
        TuiVtOut_Flush(cx, cy);
        Send();
    }
}

static int Poll(TuiInput *in)
{
    if (resized) {
        resized = 0;
        memset(in, 0, sizeof *in);
        in->type = TUI_IN_RESIZE;   /* 全体を描き直す */
        return 1;
    }
    return sendProc && TuiVtIn_Next(in);
}

static void Beep(void)
{
    if (sendProc) {
        TuiVtOut_Add("\a");
        Send();
    }
}

static void SetClipboard(const char *s, size_t n)
{
    size_t len;
    char *seq;
    if (!sendProc || !(seq = TuiVtOut_Clipboard(s, n, &len))) {
        return;
    }
    sendProc(seq, len);
    free(seq);
}

static void SetTitle(const char *s)
{
    snprintf(title, sizeof title, "%s", s);
    SendTitle();
}

static void Notify(void (*ready)(void))
{
    readyProc = ready;
    if (!ready && readyPending) {
        Tcl_CancelIdleCall(CallReady, NULL);
        readyPending = 0;
    }
}

const TuiBackend tuiDisplayBackend = {"display",    0,    Start, Stop,   Size,     Put,  Flush, Poll, Beep,
                                      SetClipboard, NULL, NULL,  Notify, SetTitle, NULL, NULL};
