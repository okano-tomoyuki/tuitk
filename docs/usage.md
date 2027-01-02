# Using tuitk

English | [日本語](ja/usage.md)

- [Running scripts](#running-scripts)
- [Terminals](#terminals)
- [Keyboard and mouse](#keyboard-and-mouse)
- [Windows and the taskbar](#windows-and-the-taskbar)
- [Showing in a browser (prototype)](#showing-in-a-browser-prototype)
- [Images](#images)
- [Scripts written in pixels](#scripts-written-in-pixels)
- [canvas](#canvas)
- [Using tuitk from C](#using-tuitk-from-c)
- [Options](#options)

For Python (tkinter), see [Using tuitk from Python](python.md).

## Running scripts

Run scripts with `tuish` instead of `wish`. Write them in UTF-8. `tuish` is built by `make` as `build/make/tuish`,
and `pip install tuitkinter` installs it as `tuish`, using the Tcl of Python's tkinter. Both work the same way.

```sh
build/make/tuish example/tcl/widgets.tcl     # widget tour
build/make/tuish example/tcl/explorer.tcl .  # file browser (tabs and a tree)
build/make/tuish example/tcl/image.tcl a.png # image viewer
build/make/tuish example/tcl/canvas.tcl      # a clock and shapes you can drag
build/make/tuish example/tcl/windows.tcl     # moving, maximizing and minimizing windows, and the taskbar
build/make/tuish example/tcl/style.tcl       # a dark color scheme made with ttk::style
```

Anything written to standard output or standard error while the screen is in use (`puts`, `printf`, output of child
processes and so on) is shown after the screen closes. To see output while debugging, `TUITK_OPTS=output:pass` writes it
directly (the screen gets garbled).

## Console

Started without a script, `tuish` opens an empty window and a console, like `wish`. Type Tcl commands and see the
window change as you go. Up and Down recall earlier commands, and closing the console (or `exit`) ends `tuish`.

```sh
build/make/tuish                          # an empty window and a console
build/make/tuish --console app.tcl        # F12 opens and closes a console in the running script
```

With `--console`, F12 opens a console in a running script, to inspect and change it while it runs: commands are run
in the global namespace, between the script's own events. Output of `puts` to standard output and standard error
appears in the console. Reading standard input (`gets stdin`) is an error there, because the terminal is used by the
screen. Scripts can also use Tk's `console` command (`console show`, `console hide`, `console title`,
`console eval`).

![F12 opens a console in a running script](images/console.gif)

## Attaching from another terminal

A script started with `--allow-attach` lets you attach to it from another terminal on the same machine and run
commands in it, as in its console. This is off unless you turn it on.

```sh
TUITK_ATTACH_PASSWORD=secret build/make/tuish --allow-attach=demo app.tcl   # in one terminal
build/make/tuish --attach demo                                              # in another: asks for the password
echo 'set count' | TUITK_ATTACH_PASSWORD=secret build/make/tuish --attach demo
```

![Attaching to a running program from another terminal](images/attach.gif)

In a terminal, `--attach` opens a console that runs each command in the attached program. With standard input from
a pipe or a file, it runs each line (or each complete command) in order, writes the results, and exits with status 1
if any command failed. Without a name, `--attach` picks the only program you can attach to, or lists them. Without a
name, `--allow-attach` uses the application name and the process id (`app.tcl-12345`). `TUITK_OPTS=attach` or
`TUITK_OPTS=attach:name` does the same as `--allow-attach`.

While a client is attached, `attached` is shown at the bottom right of the screen. One client can attach at a time
(besides a viewer, see below).
Commands run between the program's own events, like the console's. In the client, `exit`, `quit` and `detach`
detach and leave the program running, even when called from inside a procedure or a `catch`; `exit 3` makes the
client exit with status 3. Closing the console also detaches. To end the program itself, use `destroy .`.

Only the same user on the same machine can connect. On Linux, the program listens on an abstract Unix socket, with
no file. On macOS, it listens on a Unix socket in a directory only you can read. On Windows, it listens on a named
pipe that only you can open and that refuses connections from other machines. Both sides check that the other
belongs to the same user. The password is also needed, and is never given on the command line. Choose it with
`attach-auth` in `TUITK_OPTS`:

| `attach-auth` | Password |
|---|---|
| (not set) | `TUITK_ATTACH_PASSWORD`, or the first line of the file `TUITK_ATTACH_PASSWORD_FILE` |
| `generate` | A new password, shown at the bottom right of the program's screen until a client attaches (at most 2 minutes) |
| `none` | No password: any of your own processes can attach |

The client reads the password from `TUITK_ATTACH_PASSWORD` or `TUITK_ATTACH_PASSWORD_FILE`, or asks for it in the
terminal. After a wrong password the program waits a second before answering. After five wrong passwords in a row,
it refuses every client for a minute.

## Showing the screen in another terminal

A program started with `TUITK_OPTS=display:name` does not use the terminal it was started from, and needs none: it
can run as a service. Its screen is shown in a terminal that connects with `--view name`. You can close that
terminal or lose the connection, and connect again later; the program keeps running meanwhile.

```sh
TUITK_OPTS=display:panel,attach-auth:none build/make/tuish app.tcl &   # the program, with no terminal
build/make/tuish --view panel                                          # in a terminal: shows its screen
python3 -m tuitkinter --view panel                                     # the same, with Python
```

Ctrl-] detaches the viewer and leaves the program running. Choose another key with `detach-key` in `TUITK_OPTS`
(`detach-key:ctrl-g`), or `detach-key:off` to detach only by closing the terminal. Other keys, the mouse and
pasting go to the program. Closing the window or `destroy .` ends the program, as usual, and the viewer with it.

While no viewer is connected, the program keeps running and laying out its windows, but does not draw its screen,
so that it uses less CPU when nobody is looking (`tuitk::screen` shows what was drawn last). When a viewer
connects, the whole screen is drawn. The program is laid out at the size of the viewer's terminal, and follows it
when it is resized. Before the first
viewer, it uses `size` in `TUITK_OPTS` (default 80x24); after a viewer detaches, it keeps the last size. One viewer
can connect at a time. When another terminal is already viewing the program, `--view` says when its last input
was and asks whether to take over: Enter takes over (the previous viewer exits), and `n` leaves it as it is. A
viewer left over from a lost SSH connection is taken over with a single Enter. Without a name, `--view` picks the only
program you can attach to, or lists them. Without a name (`display` or `display:on`), the program uses the
application name and the process id, as `--allow-attach` does.

The program listens as for [attaching](#attaching-from-another-terminal), with the same rules: only the same user
on the same machine can connect, with the password chosen by `attach-auth`. With `attach-auth:generate`, the
password is written to standard error instead, since nobody sees the screen before a viewer connects. With
`TUITK_OPTS=display:name,attach`, the program also accepts `--attach name` under the same name, while a viewer is
connected. In a script, `-display name` among its arguments does the same as `display:name` (X11 values such as
`:0` are ignored), and so does `tkinter.Tk(screenName="name")` in Python.

**Over SSH and in containers.** Log in with SSH and run the viewer there: SSH passes on the size of your terminal,
and its changes. For a program in a container (podman, docker), run the viewer inside the container:
`podman exec -it app tuish --view panel`. The viewer ignores the `display` and `attach` options it inherits from
the container. On Linux, the program listens on an abstract Unix socket, which is reachable only in the network
namespace of the container: viewers on the host or in other containers cannot connect.

**When the program or the machine stops.** The viewer changes modes of your terminal (the alternate screen, mouse
reports, the cursor) and sets them back when it ends. When the program exits, or gets `SIGTERM`, `SIGHUP` or
`SIGINT` that it does not handle itself, it waits up to one second for the viewer to do so. Before the program
restarts the machine, or stops its own container, close the viewer with `tuitk::attach detach`
(`root.tk.call("tuitk::attach", "detach")` in Python): it returns when the terminal is set back, 1 if there was a
viewer and 0 if not, and the program keeps running and accepts viewers.

Limitations:

- **Lost connections and forced stops.** When the power is cut, the SSH connection is lost, or the viewer is killed
  with `SIGKILL`, nothing can reach your terminal to set it back, and moving the mouse may type odd characters.
  This is the same for any full-screen program over SSH. Set it back with this command (or open a new terminal):

  ```sh
  printf '\033[>4m\033[<u\033[?1004l\033[?2004l\033[?1006l\033[?1003l\033[?1002l\033[0m\033[?7h\033[?25h\033[?1049l'
  ```

- **Windows.** `--view` is not available yet.
- **Serial consoles.** A serial line does not tell the size of the terminal at the other end. Set it with
  `stty rows 40 cols 120` before running the viewer, or with `TUITK_OPTS=size:120x40` for the viewer (used when the
  terminal reports no size). Changes of size are not followed.
- **The viewer's terminal.** Photo images are drawn with characters, not with sixel, and ambiguous-width characters
  are taken as one column unless `ambiguous` is set for the program.

## Terminals

**Linux.** tuitk works in xterm-compatible terminals (most terminals, tmux, Windows Terminal and so on). The number of
colors is detected automatically; if it is wrong, set `colors` in `TUITK_OPTS`. When the screen opens, tuitk also
asks the terminal whether it shows characters of ambiguous width (box-drawing characters, "○" and so on) as two
columns, and adapts to it (frames are then drawn with ASCII characters). If that does not work, set
`TUITK_OPTS=ambiguous:1` or `ambiguous:2`.

**Windows.** Scripts run from Command Prompt, Windows Terminal or the MSYS2 terminal (mintty). Git Bash runs programs
without a console by default, so go through winpty, as in `winpty build/make/tuish.exe app.tcl`, or set
`MSYS=enable_pcon`. With `TUITK_OPTS=console:new`, a program started from a terminal that is not a console opens a
separate console window and draws there. If `tcl86.dll` is not found, add MSYS2's `mingw64/bin` to PATH.

**macOS.** Terminal.app, iTerm2 and other xterm-compatible terminals work as on Linux. For shortcuts with Alt (such as
Alt+F for the menu bar), let the Option key act as Meta: "Use Option as Meta key" in Terminal.app, or "Esc+" for the
Option key in iTerm2.

**Clipboard.** Copied text (`clipboard`) also goes to the OS clipboard. On Linux and similar systems it is written
through the terminal (OSC 52), so it works only in terminals that support it. Inside tmux, `set -g set-clipboard on`
is required. Pasting from the terminal (Ctrl+Shift+V and so on) arrives as a single paste, newlines included.

**Title and focus.** The title of the front window (`wm title`) becomes the title of the terminal tab, the console
window or the browser tab, and the original title is restored on exit where the terminal supports it (xterm, tmux and
others). `TUITK_OPTS=title:off` leaves the title alone. In terminals that report focus (most modern terminals; tmux
needs `set -g focus-events on`), and in the browser, switching to another window sends `<FocusOut>` to the focused
widget and `focus` returns an empty string, as in Tk. Coming back sends `<FocusIn>` to the same widget.

The screen is sent to the terminal at most 60 times per second (`max-fps` in `TUITK_OPTS`).

## Keyboard and mouse

| Key | Action |
|---|---|
| Tab, Shift+Tab | Move the focus. Inside a `text` widget Tab inserts a character, so use Ctrl+Tab |
| Space, Enter | Activate buttons and other widgets |
| F10 | Open the menu |
| Ctrl+C, Alt+F4 | Close the front window. Ctrl+C copies while text is selected, and does not close the window when the application binds it |
| Ctrl+Insert, Shift+Delete, Shift+Insert | Copy, cut, paste |
| Ctrl+Y | Redo (`<<Redo>>`). In terminals that can tell the keys apart, Ctrl+Shift+Z works too, as in Tk |
| Ctrl+PageUp, Ctrl+PageDown | Switch tabs, after `ttk::notebook::enableTraversal` |
| F6, Shift+F6 | Move between windows |
| Arrow keys, Home, End | Change the value of a `scale`. Up and down change a `spinbox` |

Standard virtual events such as `<<Copy>>` `<<Paste>>` `<<SelectAll>>` `<<Undo>>` are supported, and `event add`
changes their keys. The mouse works too. The sash of a `panedwindow` can only be moved with the mouse.

`<KeyRelease>` fires in the Windows console, in the browser, and in terminals that support the kitty keyboard
protocol (kitty, WezTerm, foot, Ghostty and others). Other terminals only report key presses, so bindings on
`<KeyRelease>` never fire there.

## Windows and the taskbar

![Windows and the taskbar](images/windows.gif)

Windows (the first window `.` and each `toplevel`) move by dragging the title bar and are resized by dragging the right
edge, the bottom edge or the bottom-right corner (`wm resizable` can forbid this). In the title bar, `[_]` minimizes,
`[^]` maximizes (`[v]` restores) and `[x]` closes. Double-clicking the title bar also maximizes.

When a window is minimized or two or more windows are open, a taskbar appears on the bottom line of the terminal.
Click it to switch windows, or use F6 and Shift+F6. `tuitk::taskbar on|off|auto` and `TUITK_OPTS=taskbar:on|off|auto`
control when it appears.

To make the first window fill the terminal, set `TUITK_OPTS=root:zoomed` (with a frame) or `root:fullscreen` (without
one).

## Showing in a browser (prototype)

With `TUITK_OPTS=backend:web`, the screen is shown in a browser instead of the terminal. On startup, the URL to open is
written to standard error.

```sh
TUITK_OPTS=backend:web build/make/tuish example/tcl/widgets.tcl
# tuitk: open http://127.0.0.1:8080/?t=... in a browser
```

- The URL carries a token created at each startup. Connections without it are refused.
- By default it listens only on your own machine (`127.0.0.1:8080`). `TUITK_OPTS=backend:web,web:host:port` changes this
  (`0.0.0.0:8080` for other machines, port `0` for any free port). Nothing is encrypted, so use an SSH tunnel or
  similar when connecting from another machine.
- Only one connection at a time. Connecting from another browser drops the previous one. The application keeps
  running when the connection drops.
- The screen size follows the browser window. Input methods (such as Japanese input) work.
- Output of `puts` and `print` goes to the terminal that started the program, not to the browser.
- Keys the browser uses first (Ctrl+W, Ctrl+T and so on) do not arrive. Copying to the clipboard works only where the
  browser allows it (`localhost` or `https`).

The same environment variables work from Python.

## Images

An 8x16-pixel area becomes one character cell, shown with two colors (top and bottom) per cell. Values such as
`image width` and `get` stay in pixels. The ratio can be changed. Small icons look like mere spots of color, so you
can give text to show in their place.

```tcl
tuitk::imagecell 1 2              ;# one pixel becomes half a cell (default 8 16)
image create photo save -file save.png
tuitk::imagetext save "Save"      ;# show this text instead of the image
button .b -image save
```

Supported formats: PNG, GIF and PPM/PGM for `image create photo`, XBM for `image create bitmap`.

`put` and `data` also take tuitk's own `rgba` format: raw pixels of four bytes (red, green, blue and opacity), row
after row, with the width given in the format. It is faster than PNG, and is how tuitkinter passes Pillow and
matplotlib images.

```tcl
image create photo dot
dot put [binary format c* {-1 0 0 -1  0 0 -1 -1}] -format {rgba -width 2}   ;# a red and a blue pixel
dot data -format rgba                                                        ;# the same 8 bytes
```

### Sharper images in terminals with sixel

In terminals that can draw pixels with sixel (Windows Terminal 1.22 or later, the VS Code terminal with
`terminal.integrated.enableImages`, xterm, foot, WezTerm, mlterm, Konsole and others), photo images are drawn with
their own pixels instead of two colors per cell. They take the same cells as before, so the layout does not change;
the image is scaled to the size of a cell in pixels, which tuitk asks the terminal for when the screen opens.

Where a window or a menu covers part of an image, only the rectangle left visible is drawn with pixels; if what is left
is not a rectangle, that image is drawn with cells. Bitmap images, images with `tuitk::imagetext`, and images on the
last line of the screen are drawn with cells too.

`tuitk::graphics` tells whether pixels are used, and why not if they are not:

```tcl
tuitk::graphics    ;# protocol sixel cell {10 20} reason {}
```

Set `TUITK_OPTS=graphics:off` to always draw with cells, or `graphics:sixel` to use sixel in a terminal that
does not report it. If the terminal does not tell the size of a cell in pixels, give it with
`cell-pixels` (for example `TUITK_OPTS=cell-pixels:10x20`).

On Windows, a program in mintty (the MSYS2 and Git Bash terminals) reaches it through ConPTY or winpty, which do not
pass sixel on, so images are drawn with cells there. Windows Terminal and the Command Prompt show the pixels.

## Scripts written in pixels

Sizes and positions are in characters by default (a `frame` with `-width 30` is 30 columns wide). To run a script
written in pixels for a windowing system, set the conversion ratio before creating widgets.

```tcl
tuitk::pixelcell 8 16                          ;# 8x16 pixels become one cell (default 1 1)
frame .f -width 200 -height 100                ;# becomes 25 columns x 6 rows
```

`winfo width`, `%x` in events and so on are then in pixels as well. The scale of `canvas` and images changes to the
same value. Where you want characters, add `u`, as in `-padx 1u`.

## canvas

![canvas](images/canvas.gif)

Inside a `canvas`, pixel coordinates can be used as is. Taking 8x16 pixels as one cell, diagonal lines and circles are
drawn with Braille characters, and horizontal and vertical lines with box-drawing characters. Rectangles are filled
with colors in half-cell units; ovals, polygons and arcs are filled with Braille dots. The dots of one character have
one color, so where an outline of another color passes, only the outline is drawn. Text on such a shape has the fill
color as its background. Shapes up to 3 cells wide or 2 cells high are drawn in Braille dots of the fill color,
without a separate outline. A font that can show Braille is required.

```tcl
canvas .c -width 200 -height 200               ;# becomes 25 columns x 13 rows
.c create oval 10 10 190 190
.c bind all <Button-1> {puts "%x %y"}          ;# coordinates in canvas units (centers of cells)
tuitk::canvascell 4 8                          ;# 4x8 pixels become one cell (default 8 16)
```

A canvas's `winfo width` and `winfo height` are in pixels too. `winfo reqwidth`, `winfo x` and the sizes of other
widgets stay in characters. `postscript` and `-stipple` are not supported.

## Using tuitk from C

Call `Tuitk_Init` instead of `Tk_Init` ([example/c/hello.c](../example/c/hello.c)).
Existing code builds without source changes if you put `include/tuitk_compat` first on the include path and link
tuitk (plus libm on Linux) instead of libtk.

## Options

tuitk's own settings are given in the environment variable `TUITK_OPTS`, as a list separated by commas. A name and
its value are separated by the first `:`, and a name without a value means `on`. When a name appears twice, the
later one wins.

```sh
TUITK_OPTS=root:zoomed,taskbar:off build/make/tuish app.tcl
TUITK_OPTS=x11,max-fps:30 python3 -m tuitkinter app.py
TUITK_OPTS=backend:web,web:0.0.0.0:8080 build/make/tuish app.tcl   # the value may contain ":"
```

`tuish --opts list` and `python3 -m tuitkinter --opts list` add options after those in `TUITK_OPTS`. An unknown name
or a bad value is an error in `--opts`, and a warning in `TUITK_OPTS`. In a program, `tuitk::option` returns all the
options as a dictionary, and `tuitk::option name` returns one (empty when not set). `tuitk::option name value`
changes those that take effect while the program runs (`wheel` and `title`); the others are read only at startup.

| Option | Values | Meaning |
|---|---|---|
| `x11` | `on` `off` | Behave like Tk 8.6 on X11 (Linux): for now the same as `wheel:buttons` |
| `wheel` | `mousewheel` `buttons` | How the mouse wheel is reported: as `<MouseWheel>` (default, as Tk 9, Windows and macOS do), or as buttons 4 and 5 (`<Button-4>` up, `<Button-5>` down), as Tk 8.6 on X11 does. Programs written for Linux often bind only buttons 4 and 5 |
| `colors` | `truecolor` `256` `16` `8` `0` | Number of colors the terminal shows (detected automatically) |
| `ambiguous` | `1` `2` | Width of ambiguous-width characters in the terminal (asked automatically) |
| `root` | `normal` `zoomed` `fullscreen` | How to show the first window: `zoomed` and `fullscreen` fill the terminal |
| `taskbar` | `on` `off` `auto` | When to show the taskbar |
| `title` | `on` `off` | `off`: do not change the title of the terminal or the console window |
| `max-fps` | number | Maximum screen updates per second (default 60, `0` for no limit) |
| `output` | `pass` | Write standard output and standard error directly while the screen is in use |
| `graphics` | `auto` `sixel` `off` | Draw photo images with pixels in terminals that support sixel (default `auto`) |
| `cell-pixels` | `WxH` | Size of a cell in pixels, when the terminal does not tell it |
| `attach` | `on`, a name | Let you attach from another terminal, like `--allow-attach` |
| `attach-auth` | `generate` `none` | How to choose the attach password (see [Attaching](#attaching-from-another-terminal)) |
| `display` | `on`, a name | Show the screen in another terminal, connected with `--view` (see [Showing the screen](#showing-the-screen-in-another-terminal)) |
| `detach-key` | `ctrl-` and a key, `off` | The viewer's key to detach (default `ctrl-]`) |
| `console` | `new` | Windows: open a separate console window when not started from a console |
| `backend` | `web` | Show the screen in a browser (prototype) |
| `web` | `host:port` | Address the browser backend listens on (default `127.0.0.1:8080`) |

The attach password is kept out of `TUITK_OPTS`, in its own environment variables, so that showing your options does
not show it:

| Variable | Values | Meaning |
|---|---|---|
| `TUITK_ATTACH_PASSWORD` | text | The attach password, for the program and the client |
| `TUITK_ATTACH_PASSWORD_FILE` | path | A file whose first line is the attach password |

Up to tuitk 0.3, each option was an environment variable of its own (`TUITK_ROOT=zoomed` and so on). These are no
longer read: when one is set, tuitk shows a warning with the option to use instead.

As in Tk, the arguments of a script are also searched for Tk's own options, which are removed from `argv`: `-name`
sets the application name, `-geometry` the size of the main window (and the variable `geometry`), and `-display name`
shows the screen in another terminal, as `display:name` does (X11 values such as `:0` are ignored). `-sync`, `-use`,
`-visual` and `-colormap` are accepted and ignored. Arguments after `--` are left alone.
