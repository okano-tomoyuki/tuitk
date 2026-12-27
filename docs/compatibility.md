# Libraries built on tkinter

English | [日本語](ja/compatibility.md)

Whether well-known libraries built on tkinter run on `python3 -m tuitkinter`. These results come from checks run by
hand in containers, not in CI, so they hold for the versions listed here.

## Results

Checked on 2026-12-27 with tuitkinter 0.3.0, on Debian 12 (Python 3.11, Tcl/Tk 8.6) and on Fedora 45 (Python 3.15,
Tcl/Tk 9.0), both x86_64. The results were the same on both, except where noted.

| Library | Version | Result | Notes |
|---|---|---|---|
| [CustomTkinter](https://github.com/TomSchimansky/CustomTkinter) | 6.0.0 | Works, with limits | Run with `--pixels 8x16`. Buttons, entries, check boxes, switches, option menus, sliders and tab views work. The mouse wheel does not scroll a `CTkScrollableFrame`, which on Linux binds only buttons 4 and 5 (see below). Rounded corners are drawn with a special font, whose glyphs appear as letters (`G`, `H`, `M`) at the corners |
| [tksheet](https://github.com/ragardner/tksheet) | 7.6.0 | Works | Selecting with the mouse and the keyboard, editing a cell and the mouse wheel work. Some rows have an empty line after them |
| [ttkbootstrap](https://github.com/israel-dryer/ttkbootstrap) | 2.2.12 | Does not start | Its themes are made of images created with Pillow's `ImageTk`, which tuitkinter does not support |
| [matplotlib](https://matplotlib.org/) (`TkAgg`) | 3.11.2 | Does not work | Drawing a figure crashes Python on Tcl 8.6, and fails with `TclError` on Tcl 9. The navigation toolbar uses `ImageTk` for its icons |
| [Pillow](https://python-pillow.org/) `ImageTk` | 13.0.0 | Not supported | Converting to PNG works: see [Pillow images](python.md#pillow-images) |
| `turtle` | standard library | Works, with limits | Drawing and clicks work. `turtle.mainloop()` and `turtle.done()` return at once, so the program ends as soon as it has drawn: call `turtle.getcanvas().mainloop()` instead |
| `messagebox`, `simpledialog`, `filedialog`, `colorchooser` | standard library | Works | |
| IDLE | standard library | Python 3.11: does not start<br>Python 3.15: works, with limits | Python 3.11's IDLE removes `tkinter.font` and other modules from `sys.modules` and imports them again, which fails on tuitkinter. On Python 3.15 the shell opens and runs code, but the side bar is too narrow and shows the `>>>` prompt as `>` |

"Works" means that the program starts and every check in its case passed, and "works, with limits" that most did, or
that it does not look right. How a program looks was judged from screenshots of a real terminal.

## Known problems

These are problems of tuitk, not of the libraries:

- **The mouse wheel on Linux.** Tk 8.6 on Linux reports the wheel as buttons 4 and 5, and many programs written for
  Linux bind `<Button-4>` and `<Button-5>`. tuitk always reports it as `<MouseWheel>`, as Tk 9 and Tk on Windows and
  macOS do. Programs that bind only `<Button-4>` and `<Button-5>` do not scroll. On Tcl 9 this is what the real Tk
  does too
- **`turtle.mainloop()`.** It calls the main loop of the Tcl interpreter directly (`tk.mainloop()`), which ends at
  once on tuitk, because it waits only while windows of the real Tk are open
- **Re-importing `tkinter` submodules.** After `del sys.modules["tkinter.font"]`, `import tkinter.font` fails
- **`tuitkinter.testing` and `NoDefaultRoot()`.** `Screen` finds the window through tkinter's default root, so it
  cannot test a program that calls `tkinter.NoDefaultRoot()`, as IDLE does
- **`PIL.ImageTk` and matplotlib's `TkAgg`** call functions of the real Tk written in C, which tuitk does not
  provide. `python3 -m tuitkinter` turns the `ImageTk` crash into an error with an explanation, but not yet the one in
  `TkAgg`

## Checking a library yourself

Each library has a small program in [tools/compat/cases](../tools/compat/cases), with checks that work it on an
in-memory screen through [`tuitkinter.testing`](python.md#testing-without-a-screen-experimental).
[tools/compat/run.py](../tools/compat/run.py) runs each in a process of its own and prints the table.
[tools/compat_docker.sh](../tools/compat_docker.sh) runs it all in a container, with the libraries installed from
PyPI there, so nothing is installed on your machine:

```sh
tools/compat_docker.sh                          # Debian 12; the screens and logs go to compat-out/
COMPAT_IMAGE=fedora:latest tools/compat_docker.sh
DOCKER=podman tools/compat_docker.sh
python3 -m tuitkinter --pixels 8x16 tools/compat/cases/customtkinter_demo.py   # look at one yourself
```

To add a library, add a file to `tools/compat/cases` with `build()`, which makes the window and returns it, and
`check_...(screen, window)` functions, and add the package to `PACKAGES` in `tools/compat_docker.sh`.
