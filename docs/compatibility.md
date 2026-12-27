# Libraries built on tkinter

English | [日本語](ja/compatibility.md)

Whether well-known libraries built on tkinter run on `python3 -m tuitkinter`. These results come from checks run by
hand in containers, not in CI, so they hold for the versions listed here.

## Results

Checked on 2026-12-27 with the development version of tuitkinter after 0.3.0 (to be released as the next version),
on Debian 12 (Python 3.11, Tcl/Tk 8.6) and on Fedora 45 (Python 3.15, Tcl/Tk 9.0), both x86_64. The results were the
same on both.

| Library | Version | Result | Notes |
|---|---|---|---|
| [CustomTkinter](https://github.com/TomSchimansky/CustomTkinter) | 6.0.0 | Works, with limits | Run with `--pixels 8x16 --opts x11`. Buttons, entries, check boxes, switches, option menus, sliders, tab views and scrollable frames work. `CTkScrollableFrame` binds only buttons 4 and 5 on Linux, so without `x11` (`wheel:buttons`) the mouse wheel does not scroll it. Rounded corners are drawn with a special font, whose glyphs appear as letters (`G`, `H`, `M`) at the corners |
| [tksheet](https://github.com/ragardner/tksheet) | 7.6.0 | Works | Selecting with the mouse and the keyboard, editing a cell and the mouse wheel work. Some rows have an empty line after them |
| [ttkbootstrap](https://github.com/israel-dryer/ttkbootstrap) | 2.2.12 | Works, with limits | The theme's colors and the widgets work. Parts that ttkbootstrap draws with images (the round toggle, the border of an entry, the color of a progress bar) are not drawn, because tuitk does not draw image-based ttk elements |
| [matplotlib](https://matplotlib.org/) (`TkAgg`) | 3.11.2 | Works, with limits | Run with `--pixels 8x16`; `plt.show()` opens the figure. Figures, clicks and the navigation toolbar work, but the toolbar's icons are only a few cells wide and hard to see: matplotlib's keys (`p`, `o`, `h`, `s`) are easier. See [Pillow and matplotlib](python.md#pillow-and-matplotlib) |
| [Pillow](https://python-pillow.org/) `ImageTk` | 13.0.0 | Works | `PhotoImage`, `BitmapImage` and `getimage()` |
| `turtle` | standard library | Works | Drawing, clicks and `turtle.mainloop()` |
| `messagebox`, `simpledialog`, `filedialog`, `colorchooser` | standard library | Works | |
| IDLE | standard library | Works, with limits | The shell opens and runs code (`python3 -m tuitkinter -m idlelib`), but the side bar is too narrow and shows the `>>>` prompt as `>` |

"Works" means that the program starts and every check in its case passed, and "works, with limits" that most did, or
that it does not look right. How a program looks was judged from screenshots of a real terminal.

## Known problems

These are problems of tuitk, not of the libraries:

- **Image-based ttk elements.** Themes made of images (ttkbootstrap, and `ttk::style element create ... image`) are
  not drawn; the widgets keep tuitk's own look
- **Small icons.** An icon of 16 to 24 pixels takes only a few cells, and is hard to make out. Programs can give text
  to show instead with `tuitk::imagetext` (see [Using tuitk](usage.md))
- **IDLE's side bar** is narrower than its contents

## Checking a library yourself

Each library has a small program in [tools/compat/cases](../tools/compat/cases), with checks that work it on an
in-memory screen through [`tuitkinter.testing`](python.md#testing-without-a-screen-experimental).
[tools/compat/run.py](../tools/compat/run.py) runs each in a process of its own and prints the table.
[tools/compat_docker.sh](../tools/compat_docker.sh) runs it all in a container, with the libraries installed from
PyPI there, so nothing is installed on your machine:

```sh
tools/compat_docker.sh                          # Debian 12; the screens and logs go to compat-out/
COMPAT_IMAGE=fedora:latest tools/compat_docker.sh
TUITK_OPTS=x11 tools/compat_docker.sh customtkinter_demo    # tuitk's options are passed to the container
make sdist && COMPAT_TUITKINTER=dist/tuitkinter-0.3.0.tar.gz tools/compat_docker.sh   # a local sdist instead of PyPI
DOCKER=podman tools/compat_docker.sh
python3 -m tuitkinter --pixels 8x16 tools/compat/cases/customtkinter_demo.py   # look at one yourself
```

To add a library, add a file to `tools/compat/cases` with `build()`, which makes the window and returns it, and
`check_...(screen, window)` functions, and add the package to `LIBRARIES` in `tools/compat_docker.sh`.
