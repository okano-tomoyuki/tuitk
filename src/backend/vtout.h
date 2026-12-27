/*
 * vtout.h -- セルを、端末へ送る文字列(VTエスケープシーケンス)に変える
 *
 * OSにも端末にも触れない。組み立てた文字列はUTF-8で、送るのは呼び出し側が行う。
 */
#ifndef TUITK_VTOUT_H
#define TUITK_VTOUT_H

#include "backend.h"

#define VT_TRUECOLOR 0x1000000

/* 画面を開くときと閉じるときに端末へ送る並び(ansiのバックエンドと、--viewの表示側が使う)。 */
/* ボタンを押していない間の移動(1003)に対応しない端末では、ドラッグ中の移動(1002)だけになる。 */
/* >3uは、Kittyのキーボード方式で、キーの区別(1)と、離したことの知らせ(2)を頼む。対応しない端末は無視する。 */
/* 1004はフォーカスの知らせ。22;0tと23;0tは、題名をしまっておき、終わるときに戻す(xterm。対応しない端末は無視する)。 */
#define TUI_VT_ENTER                                                                                                   \
    "\033[22;0t\033[?1049h\033[2J\033[?25l\033[?7l\033[?1002h\033[?1003h\033[?1006h\033[?2004h\033[?1004h\033[>3u"     \
    "\033[>4;2m"
#define TUI_VT_LEAVE                                                                                                   \
    "\033[>4m\033[<u\033[?1004l\033[?2004l\033[?1006l\033[?1003l\033[?1002l\033[0m\033[2J\033[H\033[?7h\033[?25h"      \
    "\033[?1049l\033[23;0t"

/* 端末の色数。TUITK_OPTSのcolors、TERM(termがNULLなら空とみなす)、COLORTERMから決める。分からなければ16。 */
int TuiVtOut_Colors(const char *term);

/* colorsは端末の色数(VT_TRUECOLOR、256、16、8、0)。utf8が0なら、罫線などをASCIIで代用する。 */
void TuiVtOut_Init(int colors, int utf8);
void TuiVtOut_Free(void);

void TuiVtOut_Add(const char *s);
void TuiVtOut_Put(int x, int y, const TuiCell *c, int n);
void TuiVtOut_Flush(int cx, int cy);

/* セル(x, y)の位置に、そのまま送る並び(sixel)を加える。 */
void TuiVtOut_Image(int x, int y, const char *data, size_t n);

/*
 * 画像の問い合わせ(TUI_VT_GRAPHICS_QUERY)への返事を1つ読む。seqはESC [から終わりの文字までの並び。
 * DA1の返事なら1を返し、sixelが使えるかを*sixelに入れる。セルのピクセル数(16t)や窓のピクセル数(14t)の
 * 返事なら、cell_w、cell_h、win_w、win_hに入れて0を返す。どれでもなければ-1。
 */
int TuiVtOut_GraphicsReply(const char *seq, int *sixel, int *cell_w, int *cell_h, int *win_w, int *win_h);
#define TUI_VT_GRAPHICS_QUERY "\033[16t\033[14t\033[c"

/* 前回のTuiVtOut_Takeの後に組み立てた文字列。*nが0なら送るものは無い。 */
const char *TuiVtOut_Take(size_t *n);

/* OSC 52でクリップボードに書く並び(mallocした文字列、*lenはその長さ)。長すぎれば(1MB超)NULL。 */
char *TuiVtOut_Clipboard(const char *s, size_t n, size_t *len);

#endif
