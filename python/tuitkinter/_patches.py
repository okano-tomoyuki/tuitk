"""本物のTkのCの関数を直接呼ぶライブラリを、tuitkで動くように差し替える。

対象は、PillowのImageTk(画像の受け渡し)と、matplotlibのTkAgg(図の描き込み)。どちらも、
_tkinterのインタプリタのアドレスを受け取って、Tk_FindPhotoなどを呼ぶ。tuitkのインタプリタには本物のTkが
無いので、そのままではPythonごと落ちるか、TclErrorになる。

差し替えるのは、モジュールが読み込まれたとき(読み込み済みなら、すぐ)。差し替えた関数は、tuitkの
インタプリタのときだけ働き、本物のTkのときは元の関数を呼ぶ。import tuitkinter で使うときは、
同じプログラムの中で本物のtkinterも使えるため。

画素は、tuitkのphotoが受け付ける生のRGBA(put -format {rgba -width 幅})で渡す。
"""
import importlib.abc
import importlib.machinery
import sys
import warnings

from . import _loader


def _put_rgba(tk, photo, data, width, x=0, y=0):
    """RGBAのバイト列を、photoの(x, y)から置く。"""
    tk.call(photo, "put", data, "-format", "rgba -width %d" % width, "-to", x, y)


# ------------------------------------------------------------------ Pillow

def _patch_imagetk(mod):
    original_paste = mod.PhotoImage.paste
    original_getimage = mod.getimage
    original_call = getattr(mod, "_pyimagingtkcall", None)

    def paste(self, im, *args, **kwargs):
        photo = self._PhotoImage__photo
        if not _loader.ours(photo.tk):
            return original_paste(self, im, *args, **kwargs)
        mode = self._PhotoImage__mode
        if im.mode != mode:
            im = im.convert(mode)
        if im.mode != "RGBA":
            im = im.convert("RGBA")
        _put_rgba(photo.tk, photo.name, im.tobytes(), im.width)

    def getimage(photo):
        if not _loader.ours(photo.tk):
            return original_getimage(photo)
        from PIL import Image
        data = photo.tk.call(str(photo), "data", "-format", "rgba")
        return Image.frombytes("RGBA", (photo.width(), photo.height()), bytes(data))

    def pyimagingtkcall(command, photo, ptr):
        # ここへ来るのは、Pillowの版が変わって、差し替えていない入り口から呼ばれたとき。
        # 本物のTkの関数をtuitkのインタプリタで呼ぶと落ちるので、説明付きのエラーにする。
        if _loader.ours(photo.tk):
            raise NotImplementedError("tuitkinter does not support %s of this version of Pillow" % command)
        return original_call(command, photo, ptr)

    paste.__doc__ = original_paste.__doc__
    getimage.__doc__ = original_getimage.__doc__
    mod.PhotoImage.paste = paste
    mod.getimage = getimage
    if original_call is not None:
        mod._pyimagingtkcall = pyimagingtkcall


# -------------------------------------------------------------- matplotlib

_warned = False


def _warn_cells(tk):
    """1文字が1ピクセルのままだと、図が数ピクセルの大きさになるので知らせる(一度だけ)。"""
    global _warned
    if _warned:
        return
    _warned = True
    if tuple(int(v) for v in tk.splitlist(tk.call("tuitk::pixelcell"))) == (1, 1):
        warnings.warn("matplotlib sizes figures in pixels, but one pixel is one character cell now. "
                      "Run with python -m tuitkinter --pixels 8x16, or call tuitkinter.pixelcell(8, 16) "
                      "before Tk()", RuntimeWarning, stacklevel=3)


def _patch_backend_tk(mod):
    original_blit = mod._blit
    original_tkagg = mod._tkagg

    def _blit(argsid):
        photoimage, data, offsets, bbox, comp_rule = mod._blit_args[argsid]
        tk = photoimage.tk
        if not _loader.ours(tk):
            return original_blit(argsid)
        del mod._blit_args[argsid]
        if not tk.call("info", "commands", photoimage):
            return
        if isinstance(data, tuple):
            # matplotlib 3.8までは(高さ, 幅, 画素のアドレス)。元の配列は、呼び出し元のblit()の中で生きている
            import ctypes
            import numpy as np
            height, width, address = data
            data = np.frombuffer(ctypes.string_at(address, height * width * 4), np.uint8).reshape(height, width, 4)
        height = data.shape[0]
        x1, x2, y1, y2 = bbox
        # Aggの画像は上の行から並ぶが、bboxのyは下から数える。
        block = data[height - y2:height - y1, x1:x2]
        if tuple(offsets) != (0, 1, 2, 3):
            block = block[..., list(offsets)]
        name = str(photoimage)
        if comp_rule == mod.TK_PHOTO_COMPOSITE_OVERLAY and (block[..., 3] != 255).any():
            # 半透明の部分は、今の画像に重ねる。putは置き換えなので、一度別の画像に置いてからcopyする。
            tmp = tk.call("image", "create", "photo")
            try:
                _put_rgba(tk, tmp, block.tobytes(), x2 - x1)
                tk.call(name, "copy", tmp, "-to", x1, height - y2, "-compositingrule", "overlay")
            finally:
                tk.call("image", "delete", tmp)
        else:
            _put_rgba(tk, name, block.tobytes(), x2 - x1, x1, height - y2)

    class _TkAgg:
        """_tkaggの代わり。Windowsの高DPI対応は、tuitkの窓には無いので呼ばない。"""

        def __getattr__(self, name):
            return getattr(original_tkagg, name)

        @staticmethod
        def blit(interp, *args):
            # ここへ来るのは、matplotlibの版が変わって、差し替えた_blitを通らなくなったとき。
            # 本物のTkの関数をtuitkのインタプリタで呼ぶと落ちるので、説明付きのエラーにする。
            if interp in _loader._interps:
                raise NotImplementedError("tuitkinter does not support drawing figures with this version of matplotlib")
            return original_tkagg.blit(interp, *args)

        @staticmethod
        def enable_dpi_awareness(frame, interp):
            if interp in _loader._interps:
                return False
            return original_tkagg.enable_dpi_awareness(frame, interp)

    original_init = mod.FigureCanvasTk.__init__

    def canvas_init(self, *args, **kwargs):
        original_init(self, *args, **kwargs)
        tk = self.get_tk_widget().tk
        if _loader.ours(tk):
            _warn_cells(tk)

    _blit.__doc__ = original_blit.__doc__
    canvas_init.__doc__ = original_init.__doc__
    mod._blit = _blit
    mod.FigureCanvasTk.__init__ = canvas_init
    mod._tkagg = _TkAgg()


def _replaced():
    """python -m tuitkinter のように、このプロセスのtkinterが端末版になっているか。"""
    tkinter = sys.modules.get("tkinter")
    return tkinter is not None and tkinter is sys.modules.get(_loader.PACKAGE)


def _patch_matplotlib(mod):
    # 表示先(backend)の指定が無ければ、TkAggにする。DISPLAYが無いと、matplotlibは表示しないAggを選ぶため。
    # 指定があれば(MPLBACKEND、matplotlibrc、matplotlib.use)、それに従う。
    if not _replaced():
        return
    sentinel = getattr(getattr(mod, "rcsetup", None), "_auto_backend_sentinel", None)
    if sentinel is not None and dict.__getitem__(mod.rcParams, "backend") is sentinel:
        mod.rcParams["backend"] = "TkAgg"


def _patch_cbook(mod):
    original = mod._get_running_interactive_framework

    def _get_running_interactive_framework():
        # DISPLAYが無いと"headless"になり、TkAggを使わせてもらえない。tuitkは端末に描くので、Tkを使える。
        framework = original()
        return None if framework == "headless" and _replaced() else framework

    _get_running_interactive_framework.__doc__ = original.__doc__
    mod._get_running_interactive_framework = _get_running_interactive_framework


# ------------------------------------------------------------- 差し替え

_PATCHES = {
    "PIL.ImageTk": _patch_imagetk,
    "matplotlib": _patch_matplotlib,
    "matplotlib.cbook": _patch_cbook,
    "matplotlib.backends._backend_tk": _patch_backend_tk,
}


class _Loader(importlib.abc.Loader):
    def __init__(self, loader, patch):
        self._loader = loader
        self._patch = patch

    def create_module(self, spec):
        return self._loader.create_module(spec)

    def exec_module(self, module):
        self._loader.exec_module(module)
        self._patch(module)

    def __getattr__(self, name):
        return getattr(self._loader, name)


class _Finder(importlib.abc.MetaPathFinder):
    """対象のモジュールを、普通に読み込んだあとで差し替える。"""

    def find_spec(self, fullname, path=None, target=None):
        patch = _PATCHES.get(fullname)
        if patch is None:
            return None
        for finder in sys.meta_path:
            if finder is self or not hasattr(finder, "find_spec"):
                continue
            spec = finder.find_spec(fullname, path, target)
            if spec is not None:
                if spec.loader is not None:
                    spec.loader = _Loader(spec.loader, patch)
                return spec
        return None


def install():
    """差し替えを有効にする。読み込み済みのものは、すぐに差し替える。"""
    if any(isinstance(f, _Finder) for f in sys.meta_path):
        return
    for name, patch in _PATCHES.items():
        if name in sys.modules:
            patch(sys.modules[name])
    sys.meta_path.insert(0, _Finder())
