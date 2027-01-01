# Performance

[日本語](ja/performance.md)

How much does a tkinter program use when it runs in the terminal with tuitk, compared with the same program in a desktop window? `tools/bench.py` runs the same small programs both ways and measures them. These are reference values from one machine, not a guarantee; run the tool on your own hardware for numbers that matter to you.

## Results

Debian 12 in a container (`tools/bench_docker.sh`), x86_64, Python 3.11, Tcl/Tk 8.6, tuitkinter 0.3.0. The desktop version draws to Xvfb; the terminal version draws to a pseudo-terminal of 120×40 (the window is the same size in pixels, 960×640). Each value is the median of three runs.

| Scenario | | Start (s) | Work (s) | CPU (s) | Memory (MiB) | Sent to the terminal (KiB) | X server CPU (s) |
|---|---|---|---|---|---|---|---|
| One label | desktop | 0.068 | 0.007 | 0.075 | 20.8 | | 0.02 |
| | terminal | 0.046 | 0.001 | 0.053 | 20.3 | 7 | |
| 600 ttk widgets | desktop | 0.068 | 0.193 | 0.177 | 23.8 | | 0.10 |
| | terminal | 0.057 | 0.022 | 0.091 | 22.3 | 10 | |
| Treeview, 100,000 rows | desktop | 0.076 | 0.857 | 0.966 | 103.4 | | 0.03 |
| | terminal | 0.053 | 0.793 | 0.915 | 139.5 | 13 | |
| Text, 20,000 lines | desktop | 0.078 | 0.025 | 0.099 | 28.4 | | 0.02 |
| | terminal | 0.052 | 0.024 | 0.086 | 26.3 | 14 | |
| Canvas, 10,000 items | desktop | 0.077 | 0.225 | 0.195 | 26.8 | | 0.10 |
| | terminal | 0.052 | 0.080 | 0.151 | 46.9 | 24 | |
| 1,000 label updates | desktop | 0.088 | 0.576 | 0.526 | 20.8 | | 0.12 |
| | terminal | 0.056 | 0.258 | 0.280 | 20.4 | 8 | |
| Scroll a Treeview 500 times | desktop | 0.078 | 4.221 | 2.222 | 27.0 | | 1.85 |
| | terminal | 0.062 | 0.244 | 0.365 | 30.0 | 26 | |

- **Start**: from starting the process to the first screen being drawn, including Python's own start.
- **Work**: the scenario itself, until its result is on the screen.
- **CPU**: user and system time of the program's process. **X server CPU** is what Xvfb spent in the same run.
- **Memory**: the program's peak resident memory. Xvfb itself used about 70 MiB more.

What the numbers say:

- **CPU**: the terminal version used less in every scenario, and much less where the screen is redrawn often (scrolling: 0.37 s against 2.2 s, plus 1.9 s in the X server). tuitk sends only the cells that changed, and limits how often it draws (`TUITK_MAX_FPS`), so 1,000 updates of a label send only 8 KiB.
- **Memory**: the program itself uses about the same. Both load Python, Tcl and the Tk library, which is most of the 20 MiB. tuitk's treeview and canvas items take more memory than Tk's (here, about 0.4 KiB more per treeview row and 2 KiB more per canvas item). Without a display server, the device saves the server's memory (about 70 MiB for Xvfb; a real X server or Wayland compositor with a GPU driver usually takes more).
- **Disk**: Xvfb and the libraries it needs added 229 MiB to the image (194 MiB on armv7l). A program that only runs in the terminal does not need them. Note that Python's `_tkinter` still links the Tk library, so libX11 and a few small X libraries stay installed.
- **The terminal's own cost** is not included: the benchmark reads the output instead of a terminal emulator. Over SSH or a serial line, the amount sent (the last column) is what matters.

The trends were the same in an armv7l container under qemu, but times and memory under qemu are those of the emulator. Numbers from a real device follow.

### Raspberry Pi 2

A Raspberry Pi 2 Model B (armv7l, four cores at 900 MHz, 1 GiB of memory) with Raspberry Pi OS 13, Python 3.13, Tcl/Tk 8.6.16 and tuitkinter 0.4.1 from PyPI, run over SSH. The desktop version draws to Xvfb from the distribution; the rest is as above. Each value is the median of three runs.

| Scenario | | Start (s) | Work (s) | CPU (s) | Memory (MiB) | Sent to the terminal (KiB) | X server CPU (s) |
|---|---|---|---|---|---|---|---|
| One label | desktop | 0.900 | 0.112 | 1.042 | 17.7 |  | 0.22 |
| | terminal | 0.740 | 0.003 | 0.872 | 17.6 | 7 |  |
| 600 ttk widgets | desktop | 0.854 | 0.820 | 1.615 | 19.3 |  | 0.48 |
| | terminal | 0.750 | 0.322 | 1.285 | 18.9 | 10 |  |
| Treeview, 100,000 rows | desktop | 0.854 | 17.091 | 18.563 | 65.3 |  | 0.31 |
| | terminal | 0.741 | 16.222 | 18.025 | 83.4 | 13 |  |
| Text, 20,000 lines | desktop | 0.863 | 0.338 | 1.239 | 23.4 |  | 0.26 |
| | terminal | 0.752 | 0.366 | 1.259 | 21.1 | 14 |  |
| Canvas, 10,000 items | desktop | 0.847 | 2.191 | 2.467 | 21.9 |  | 0.87 |
| | terminal | 0.742 | 1.593 | 2.653 | 36.5 | 24 |  |
| 1,000 label updates | desktop | 0.849 | 1.245 | 2.028 | 17.7 |  | 0.60 |
| | terminal | 0.742 | 1.264 | 2.144 | 17.7 | 10 |  |
| Scroll a Treeview 500 times | desktop | 0.850 | 31.725 | 14.949 | 21.6 |  | 20.70 |
| | terminal | 0.790 | 1.881 | 4.301 | 23.5 | 107 |  |

- **Scrolling** is where the difference shows: the desktop version took 31.7 s, with 15 s of CPU in the program and 21 s in the X server; the terminal version took 1.9 s and 4.3 s of CPU.
- In the other scenarios the CPU time is about the same. Most of it is Python and Tcl; the terminal version starts about 0.1 s sooner.
- **Memory** follows the same pattern as on x86_64: about the same for the program, more for tuitk's treeview rows and canvas items, and no display server (Xvfb used 47 MiB here).

## Running it

```sh
make python                               # tools/bench.py uses build/python, or an installed tuitkinter
python3 tools/bench.py                    # both; the desktop version needs a display
python3 tools/bench.py --only tui         # only the terminal version, for example on a device without a display
python3 tools/bench.py --scenario treeview --repeat 5 --json result.json
```

In a container, with Xvfb for the desktop version and tuitkinter from PyPI:

```sh
tools/bench_docker.sh                                 # this machine's architecture
tools/bench_docker.sh --platform linux/arm/v7         # armv7l (under qemu: compare only roughly)
DOCKER=podman tools/bench_docker.sh --repeat 5        # podman, for example on an Armadillo
```

The tool needs a POSIX system (it uses a pseudo-terminal). It answers the terminal queries tuitk sends at start (cursor position, cell size, device attributes) as a terminal would, so the start is not delayed by their time-outs.
