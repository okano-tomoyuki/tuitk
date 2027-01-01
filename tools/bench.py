#!/usr/bin/env python3
"""同じtkinterのプログラムを、デスクトップ(標準のtkinter)と端末(tuitkinter)で動かし、使う資源を比べる。

    python3 tools/bench.py                    # 両方。GUIはDISPLAY(かWAYLAND_DISPLAY)が要る
    python3 tools/bench.py --only tui         # 端末だけ
    python3 tools/bench.py --repeat 5 --json result.json

場面ごとに新しいプロセスを起こし、次を測る(同じ回数動かして、真ん中の値):

    start   プロセスを起こしてから、Tk()を作って最初の画面を出し終えるまでの時間
    work    場面の仕事(ウィジェットを作る、行を入れるなど)を、画面に出し終えるまでの時間
    cpu     プロセス全体のCPU時間(user + sys)
    rss     プロセスの最大メモリ(ru_maxrss)
    out     端末に送ったバイト数(TUIだけ。ptyで受けて数える)
    server  表示サーバーのCPU時間とメモリの増え(GUIだけ。BENCH_XSERVER_PIDで、そのpidを渡したとき)

GUIの描画の大部分は表示サーバー(XやWayland)が行う。TUIの描画は端末が行うが、ここでは端末の代わりにptyで
受けるだけなので、端末(エミュレーター)の費用は入らない。POSIXだけ(ptyとwait4を使う)。
"""

import argparse
import fcntl
import json
import os
import platform
import pty
import select
import statistics
import struct
import subprocess
import sys
import tempfile
import termios
import textwrap
import time

HERE = os.path.dirname(os.path.abspath(__file__))
PACKAGE = os.environ.get("TUITKINTER_PATH", os.path.join(os.path.dirname(HERE), "build", "python"))
COLS, ROWS = 120, 40                 # 端末の大きさ。GUIの窓は、8x16の文字でこれと同じくらい(960x640)
CELL = (8, 16)

# 端末への問い合わせと、ふつうの端末の返事(返さないと、tuitkは返事を待ってから既定の値を使うので、起動が遅く見える)
ANSWERS = [
    (b"\033[6n", b"\033[1;2R"),                                   # カーソル位置(罫線の幅は1)
    (b"\033[16t", b"\033[6;%d;%dt" % (CELL[1], CELL[0])),         # 文字の画素数
    (b"\033[14t", b"\033[4;%d;%dt" % (ROWS * CELL[1], COLS * CELL[0])),
    (b"\033[c", b"\033[?62;22c"),                                 # VT220、色(sixelは無し)
]

# 子のプロセスの頭と尻。場面のコードは、rootとtkとttkを使い、仕事をsetup()とwork()に書く
HEAD = """
import json, os, sys, time
import tkinter as tk
from tkinter import ttk
root = tk.Tk()
root.geometry("%dx%d")
root.update()
ready = time.time()           # 起こした側の時計と比べる(Pythonとtuitkの起動も入れるため)
"""
TAIL = """
def done():
    root.update()
    elapsed = time.perf_counter() - t1
    with open(os.environ["BENCH_OUT"], "w") as f:
        json.dump({"ready": ready, "work": elapsed}, f)
    root.destroy()
t1 = time.perf_counter()
work()
root.update_idletasks()
root.after(0, done)
root.mainloop()
"""

SCENARIOS = {
    "empty": ("A window with one label", """
        def work():
            tk.Label(root, text="hello").pack()
        """),
    "widgets": ("Create 600 ttk widgets (labels, entries, buttons in a grid)", """
        def work():
            f = ttk.Frame(root); f.pack(fill="both", expand=True)
            for i in range(200):
                ttk.Label(f, text="item %d" % i).grid(row=i, column=0)
                e = ttk.Entry(f); e.insert(0, "value %d" % i); e.grid(row=i, column=1)
                ttk.Button(f, text="OK").grid(row=i, column=2)
        """),
    "treeview": ("Insert 100,000 rows into a ttk.Treeview with 5 columns", """
        def work():
            t = ttk.Treeview(root, columns=("a", "b", "c", "d", "e"), show="headings")
            for c in ("a", "b", "c", "d", "e"):
                t.heading(c, text=c.upper())
            t.pack(fill="both", expand=True)
            for i in range(100000):
                t.insert("", "end", values=(i, "192.168.0.%d" % (i % 256), "TCP", i * 7 % 1500, "row %d" % i))
        """),
    "text": ("Insert 20,000 lines into a Text and scroll to the end", """
        def work():
            t = tk.Text(root); t.pack(fill="both", expand=True)
            t.insert("end", "".join("line %05d: the quick brown fox jumps over the lazy dog\\n" % i
                                    for i in range(20000)))
            t.see("end")
        """),
    "canvas": ("Draw 5,000 rectangles and 5,000 texts on a Canvas", """
        def work():
            c = tk.Canvas(root, width=960, height=640); c.pack(fill="both", expand=True)
            for i in range(5000):
                x, y = i * 37 % 940, i * 53 % 620
                c.create_rectangle(x, y, x + 20, y + 10, fill="blue")
                c.create_text(x, y, text=str(i), anchor="nw")
        """),
    "updates": ("Change a label 1,000 times, updating the screen each time", """
        def work():
            l = tk.Label(root, text="start"); l.pack()
            for i in range(1000):
                l.configure(text="count %04d" % i)
                root.update()
        """),
    "scroll": ("Scroll a 10,000-row Treeview down one row at a time, 500 times", """
        def setup():
            global tree
            tree = ttk.Treeview(root, columns=("a", "b", "c"), show="headings")
            tree.pack(fill="both", expand=True)
            for i in range(10000):
                tree.insert("", "end", values=(i, "host-%d" % i, "info %d" % i))
            root.update()
        def work():
            for _ in range(500):
                tree.yview_scroll(1, "units")
                root.update()
        """),
}


def program(code):
    body = textwrap.dedent(code)
    setup = "setup()\n" if "def setup():" in body else ""
    return HEAD % (COLS * CELL[0], ROWS * CELL[1]) + body + setup + TAIL


def cpu_rss_of(pid):
    """表示サーバーのCPU時間(秒)とメモリ(KiB)。/procから。"""
    try:
        with open("/proc/%d/stat" % pid) as f:
            fields = f.read().rsplit(")", 1)[1].split()
        ticks = os.sysconf("SC_CLK_TCK")
        cpu = (int(fields[11]) + int(fields[12])) / ticks
        with open("/proc/%d/status" % pid) as f:
            rss = next(int(l.split()[1]) for l in f if l.startswith("VmRSS:"))
        return cpu, rss
    except (OSError, IndexError, StopIteration, ValueError):
        return None


def run(kind, path, out_path):
    """1回動かし、測った値の辞書を返す。"""
    env = dict(os.environ, BENCH_OUT=out_path, PYTHONIOENCODING="utf-8")
    server = int(os.environ["BENCH_XSERVER_PID"]) if kind == "gui" and os.environ.get("BENCH_XSERVER_PID") else None
    before = cpu_rss_of(server) if server else None
    sent = None
    spawned = time.time()
    if kind == "gui":
        p = subprocess.Popen([sys.executable, path], env=env, stdin=subprocess.DEVNULL)
    else:
        env["PYTHONPATH"] = PACKAGE + os.pathsep + env.get("PYTHONPATH", "") if os.path.isdir(
            os.path.join(PACKAGE, "tuitkinter")) else env.get("PYTHONPATH", "")
        env["TERM"] = "xterm-256color"
        for k in ("TUITK_BACKEND", "DISPLAY", "WAYLAND_DISPLAY"):
            env.pop(k, None)
        master, slave = pty.openpty()
        fcntl.ioctl(slave, termios.TIOCSWINSZ, struct.pack("HHHH", ROWS, COLS, 0, 0))
        p = subprocess.Popen([sys.executable, "-m", "tuitkinter", path], env=env, stdin=slave, stdout=slave,
                             stderr=slave, close_fds=True)
        os.close(slave)
        sent = 0
        tail = b""
        while True:
            if not select.select([master], [], [], 120)[0]:
                break
            try:
                chunk = os.read(master, 1 << 16)
            except OSError:
                break
            if not chunk:
                break
            sent += len(chunk)
            seen = tail + chunk
            for query, answer in ANSWERS:
                if query in seen and query not in tail:
                    os.write(master, answer)
            tail = seen[-16:]
        os.close(master)
    _, status, usage = os.wait4(p.pid, 0)
    if status != 0:
        raise RuntimeError("%s: the program failed (status %d)" % (kind, status))
    with open(out_path) as f:
        result = json.load(f)
    rss = usage.ru_maxrss
    if sys.platform == "darwin":
        rss //= 1024                 # macOSはバイト
    result["start"] = result.pop("ready") - spawned
    result.update(cpu=usage.ru_utime + usage.ru_stime, rss=rss, out=sent)
    if before:
        after = cpu_rss_of(server)
        if after:
            result.update(server_cpu=after[0] - before[0], server_rss=after[1])
    return result


def median(values):
    values = [v for v in values if v is not None]
    return statistics.median(values) if values else None


def versions():
    info = {"machine": platform.machine(), "system": platform.system(), "python": platform.python_version()}
    try:
        import tkinter
        info["tcl"] = tkinter.Tcl().eval("info patchlevel")
    except Exception:
        pass
    header = os.path.join(os.path.dirname(HERE), "include", "tuitk.h")
    if os.path.isdir(os.path.join(PACKAGE, "tuitkinter")) and os.path.exists(header):
        with open(header) as f:
            info["tuitk"] = next((l.split('"')[1] for l in f if "define TUITK_VERSION " in l), "?") + " (build)"
    else:
        try:
            from importlib import metadata
            info["tuitkinter"] = metadata.version("tuitkinter")
        except Exception:
            pass
    return info


def fmt(v, unit):
    if v is None:
        return "-"
    if unit == "s":
        return "%.3f" % v
    if unit == "MiB":
        return "%.1f" % (v / 1024)
    if unit == "KiB":
        return "%d" % round(v / 1024) if v >= 1024 else "%.1f" % (v / 1024)
    return str(v)


def table(results, kinds):
    head = ["scenario", "kind", "start s", "work s", "cpu s", "rss MiB"]
    if "tui" in kinds:
        head.append("out KiB")
    server = any(r.get("server_cpu") is not None for k in results.values() for r in k.values())
    if server:
        head += ["server cpu s", "server rss MiB"]
    lines = ["| " + " | ".join(head) + " |", "|" + "---|" * len(head)]
    for name, by_kind in results.items():
        for kind in kinds:
            r = by_kind.get(kind)
            if not r:
                continue
            row = [name, kind, fmt(r["start"], "s"), fmt(r["work"], "s"), fmt(r["cpu"], "s"), fmt(r["rss"], "MiB")]
            if "tui" in kinds:
                row.append(fmt(r["out"], "KiB"))
            if server:
                row += [fmt(r.get("server_cpu"), "s"), fmt(r.get("server_rss"), "MiB")]
            lines.append("| " + " | ".join(row) + " |")
    return "\n".join(lines)


def main():
    p = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    p.add_argument("--only", choices=["gui", "tui"], help="measure only one of them")
    p.add_argument("--repeat", type=int, default=3, help="runs per scenario (the median is shown)")
    p.add_argument("--scenario", action="append", choices=list(SCENARIOS), help="run only these (repeatable)")
    p.add_argument("--json", metavar="FILE", help="also write the results as JSON")
    args = p.parse_args()

    kinds = [args.only] if args.only else ["gui", "tui"]
    if "gui" in kinds and not (os.environ.get("DISPLAY") or os.environ.get("WAYLAND_DISPLAY")):
        sys.exit("bench: the GUI needs a display (DISPLAY). Use --only tui, or run it under Xvfb")
    names = args.scenario or list(SCENARIOS)
    results = {}
    with tempfile.TemporaryDirectory() as d:
        out_path = os.path.join(d, "out.json")
        for name in names:
            path = os.path.join(d, name + ".py")
            with open(path, "w") as f:
                f.write(program(SCENARIOS[name][1]))
            results[name] = {}
            for kind in kinds:
                runs = [run(kind, path, out_path) for _ in range(args.repeat)]
                results[name][kind] = {k: median([r.get(k) for r in runs]) for k in runs[0]}
                print("%-9s %s done" % (name, kind), file=sys.stderr)
    info = versions()
    print("Environment: " + ", ".join("%s %s" % kv for kv in info.items()))
    print()
    print(table(results, kinds))
    print()
    for name in names:
        print("- %s: %s" % (name, SCENARIOS[name][0]))
    if args.json:
        with open(args.json, "w") as f:
            json.dump({"environment": info, "results": results}, f, indent=2)


if __name__ == "__main__":
    main()
