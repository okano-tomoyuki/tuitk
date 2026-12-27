"""tuish: Tcl/Tkのスクリプトを端末で動かす(app/tuish.cと同じ使い方)。pipで入れたときのtuishの実体。

    tuish ?option ...? ?script.tcl ?arg ...??
    tuish --attach ?名前?
    tuish --view ?名前?

標準の_tkinterでTclのインタプリタを作り、wheelに入っているtuitkを読み込む。Tclのコマンドを直に呼ぶので、
Pythonのtkinterは使わない。スクリプトはOSの文字コードに関わらずUTF-8として読む。
"""
import sys

from . import _loader

USAGE = """\
usage: {0} ?option ...? ?script.tcl ?arg ...??

Runs a Tcl/Tk script in the terminal. Without a script, opens an empty window and a console.

       {0} --attach ?name?
       {0} --view ?name?

options:
  --opts list           tuitk options, as in TUITK_OPTS (such as x11,root:zoomed), after those in TUITK_OPTS
  --console             F12 opens and closes a console to run Tcl commands in the running script
  --allow-attach[=name] let you attach to the running script from another terminal (also TUITK_OPTS=attach)
  --attach ?name?       attach to a running program and run commands in it
  --view ?name?         show the screen of a program started with TUITK_OPTS=display:name
                        (Ctrl-] detaches; change it with TUITK_OPTS=detach-key:ctrl-x)
  --help                show this message

Attach needs TUITK_ATTACH_PASSWORD or TUITK_ATTACH_PASSWORD_FILE, or TUITK_OPTS=attach-auth:generate|none."""


def _exit(tk, code):
    """Tclのexitで終わる(tuishと同じく、Tclの終了処理で端末を戻し、チャネルを書き出す)。"""
    sys.stdout.flush()
    sys.stderr.flush()
    tk.call("exit", code)
    return code     # 届かない


def main(argv=None):
    argv = list(sys.argv if argv is None else argv)
    prog = "tuish"
    args = argv[1:]
    console = False
    allow = None
    connect = None      # "Client"(--attach)か"View"(--view)
    while args and args[0].startswith("--"):
        arg = args.pop(0)
        if arg == "--":
            break
        if arg == "--opts" or arg.startswith("--opts="):
            if arg == "--opts":
                if not args:
                    print("%s: --opts needs a list such as x11,root:zoomed" % prog, file=sys.stderr)
                    return 2
                value = args.pop(0)
            else:
                value = arg[7:]
            try:
                _loader.set_options(value)
            except ValueError as e:
                print("%s: --opts: %s" % (prog, e), file=sys.stderr)
                return 2
        elif arg == "--console":
            console = True
        elif arg == "--allow-attach":
            allow = "on"
        elif arg.startswith("--allow-attach="):
            allow = arg[15:]
        elif arg in ("--attach", "--view"):
            connect = "Client" if arg == "--attach" else "View"
            break
        elif arg == "--help":
            print(USAGE.format(prog))
            return 0
        else:
            print("%s: unknown option %s" % (prog, arg), file=sys.stderr)
            print(USAGE.format(prog), file=sys.stderr)
            return 2
    if connect:
        # 繋ぐ側は待ち受けない(podman execなどで、アプリと同じTUITK_OPTSを受け継いでいても)
        _loader.set_options("attach:,display:")
    elif allow is None:
        allow = _loader.option("attach")

    tk = _loader._tkinter.create(None, "tuish", "Tk", False, True, False, False, None)
    # _tkinterはexitを消している(Pythonを止めてしまうため)。tuishでは、スクリプトのexitでプロセスを終える。
    # 子のインタプリタのexitを呼ぶ。Tclの終了処理(端末を戻す、チャネルを書き出す)も行われる。子は-safeで作る:
    # 普通の子はinit.tclを探すが、WindowsのPythonではtcl_libraryが親にしか設定されておらず、見つからない
    tk.call("interp", "create", "-safe", "tuish_exit")
    tk.call("interp", "expose", "tuish_exit", "exit")
    tk.call("interp", "alias", "", "exit", "tuish_exit", "exit")
    script = args[0] if args and not connect else None
    tk.call("set", "argv0", script if script is not None else argv[0])
    tk.call("set", "argv", tuple(args[1:]) if script is not None else ())
    tk.call("set", "argc", len(args) - 1 if script is not None else 0)
    tk.call("set", "tcl_interactive", 0 if script is not None else 1)
    try:
        tk.call("load", _loader.LIBRARY, "Tuitk")
    except _loader._tkinter.TclError as e:
        print(e, file=sys.stderr)
        return 1

    try:
        if connect:
            code = tk.call("::tuitk::attach::" + connect, args[0] if args else "")
            try:
                code = int(code)
            except ValueError:
                code = -1
            if code >= 0:
                return _exit(tk, code)      # 標準入力のコマンドを送り終えた
        elif allow:
            tk.call("::tuitk::attach::FromEnv", allow)
        if console:
            tk.call("::tuitk::console::BindKey")
    except _loader._tkinter.TclError as e:
        print("%s: %s" % (prog, e), file=sys.stderr)
        return _exit(tk, 1)

    try:
        if connect:
            pass
        elif script is not None:
            tk.call("source", "-encoding", "utf-8", script)
        else:
            tk.call("::tuitk::console::Interactive")
    except _loader._tkinter.TclError as e:
        info = tk.call("set", "::errorInfo") or str(e)
        _loader._lib.Tuitk_Shutdown()   # 画面を戻してからでないと、メッセージが消えてしまう
        print(info, file=sys.stderr)
        return _exit(tk, 1)

    lib = _loader._lib
    if lib.Tuitk_GetNumMainWindows() > 0:
        # 画面を開く。開けなければ、tuitkが理由を表示して最初の窓を壊す(Tkの"no display"に相当)
        tk.call("update", "idletasks")
        if lib.Tuitk_GetNumMainWindows() == 0 and not lib.Tuitk_ScreenIsOpen():
            return _exit(tk, 1)
    while lib.Tuitk_GetNumMainWindows() > 0:
        tk.dooneevent(0)
    return _exit(tk, 0)


if __name__ == "__main__":
    sys.exit(main())
