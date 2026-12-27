/*
 * tuitk_opts.c -- tuitkの指定(環境変数TUITK_OPTS、--opts、tuitk::option)
 *
 * TUITK_OPTS=x11,root:zoomed,web:0.0.0.0:8080 のように、カンマで区切って並べる。名前と値は最初の":"で分け、
 * 値の無い名前は"on"とみなす。同じ名前は後のものが勝つ。x11のような束ねた名前は、いくつかの指定に広げる。
 *
 * 環境変数(TkのDISPLAYに当たる)を先に読み、tuishやpython -m tuitkinterの--opts(Tuitk_SetOptions)を後に重ねる。
 * 環境変数の誤りは警告にとどめ、--optsとtuitk::optionの誤りはエラーにする。
 * Tclを初期化する前(tuishの引数を読むとき、Pythonのimportのとき)にも使うので、メモリはmallocで取る。
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "tuitk_int.h"

typedef struct {
    const char *name;
    const char *values;    /* 取りうる値を空白で区切ったもの。NULLなら何でもよい */
    int runtime;           /* 動いている間にtuitk::optionで変えても効く */
    const char *old;       /* 以前の環境変数の名前。設定されていれば警告する */
} OptDef;

/* 名前の順に並べる(tuitk::optionが返す順)。 */
static const OptDef defs[] = {
    {"ambiguous", "1 2", 0, "TUITK_AMBIGUOUS"},
    {"attach", NULL, 0, "TUITK_ATTACH"},
    {"attach-auth", "generate none", 0, "TUITK_ATTACH_AUTH"},
    {"backend", NULL, 0, "TUITK_BACKEND"},
    {"cell-pixels", NULL, 0, "TUITK_CELL_PIXELS"},
    {"colors", "truecolor 256 16 8 0", 0, "TUITK_COLORS"},
    {"console", "new", 0, "TUITK_CONSOLE"},
    {"detach-key", NULL, 0, NULL},
    {"display", NULL, 0, NULL},
    {"graphics", "auto sixel off", 0, "TUITK_GRAPHICS"},
    {"max-fps", NULL, 0, "TUITK_MAX_FPS"},
    {"output", "pass", 0, "TUITK_OUTPUT"},
    {"root", "normal zoomed fullscreen", 0, "TUITK_ROOT"},
    {"size", NULL, 0, "TUITK_SIZE"},
    {"taskbar", "on off auto", 0, "TUITK_TASKBAR"},
    {"title", "on off", 1, "TUITK_TITLE"},
    {"web", NULL, 0, "TUITK_WEB"},
    {"wheel", "mousewheel buttons", 1, NULL},
};
#define NDEFS ((int)(sizeof defs / sizeof defs[0]))

/* 束ねた名前。値がoffなら何もしない。 */
static const struct {
    const char *name, *list;
} bundles[] = {
    {"x11", "wheel:buttons"},   /* X11のTk 8.6と同じ動き */
};

static char *values[NDEFS];
static int loaded;
static char error[256];

static int Find(const char *name, size_t len)
{
    int i;
    for (i = 0; i < NDEFS; i++) {
        if (strlen(defs[i].name) == len && strncmp(defs[i].name, name, len) == 0) {
            return i;
        }
    }
    return -1;
}

static int Allowed(const OptDef *d, const char *value)
{
    const char *p = d->values;
    size_t len = strlen(value);
    if (!p || !*value) {
        return 1;
    }
    while (*p) {
        size_t n = strcspn(p, " ");
        if (n == len && strncmp(p, value, n) == 0) {
            return 1;
        }
        p += n;
        p += strspn(p, " ");
    }
    return 0;
}

/* 一つの値を置く。空の値は指定を消す(既定に戻す)。 */
static void Store(int i, const char *value)
{
    free(values[i]);
    values[i] = NULL;
    if (*value) {
        size_t n = strlen(value) + 1;
        values[i] = (char *)malloc(n);
        if (values[i]) {
            memcpy(values[i], value, n);
        }
    }
}

/* 並びを読む。誤りがあればerrorに書いて-1を返す。誤りの無い項目は、誤りがあっても置く。 */
static int Parse(const char *list, int depth)
{
    int result = 0;
    const char *p = list;
    while (*p) {
        size_t n = strcspn(p, ","), nameLen;
        const char *colon = memchr(p, ':', n);
        char value[1024];
        int i, b;
        nameLen = colon ? (size_t)(colon - p) : n;
        if (colon) {
            size_t vlen = n - nameLen - 1;
            if (vlen >= sizeof value) {
                vlen = sizeof value - 1;
            }
            memcpy(value, colon + 1, vlen);
            value[vlen] = '\0';
        } else {
            strcpy(value, "on");
        }
        if (nameLen == 0) {
            if (n > 0) {
                snprintf(error, sizeof error, "missing name before \":\" in \"%.*s\"", (int)n, p);
                result = -1;
            }
        } else if ((i = Find(p, nameLen)) >= 0) {
            if (Allowed(&defs[i], value)) {
                Store(i, value);
            } else {
                snprintf(error, sizeof error, "bad value \"%.64s\" for %s: should be one of %s", value, defs[i].name,
                         defs[i].values);
                result = -1;
            }
        } else {
            for (b = 0; b < (int)(sizeof bundles / sizeof bundles[0]); b++) {
                if (strlen(bundles[b].name) == nameLen && strncmp(bundles[b].name, p, nameLen) == 0) {
                    break;
                }
            }
            if (b < (int)(sizeof bundles / sizeof bundles[0]) && depth == 0) {
                if (strcmp(value, "on") == 0) {
                    Parse(bundles[b].list, 1);
                } else if (strcmp(value, "off") != 0) {
                    snprintf(error, sizeof error, "bad value \"%.64s\" for %s: should be on or off", value,
                             bundles[b].name);
                    result = -1;
                }
            } else {
                snprintf(error, sizeof error, "unknown option \"%.*s\"", (int)nameLen, p);
                result = -1;
            }
        }
        p += n;
        if (*p == ',') {
            p++;
        }
    }
    return result;
}

static void Load(void)
{
    const char *env;
    int i;
    if (loaded) {
        return;
    }
    loaded = 1;
    env = getenv("TUITK_OPTS");
    if (env && Parse(env, 0) != 0) {
        fprintf(stderr, "tuitk: TUITK_OPTS: %s\n", error);
    }
    for (i = 0; i < NDEFS; i++) {
        const char *old = defs[i].old ? getenv(defs[i].old) : NULL;
        if (old && *old) {
            fprintf(stderr, "tuitk: %s is no longer read: use TUITK_OPTS=%s:%s\n", defs[i].old, defs[i].name, old);
        }
    }
}

const char *TuiOpts_Get(const char *name)
{
    int i;
    Load();
    i = Find(name, strlen(name));
    return i >= 0 ? values[i] : NULL;
}

int TuiOpts_Is(const char *name, const char *value)
{
    const char *v = TuiOpts_Get(name);
    return v && strcmp(v, value) == 0;
}

/* tuishやpython -m tuitkinterの--opts。環境変数の後に重ねる。成功ならNULL、誤りならその説明を返す。 */
const char *Tuitk_SetOptions(const char *list)
{
    Load();
    error[0] = '\0';
    return Parse(list ? list : "", 0) == 0 ? NULL : error;
}

const char *Tuitk_GetOption(const char *name)
{
    return TuiOpts_Get(name);
}

/*
 * tuitk::option                すべての名前と値の組(指定の無いものは空)
 * tuitk::option name           その値
 * tuitk::option name value     動いている間に変えても効くもの(wheel、title)だけ変えられる。空なら既定に戻す
 */
int TuiOpts_Cmd(ClientData cd, Tcl_Interp *interp, int objc, Tcl_Obj *const objv[])
{
    const char *name;
    int i;
    TUI_UNUSED(cd);
    Load();
    if (objc == 1) {
        Tcl_Obj *list = Tcl_NewListObj(0, NULL);
        for (i = 0; i < NDEFS; i++) {
            Tcl_ListObjAppendElement(NULL, list, Tcl_NewStringObj(defs[i].name, -1));
            Tcl_ListObjAppendElement(NULL, list, Tcl_NewStringObj(values[i] ? values[i] : "", -1));
        }
        Tcl_SetObjResult(interp, list);
        return TCL_OK;
    }
    if (objc > 3) {
        Tcl_WrongNumArgs(interp, 1, objv, "?name ?value??");
        return TCL_ERROR;
    }
    name = Tcl_GetString(objv[1]);
    if ((i = Find(name, strlen(name))) < 0) {
        Tcl_SetObjResult(interp, Tcl_ObjPrintf("unknown option \"%s\"", name));
        return TCL_ERROR;
    }
    if (objc == 3) {
        const char *value = Tcl_GetString(objv[2]);
        if (!defs[i].runtime) {
            Tcl_SetObjResult(interp, Tcl_ObjPrintf("%s can only be set at startup, with TUITK_OPTS or --opts", name));
            return TCL_ERROR;
        }
        if (!Allowed(&defs[i], value)) {
            Tcl_SetObjResult(
                interp, Tcl_ObjPrintf("bad value \"%.64s\" for %s: should be one of %s", value, name, defs[i].values));
            return TCL_ERROR;
        }
        Store(i, value);
    }
    Tcl_SetObjResult(interp, Tcl_NewStringObj(values[i] ? values[i] : "", -1));
    return TCL_OK;
}
