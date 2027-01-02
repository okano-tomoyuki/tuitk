/* ipc_posix.c -- tuitk::attachの待ち受けと接続(LinuxとmacOS。Unixドメインソケット) */
#if defined(__linux__) && !defined(_GNU_SOURCE)
#  define _GNU_SOURCE   /* struct ucred */
#endif
#ifndef _XOPEN_SOURCE
#  define _XOPEN_SOURCE 700
#endif
#ifndef _DEFAULT_SOURCE
#  define _DEFAULT_SOURCE
#endif
#if defined(__APPLE__) && !defined(_DARWIN_C_SOURCE)
#  define _DARWIN_C_SOURCE   /* getpeereid、SO_NOSIGPIPE */
#endif
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>
#include <tcl.h>
#include "ipc.h"

#ifdef __linux__
#  define ABSTRACT 1   /* 抽象名前空間(ファイルを作らない) */
#else
#  define ABSTRACT 0
#endif
#ifdef MSG_NOSIGNAL
#  define SEND_FLAGS MSG_NOSIGNAL
#else
#  define SEND_FLAGS 0
#endif

struct TuiIpcConn {
    int fd;
    TuiIpcServer *server;   /* クライアント側ではNULL */
    TuiIpcConn *next;
};

struct TuiIpcServer {
    int fd;
    TuiIpcHandlers h;
    void *cd;
    TuiIpcConn *conns;
    char path[sizeof(((struct sockaddr_un *)0)->sun_path)];   /* ファイルのとき、消すために覚える */
};

int TuiIpc_ValidName(const char *name)
{
    size_t i, n = strlen(name);
    if (n < 1 || n > 40) {
        return 0;
    }
    for (i = 0; i < n; i++) {
        char c = name[i];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' || c == '_' ||
              c == '-')) {
            return 0;
        }
    }
    return name[0] != '.';
}

#if !ABSTRACT
/* 本人だけが入れるディレクトリ。無ければ作り、他人のものや、他人も入れるものなら使わない */
static int Directory(char *dir, size_t n, char *err, size_t errlen)
{
    const char *tmp = getenv("TMPDIR");
    struct stat st;
    size_t len;
    if (!tmp || tmp[0] != '/') {
        tmp = "/tmp";
    }
    len = strlen(tmp);
    while (len > 1 && tmp[len - 1] == '/') {
        len--;
    }
    if ((size_t)snprintf(dir, n, "%.*s/tuitk-%u", (int)len, tmp, (unsigned)geteuid()) >= n) {
        snprintf(err, errlen, "the temporary directory path is too long");
        return 0;
    }
    if (mkdir(dir, 0700) != 0 && errno != EEXIST) {
        snprintf(err, errlen, "cannot create %s: %s", dir, strerror(errno));
        return 0;
    }
    if (lstat(dir, &st) != 0 || !S_ISDIR(st.st_mode) || st.st_uid != geteuid() || (st.st_mode & 077)) {
        snprintf(err, errlen, "%s must be a directory that only you can use", dir);
        return 0;
    }
    return 1;
}
#endif

/* 名前からアドレスを作る。成功ならアドレスの長さ、失敗なら0 */
static socklen_t Address(const char *name, struct sockaddr_un *a, char *err, size_t errlen)
{
    memset(a, 0, sizeof *a);
    a->sun_family = AF_UNIX;
    if (!TuiIpc_ValidName(name)) {
        snprintf(err, errlen, "bad name \"%s\": use 1 to 40 letters, digits, '.', '_' or '-'", name);
        return 0;
    }
#if ABSTRACT
    {
        int n = snprintf(a->sun_path + 1, sizeof a->sun_path - 1, "tuitk-%u-%s", (unsigned)geteuid(), name);
        return (socklen_t)(offsetof(struct sockaddr_un, sun_path) + 1 + (size_t)n);
    }
#else
    {
        char dir[sizeof a->sun_path];
        if (!Directory(dir, sizeof dir, err, errlen)) {
            return 0;
        }
        if ((size_t)snprintf(a->sun_path, sizeof a->sun_path, "%s/%s", dir, name) >= sizeof a->sun_path) {
            snprintf(err, errlen, "the socket path is too long (set TMPDIR to a shorter directory)");
            return 0;
        }
        return (socklen_t)sizeof *a;
    }
#endif
}

/* 相手のプロセスが同じユーザーか */
static int SameUser(int fd)
{
#if defined(SO_PEERCRED)
    struct ucred cred;
    socklen_t len = sizeof cred;
    return getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &cred, &len) == 0 && cred.uid == geteuid();
#else
    uid_t uid;
    gid_t gid;
    return getpeereid(fd, &uid, &gid) == 0 && uid == geteuid();
#endif
}

static void NoSigpipe(int fd)
{
#ifdef SO_NOSIGPIPE
    int one = 1;
    setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof one);
#else
    (void)fd;
#endif
}

/* ---------------------------------------------------------------- 相手を待ってから終わる */

static const int quitSignals[] = {SIGTERM, SIGHUP, SIGINT};

enum { QUIT = sizeof quitSignals / sizeof quitSignals[0] };
static struct sigaction oldQuit[QUIT];
static volatile sig_atomic_t quitFd = -1, quitWait;
static pid_t quitOwner;              /* forkした子プロセスは、親の接続に触れない */

static long Now(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (long)(t.tv_sec % 1000000) * 1000 + t.tv_nsec / 1000000;
}

/* シグナルハンドラの中からも呼ぶ。送っている途中かもしれないので、何も書かずに、送る向きだけを閉じる。 */
static void Finish(int fd, int ms)
{
    long end = Now() + ms, left;
    char b[1024];
    if (shutdown(fd, SHUT_WR) != 0) {
        return;
    }
    while ((left = end - Now()) > 0) {
        struct pollfd p;
        ssize_t n;
        p.fd = fd;
        p.events = POLLIN;
        p.revents = 0;
        if (poll(&p, 1, (int)left) <= 0) {
            continue;
        }
        n = read(fd, b, sizeof b);
        if (n == 0 || (n < 0 && errno != EINTR && errno != EAGAIN && errno != EWOULDBLOCK)) {
            return;
        }
    }
}

/* 相手を待ってから、本来の動作(終了)に任せる。SA_RESETHANDで、既定の動作に戻してある。 */
static void OnQuit(int sig)
{
    int fd = quitFd;
    quitFd = -1;
    if (getpid() == quitOwner) {
        if (fd >= 0) {
            Finish(fd, quitWait);
        }
        if (getpid() == 1) {
            _exit(128 + sig);   /* コンテナの最初のプロセスは、既定の動作では終わらない */
        }
    }
    raise(sig);
}

static void Unguard(int fd)
{
    int i;
    if (quitFd < 0 || quitFd != fd) {
        return;
    }
    quitFd = -1;
    for (i = 0; i < QUIT; i++) {
        struct sigaction now;
        sigaction(quitSignals[i], NULL, &now);
        if (!(now.sa_flags & SA_SIGINFO) && now.sa_handler == OnQuit) {
            sigaction(quitSignals[i], &oldQuit[i], NULL);
        }
    }
}

void TuiIpc_Finish(TuiIpcConn *c, int ms)
{
    if (c->fd >= 0) {
        Finish(c->fd, ms);
    }
}

void TuiIpc_FinishOnSignal(TuiIpcConn *c, int ms)
{
    int i;
    Unguard(quitFd);
    if (c->fd < 0) {
        return;
    }
    quitOwner = getpid();
    quitWait = ms;
    quitFd = c->fd;
    for (i = 0; i < QUIT; i++) {
        struct sigaction sa;
        sigaction(quitSignals[i], NULL, &oldQuit[i]);
        if ((oldQuit[i].sa_flags & SA_SIGINFO) || oldQuit[i].sa_handler != SIG_DFL) {
            continue;
        }
        memset(&sa, 0, sizeof sa);
        sa.sa_handler = OnQuit;
        sa.sa_flags = (int)SA_RESETHAND;
        sigemptyset(&sa.sa_mask);
        sigaction(quitSignals[i], &sa, NULL);
    }
}

/* ---------------------------------------------------------------- サーバー */

static void Unlink(TuiIpcConn *c)
{
    TuiIpcConn **p;
    for (p = &c->server->conns; *p; p = &(*p)->next) {
        if (*p == c) {
            *p = c->next;
            break;
        }
    }
}

static void OnData(ClientData cd, int mask)
{
    TuiIpcConn *c = (TuiIpcConn *)cd;
    TuiIpcServer *s = c->server;
    char buf[4096];
    ssize_t n;
    (void)mask;
    n = read(c->fd, buf, sizeof buf);
    if (n < 0 && (errno == EAGAIN || errno == EINTR)) {
        return;
    }
    if (n <= 0) {
        Tcl_DeleteFileHandler(c->fd);
        Unguard(c->fd);
        close(c->fd);
        c->fd = -1;
        Unlink(c);
        s->h.closed(s->cd, c);
        Tcl_EventuallyFree(c, TCL_DYNAMIC);
        return;
    }
    Tcl_Preserve(c);
    s->h.received(s->cd, c, buf, (size_t)n);
    Tcl_Release(c);
}

static void OnAccept(ClientData cd, int mask)
{
    TuiIpcServer *s = (TuiIpcServer *)cd;
    TuiIpcConn *c;
    int fd = accept(s->fd, NULL, NULL);
    (void)mask;
    if (fd < 0) {
        return;
    }
    if (!SameUser(fd)) {
        close(fd);   /* ほかのユーザーには、何も返さずに切る */
        return;
    }
    fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) | O_NONBLOCK);
    fcntl(fd, F_SETFD, FD_CLOEXEC);
    NoSigpipe(fd);
    c = (TuiIpcConn *)ckalloc(sizeof *c);
    c->fd = fd;
    c->server = s;
    c->next = s->conns;
    s->conns = c;
    Tcl_CreateFileHandler(fd, TCL_READABLE, OnData, c);
    s->h.accepted(s->cd, c);
}

TuiIpcServer *TuiIpc_Listen(const char *name, const TuiIpcHandlers *h, void *cd, char *err, size_t errlen)
{
    struct sockaddr_un a;
    socklen_t len = Address(name, &a, err, errlen);
    TuiIpcServer *s;
    int fd;
    if (!len) {
        return NULL;
    }
    if ((fd = socket(AF_UNIX, SOCK_STREAM, 0)) < 0) {
        snprintf(err, errlen, "cannot create a socket: %s", strerror(errno));
        return NULL;
    }
    fcntl(fd, F_SETFD, FD_CLOEXEC);
    if (bind(fd, (struct sockaddr *)&a, len) != 0) {
        int e = errno;
#if !ABSTRACT
        /* 前に異常終了して残ったファイルなら、つながらないので消してやり直す */
        if (e == EADDRINUSE) {
            int probe = socket(AF_UNIX, SOCK_STREAM, 0);
            int alive = probe >= 0 && connect(probe, (struct sockaddr *)&a, len) == 0;
            if (probe >= 0) {
                close(probe);
            }
            if (!alive && unlink(a.sun_path) == 0 && bind(fd, (struct sockaddr *)&a, len) == 0) {
                e = 0;
            }
        }
#endif
        if (e) {
            close(fd);
            snprintf(err, errlen, e == EADDRINUSE ? "the name \"%s\" is already in use" : "cannot listen as \"%s\": %s",
                     name, strerror(e));
            return NULL;
        }
    }
    if (listen(fd, 4) != 0) {
        snprintf(err, errlen, "cannot listen: %s", strerror(errno));
        close(fd);
        return NULL;
    }
    fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) | O_NONBLOCK);
    s = (TuiIpcServer *)ckalloc(sizeof *s);
    memset(s, 0, sizeof *s);
    s->fd = fd;
    s->h = *h;
    s->cd = cd;
#if !ABSTRACT
    strcpy(s->path, a.sun_path);
#endif
    Tcl_CreateFileHandler(fd, TCL_READABLE, OnAccept, s);
    return s;
}

void TuiIpc_Close(TuiIpcConn *c)
{
    if (c->fd < 0) {
        return;
    }
    if (c->server) {
        Tcl_DeleteFileHandler(c->fd);
        Unlink(c);
        Unguard(c->fd);
    }
    close(c->fd);
    c->fd = -1;
    if (c->server) {
        Tcl_EventuallyFree(c, TCL_DYNAMIC);
    } else {
        ckfree(c);
    }
}

void TuiIpc_Stop(TuiIpcServer *s)
{
    while (s->conns) {
        TuiIpc_Close(s->conns);
    }
    Tcl_DeleteFileHandler(s->fd);
    close(s->fd);
    if (s->path[0]) {
        unlink(s->path);
    }
    ckfree(s);
}

int TuiIpc_Send(TuiIpcConn *c, const char *data, size_t n)
{
    while (n > 0) {
        ssize_t w = send(c->fd, data, n, SEND_FLAGS);
        if (w > 0) {
            data += w;
            n -= (size_t)w;
        } else if (w < 0 && errno == EINTR) {
            continue;
        } else if (w < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            struct pollfd p;
            p.fd = c->fd;
            p.events = POLLOUT;
            if (poll(&p, 1, 5000) <= 0) {
                return 0;   /* 相手が読まないまま5秒たった */
            }
        } else {
            return 0;
        }
    }
    return 1;
}

/* ---------------------------------------------------------------- クライアント */

TuiIpcConn *TuiIpc_Connect(const char *name, char *err, size_t errlen)
{
    struct sockaddr_un a;
    socklen_t len = Address(name, &a, err, errlen);
    TuiIpcConn *c;
    int fd;
    if (!len) {
        return NULL;
    }
    if ((fd = socket(AF_UNIX, SOCK_STREAM, 0)) < 0) {
        snprintf(err, errlen, "cannot create a socket: %s", strerror(errno));
        return NULL;
    }
    fcntl(fd, F_SETFD, FD_CLOEXEC);
    if (connect(fd, (struct sockaddr *)&a, len) != 0) {
        int e = errno;
        close(fd);
        snprintf(err, errlen,
                 e == ECONNREFUSED || e == ENOENT ? "no program is accepting attach as \"%s\""
                                                  : "cannot attach to \"%s\": %s",
                 name, strerror(e));
        return NULL;
    }
    if (!SameUser(fd)) {
        close(fd);
        snprintf(err, errlen, "\"%s\" is run by another user", name);
        return NULL;
    }
    NoSigpipe(fd);
    c = (TuiIpcConn *)ckalloc(sizeof *c);
    c->fd = fd;
    c->server = NULL;
    c->next = NULL;
    return c;
}

int TuiIpc_Recv(TuiIpcConn *c, char *buf, size_t n)
{
    for (;;) {
        ssize_t r = read(c->fd, buf, n);
        if (r >= 0) {
            return (int)r;
        }
        if (errno != EINTR) {
            return -1;
        }
    }
}

int TuiIpc_WaitWithTerminal(TuiIpcConn *c, int ms)
{
    struct pollfd p[2];
    int n, r = 0;
    p[0].fd = c->fd;
    p[1].fd = STDIN_FILENO;
    p[0].events = p[1].events = POLLIN;
    p[0].revents = p[1].revents = 0;
    n = poll(p, 2, ms);
    if (n < 0) {
        return errno == EINTR ? 0 : -1;   /* 端末の大きさが変わった(SIGWINCH)など */
    }
    if (p[0].revents) {
        r |= 1;
    }
    if (p[1].revents) {
        r |= 2;
    }
    return r;
}

void TuiIpc_List(void (*fn)(void *cd, const char *name), void *cd)
{
#if ABSTRACT
    /* 待ち受けているソケット(フラグ00010000)のうち、自分の名前の形のもの */
    char prefix[64], line[512];
    FILE *f = fopen("/proc/net/unix", "r");
    size_t plen;
    if (!f) {
        return;
    }
    plen = (size_t)snprintf(prefix, sizeof prefix, "@tuitk-%u-", (unsigned)geteuid());
    while (fgets(line, sizeof line, f)) {
        char path[256] = "";
        unsigned long flags = 0;
        if (sscanf(line, "%*s %*s %*s %lx %*s %*s %*s %255s", &flags, path) == 2 && (flags & 0x10000) &&
            strncmp(path, prefix, plen) == 0 && TuiIpc_ValidName(path + plen)) {
            fn(cd, path + plen);
        }
    }
    fclose(f);
#else
    char dir[sizeof(((struct sockaddr_un *)0)->sun_path)], err[256];
    DIR *d;
    struct dirent *e;
    if (!Directory(dir, sizeof dir, err, sizeof err) || !(d = opendir(dir))) {
        return;
    }
    while ((e = readdir(d)) != NULL) {
        if (TuiIpc_ValidName(e->d_name)) {
            fn(cd, e->d_name);
        }
    }
    closedir(d);
#endif
}

char *TuiIpc_ReadSecret(const char *prompt)
{
    struct termios old, quiet;
    char buf[1024];
    char *res = NULL;
    FILE *tty = fopen("/dev/tty", "r+");
    int hidden;
    if (!tty) {
        return NULL;
    }
    fputs(prompt, tty);
    fflush(tty);
    hidden = tcgetattr(fileno(tty), &old) == 0;
    if (hidden) {
        quiet = old;
        quiet.c_lflag &= ~(tcflag_t)ECHO;
        tcsetattr(fileno(tty), TCSAFLUSH, &quiet);
    }
    if (fgets(buf, sizeof buf, tty)) {
        size_t n = strcspn(buf, "\r\n");
        buf[n] = '\0';
        res = (char *)malloc(n + 1);
        if (res) {
            memcpy(res, buf, n + 1);
        }
    }
    if (hidden) {
        tcsetattr(fileno(tty), TCSAFLUSH, &old);
    }
    fputs("\n", tty);
    fclose(tty);
    memset(buf, 0, sizeof buf);
    return res;
}
