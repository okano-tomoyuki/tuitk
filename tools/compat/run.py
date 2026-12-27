"""tkinterを使うライブラリが、tuitkinterで動くかを、メモリ上の画面で確かめる。

cases/のファイルは、それぞれ一つのライブラリを使う小さなプログラム。build()が窓を作って返し、check_...(screen, window)
という関数が、書いた順に、tuitkinter.testing.Screenで窓を操作して確かめる(失敗は例外)。一つが失敗しても次へ進む。
ライブラリによってはPythonごと落ちるので、ケースごとに別のプロセスで python -m tuitkinter として動かす。落ちる前に
済んだ確認の結果は残る。

    python3 tools/compat/run.py                     # すべて。Markdownの表を標準出力へ
    python3 tools/compat/run.py tksheet_demo        # 一部だけ
    python3 tools/compat/run.py --out screens       # 確認ごとの画面(文字)とログも残す
    python3 -m tuitkinter --pixels 8x16 tools/compat/cases/customtkinter_demo.py   # 一つを自分で見る

build()が例外なしに窓を作って描けたら「起動する」。見た目はここでは判断せず、人が見る。
"""
import argparse
import ast
import importlib
import importlib.metadata
import json
import os
import signal
import subprocess
import sys
import time
import traceback

HERE = os.path.dirname(os.path.abspath(__file__))
CASES = os.path.join(HERE, "cases")
TIMEOUT = 120


def case_names():
    return sorted(name[:-3] for name in os.listdir(CASES) if name.endswith(".py") and not name.startswith("_"))


# ------------------------------------------------------------ 子のプロセス


def child(name, out, size):
    import inspect

    import tuitkinter
    from tuitkinter import testing

    def report(kind, **values):
        print(kind + " " + json.dumps(values), flush=True)

    def save(stage, screen):
        if out:
            try:
                text = screen.text()
            except Exception:
                return
            with open(os.path.join(out, "%s.%s.txt" % (name, stage)), "w", encoding="utf-8") as f:
                f.write(text + "\n")

    def failure(e):
        first = str(e).strip().splitlines()[0] if str(e).strip() else ""
        return {"error": "%s: %s" % (type(e).__name__, first), "traceback": traceback.format_exc()}

    sys.path.insert(0, CASES)
    try:
        case = importlib.import_module(name)
    except BaseException as e:
        return report("START", ok=False, **failure(e))
    checks = [(n[6:], f) for n, f in vars(case).items() if n.startswith("check_") and inspect.isfunction(f)]
    checks.sort(key=lambda item: item[1].__code__.co_firstlineno)
    report("CHECKS", names=[n for n, _ in checks])
    if case.PIXELS:
        tuitkinter.pixelcell(*case.PIXELS)
    screen = testing.Screen(*size)
    try:
        screen.start()
        window = case.build()
        screen.update()
    except BaseException as e:
        save("start", screen)
        report("START", ok=False, **failure(e))
        return screen.close(check=False)
    save("start", screen)
    report("START", ok=True)
    for check, function in checks:
        try:
            function(screen, window)
            screen.update()
            report("CHECK", name=check, ok=True)
        except BaseException as e:
            report("CHECK", name=check, ok=False, **failure(e))
        save(check, screen)
    try:
        screen.close()
    except BaseException as e:
        report("CHECK", name="close", ok=False, **failure(e))


# ------------------------------------------------------------ 親のプロセス


def versions(case_file):
    """ケースのPACKAGESに書いたパッケージの版。ケースはimportせずに読む。"""
    found = []
    with open(case_file, encoding="utf-8") as f:
        for line in f:
            if line.startswith("PACKAGES"):
                for package in ast.literal_eval(line.split("=", 1)[1]):
                    try:
                        found.append("%s %s" % (package, importlib.metadata.version(package)))
                    except importlib.metadata.PackageNotFoundError:
                        found.append("%s (not installed)" % package)
    return found


def summary(case_file):
    with open(case_file, encoding="utf-8") as f:
        text = f.read()
    return text.split('"""')[1].strip() if text.startswith('"""') else ""


def run_case(name, out, size):
    command = [sys.executable, "-X", "faulthandler", "-m", "tuitkinter", os.path.abspath(__file__),
               "--child", name, "--size", "%dx%d" % size]
    if out:
        command += ["--out", out]
    started = time.monotonic()
    result = {"started": None, "checks": {}, "errors": []}
    try:
        done = subprocess.run(command, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                              timeout=TIMEOUT)
        stdout, log, code = done.stdout, done.stderr, done.returncode
    except subprocess.TimeoutExpired as e:
        stdout, log, code = e.stdout or b"", e.stderr or b"", None
    log = log.decode(errors="replace")
    names = []
    for line in stdout.decode(errors="replace").splitlines():
        kind, _, values = line.partition(" ")
        if kind not in ("CHECKS", "START", "CHECK"):
            continue
        values = json.loads(values)
        if kind == "CHECKS":
            names = values["names"]
        elif kind == "START":
            result["started"] = values["ok"]
        else:
            result["checks"][values["name"]] = values["ok"]
        if not values.get("ok", True):
            result["errors"].append("%s: %s" % ("build" if kind == "START" else values["name"], values["error"]))
            log = values["traceback"] + log
    if code is None:
        result["errors"].append("no answer in %d s" % TIMEOUT)
    elif code < 0 or (code != 0 and result["started"] is not False):
        crash = [line.strip() for line in log.splitlines() if line.strip().startswith("File ")]
        what = "Python crashed (%s)" % signal.Signals(-code).name if code < 0 else "exited with %d" % code
        result["errors"].append(what + (" at " + crash[0][5:] if crash else ""))
    for check in names:
        result["checks"].setdefault(check, None)        # その前にプロセスが終わって、届かなかった
    result["seconds"] = round(time.monotonic() - started, 1)
    result["log"] = log
    return result


def marks(result):
    if result["started"] is None:
        return "crash", "-"
    if not result["started"]:
        return "no", "-"
    checks = result["checks"]
    passed = sum(1 for ok in checks.values() if ok)
    return "yes", "%d/%d" % (passed, len(checks))


def environment():
    import platform
    import tkinter
    try:
        tuitk = importlib.metadata.version("tuitkinter")
    except importlib.metadata.PackageNotFoundError:
        tuitk = "(from the source tree)"
    return "tuitkinter %s, Python %s, Tcl %s, %s %s" % (
        tuitk, platform.python_version(), tkinter.Tcl().eval("info patchlevel"), platform.system(),
        platform.machine())


def main():
    parser = argparse.ArgumentParser(description="Check whether tkinter libraries run on tuitkinter.")
    parser.add_argument("cases", nargs="*", help="names of files in cases/, without .py (default: all)")
    parser.add_argument("--out", help="a folder for the screens, as text, and the logs")
    parser.add_argument("--size", default="100x30", help="the screen size in characters (default 100x30)")
    parser.add_argument("--json", help="also write the results to this file")
    parser.add_argument("--child", help=argparse.SUPPRESS)
    args = parser.parse_args()
    size = tuple(int(n) for n in args.size.split("x"))
    if args.child:
        return child(args.child, args.out, size)
    names = args.cases or case_names()
    unknown = sorted(set(names) - set(case_names()))
    if unknown:
        parser.error("no such case: " + ", ".join(unknown))
    if args.out:
        os.makedirs(args.out, exist_ok=True)
    results = {}
    for name in names:
        print("%s ..." % name, file=sys.stderr, flush=True)
        result = run_case(name, args.out and os.path.abspath(args.out), size)
        result["versions"] = versions(os.path.join(CASES, name + ".py"))
        result["summary"] = summary(os.path.join(CASES, name + ".py"))
        results[name] = result
        if args.out:
            with open(os.path.join(args.out, name + ".log"), "w", encoding="utf-8") as f:
                f.write(result["log"])
        for error in result["errors"]:
            print("  " + error, file=sys.stderr, flush=True)
    print(environment())
    print()
    print("| Case | Packages | Starts | Checks passed | Failures |")
    print("|---|---|---|---|---|")
    for name, result in results.items():
        starts, passed = marks(result)
        errors = "<br>".join(e.split(". ")[0] for e in result["errors"]).replace("|", "\\|")
        print("| %s | %s | %s | %s | %s |" % (name, ", ".join(result["versions"]) or "-", starts, passed, errors))
    if args.json:
        with open(args.json, "w", encoding="utf-8") as f:
            json.dump({"environment": environment(), "results": results}, f, indent=2)
    return 0


if __name__ == "__main__":
    sys.exit(main())
