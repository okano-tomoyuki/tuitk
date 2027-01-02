# Changelog

All notable changes to this project are recorded here. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and versions follow
[Semantic Versioning](https://semver.org/spec/v2.0.0.html).
The library (`TUITK_VERSION` in `include/tuitk.h`) and the Python package `tuitkinter` share the same version number.

## [Unreleased]

### Added

- `tools/bench.py`, which runs the same tkinter programs in a desktop window and in the terminal and compares
  their CPU time, memory and output, and `tools/bench_docker.sh` to run it in a container with Xvfb.
  Results, from a container and from a Raspberry Pi 2, are in [docs/performance.md](docs/performance.md)
- `tuitk::attach detach` closes the viewer (`--view`) from the program, for example before it restarts the machine.
  The program keeps running and accepts viewers

### Changed

- In a `canvas`, filled ovals, polygons and arcs no longer spill out of their outlines: the cells on the edge are
  filled with Braille dots, or show only the outline if it has another color. Small shapes, and rectangles thinner
  than half a cell, are drawn in Braille dots of the fill color, so that they keep their shape as they move

### Fixed

- A program shown with `--view` waits up to one second, when it exits or is stopped with `SIGTERM`, for the viewer to
  set the terminal back. Stopping a container could kill the viewer first and leave the terminal unusable

## [0.4.1] - 2026-12-27

### Added

- `pip install tuitkinter` installs the `tuish` command, which runs Tcl/Tk scripts with the Tcl of Python's tkinter.
  It takes the same options as the `tuish` built from source
- `python3 -m tuitkinter --demo`, a tour of the widgets
- Python versions of the widget tour, the window and taskbar example and the canvas example, in `example/py`

### Changed

- The examples are in `example/tcl` (Tcl/Tk), `example/py` (Python), `example/c` (C) and `example/designer`

## [0.4.0] - 2026-12-27

### Added

- Pillow's `ImageTk` and matplotlib's `TkAgg` backend work with tuitkinter. tuitkinter replaces the
  functions that pass pixels to Tk when these modules are imported, for terminal windows only. Under
  `python3 -m tuitkinter`, matplotlib uses `TkAgg` unless a backend is set, and tuitkinter warns when a figure is
  shown without `--pixels`
- An `rgba` format for photo images: `put` takes raw pixels with `-format {rgba -width N}`, and `data -format rgba`
  returns them
- `tuish --opts` and `python3 -m tuitkinter --opts`, which add options after those in `TUITK_OPTS`, and
  `tuitk::option`, which reads them and changes those that take effect while the program runs
- The `wheel:buttons` option (or `x11`), which reports the mouse wheel as buttons 4 and 5, as Tk 8.6 on X11 does,
  for programs that bind only `<Button-4>` and `<Button-5>` (CustomTkinter's scrollable frame and others)
- Showing the screen in another terminal: a program started with `TUITK_OPTS=display:name` needs no terminal
  (it can run as a service), and shows its screen in a terminal that connects with `tuish --view name` or
  `python3 -m tuitkinter --view name`, for example over SSH or with `podman exec`. Ctrl-] (the `detach-key` option)
  detaches and leaves the program running. When another terminal is viewing, `--view` asks before taking over.
  While no viewer is connected, the program does not draw its screen. Not available on Windows yet
- Tk's own options in a script's arguments: `-name`, `-geometry` and `-display` (the same as `display:name`;
  X11 values such as `:0` are ignored) take effect, and `-sync`, `-use`, `-visual` and `-colormap` are accepted and
  ignored. As in Tk, they are removed from `argv`. `tkinter.Tk(screenName="name")` is the same as `-display`
- `Tuitk_SetOptions()` and `Tuitk_GetOption()` in the C API
- `tools/compat`, which checks whether libraries built on tkinter (CustomTkinter, tksheet, ttkbootstrap, matplotlib,
  turtle, IDLE and others) run on tuitkinter, and `tools/compat_docker.sh`, which runs it in a container. The
  results are in [docs/compatibility.md](docs/compatibility.md)

### Changed

- **Breaking:** tuitk's settings are now given in one environment variable, `TUITK_OPTS`, as a list such as
  `TUITK_OPTS=root:zoomed,taskbar:off`, instead of a variable each. `TUITK_ROOT`, `TUITK_TASKBAR`, `TUITK_COLORS`,
  `TUITK_AMBIGUOUS`, `TUITK_TITLE`, `TUITK_MAX_FPS`, `TUITK_OUTPUT`, `TUITK_GRAPHICS`, `TUITK_CELL_PIXELS`,
  `TUITK_ATTACH`, `TUITK_ATTACH_AUTH`, `TUITK_CONSOLE`, `TUITK_BACKEND`, `TUITK_WEB` and `TUITK_SIZE` are no longer
  read, and a warning names the option to use instead. `TUITK_ATTACH_PASSWORD` and `TUITK_ATTACH_PASSWORD_FILE`
  stay as they are. See [Options](docs/usage.md#options)

### Fixed

- A program stops accepting attach when its main window is destroyed. Before, a Python program that went on after
  `root.destroy()` still accepted clients
- A classic `button`, `label` and the like with an image accept `-width` and `-height` with units (`18p`), as in Tk.
  Without an image they stay whole numbers of characters
- `wm frame` returns the window's id, as Tk does for a window without a frame, instead of an empty string
- The `msgcat` package is loaded at startup, as Tk does, so ttkbootstrap and other libraries that call
  `::msgcat::mcmset` start
- `turtle.mainloop()` and `turtle.done()`, and other calls of the interpreter's own `mainloop()` (`root.tk.mainloop()`),
  returned at once, so turtle programs ended as soon as they had drawn
- IDLE did not start on `python3 -m tuitkinter`: importing a `tkinter` submodule again after removing it from
  `sys.modules`, as IDLE does, failed
- `tuitkinter.testing.Screen` now works with programs that call `tkinter.NoDefaultRoot()`

## [0.3.0] - 2026-12-26

### Added

- Wheels for musl-based Linux (Alpine Linux and others) on x86_64, ARM64 and armv7l, and for 32-bit ARM (armv7l)
  with glibc (Raspberry Pi OS and others). These no longer need a C compiler to install
- Tcl 9 as well as Tcl 8.6. tuitkinter works with Pythons whose `tkinter` uses Tcl/Tk 9 (Homebrew, Fedora): each
  wheel holds an extension for Tcl 8.6 and one for Tcl 9, and loads the one that matches. On Tcl 9, tuitk reports
  the same Tk version as the Tcl it runs in. Building from source works with either (`make TCL_PC=tcl9.0` on Debian)

### Fixed

- Building with CMake no longer needs the Tk headers (`tk.h`), which tuitk does not use

## [0.2.0] - 2026-12-26

### Added

- A console in the screen, like `wish`: `tuish` and `python3 -m tuitkinter` without a script open an empty window and a
  Tcl or Python console, and `--console` makes F12 open a console in a running program. Tk's `console` command is
  supported
- Attach to a running program from another terminal on the same machine and run Tcl or Python in it:
  `--allow-attach` in the program, `--attach` in the other terminal. Protected by the operating system's user
  accounts and a password (`TUITK_ATTACH_PASSWORD`), or a generated one shown on the screen. `exit`, `quit` and
  `detach` in the client detach and leave the program running
- Photo images are drawn with their own pixels in terminals that support sixel (Windows Terminal, the VS Code
  terminal and others), taking the same cells as before. `tuitk::graphics` tells whether pixels are used;
  `TUITK_GRAPHICS=off` turns this off
- The title of the front window (`wm title`) is shown as the title of the terminal, the console window or the browser
  tab (`TUITK_TITLE=off` to disable)
- `<FocusIn>` and `<FocusOut>` when the terminal, the console window or the browser tab gains or loses focus
- `tuitkinter.testing` (experimental): run tkinter programs on an in-memory screen to test them without a display,
  with `text()`, `find()`, `type()`, `press()`, `click()`, `wait_for()` and more
- `tuitk::inject resize width height` sets the screen size with the headless backend
- `<KeyRelease>` events in the Windows console, in the browser (`TUITK_BACKEND=web`), and in terminals that support the
  kitty keyboard protocol
- macOS (Apple Silicon) support, and a `macosx_11_0_arm64` wheel

## [0.1.0] - 2026-12-24

First release.

### Added

- tuitk, a library that runs Tcl/Tk scripts in the terminal, and `tuish`, a replacement for `wish`. Works in Linux
  terminals and in Command Prompt and Windows Terminal on Windows
- Tk widgets (`frame`, `button`, `entry`, `listbox`, `text`, `canvas`, `menu` and more) and ttk widgets
  (`combobox`, `notebook`, `treeview`, `progressbar` and more), with colors, text attributes and padding from `ttk::style`
- `image create photo` (PNG, GIF, PPM/PGM), `image create bitmap` (XBM) and the `font` command
- Standard dialogs such as `tk_messageBox` and `tk_getOpenFile`
- `Tuitk_Init` for use from C, and `include/tuitk_compat` for building existing Tk code without source changes
- `tuitkinter`, a Python package that runs tkinter programs in the terminal (`python -m tuitkinter app.py`).
  Distributed on PyPI as wheels for Linux (x86_64, ARM64) and Windows (x64), and as an sdist for other environments
- A backend that shows the screen in a browser (`TUITK_BACKEND=web`, prototype)

[Unreleased]: https://github.com/okano-tomoyuki/tuitk/compare/v0.4.1...HEAD
[0.4.1]: https://github.com/okano-tomoyuki/tuitk/compare/v0.4.0...v0.4.1
[0.4.0]: https://github.com/okano-tomoyuki/tuitk/compare/v0.3.0...v0.4.0
[0.3.0]: https://github.com/okano-tomoyuki/tuitk/compare/v0.2.0...v0.3.0
[0.2.0]: https://github.com/okano-tomoyuki/tuitk/compare/v0.1.0...v0.2.0
[0.1.0]: https://github.com/okano-tomoyuki/tuitk/releases/tag/v0.1.0
