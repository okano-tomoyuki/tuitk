"""IDLE(標準ライブラリ): IDLE自身のmain()でシェルを開き、式を一つ評価する。"""
import sys
import tkinter as tk

PIXELS = None
PACKAGES = []


class _Started(Exception):
    pass


def build():
    from idlelib import pyshell

    class IdleTk(tk.Tk):
        def mainloop(self, n=0):        # main()の準備が済んだところ。ここで止めて窓を受け取る
            raise _Started(self)

    pyshell.Tk = IdleTk
    sys.argv = ["idle"]
    try:
        pyshell.main()
    except _Started as started:
        root = started.args[0]
    else:
        raise AssertionError("IDLE ended without starting its main loop")
    tk._support_default_root = True     # IDLEは既定の窓を無くすが、tuitkinter.testingには要る
    tk._default_root = root
    root.shell = pyshell.flist.pyshell
    assert root.shell, "the shell did not open"
    return root


def check_evaluate(screen, root):
    screen.wait_for("for more information", timeout=10)     # プロンプトの">>>"は狭い横の欄にある
    screen.type("6 * 7\n")
    screen.wait_for("42", timeout=10)


if __name__ == "__main__":
    from idlelib import pyshell
    pyshell.main()
