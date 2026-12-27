"""Window management, the tkinter version of example/tcl/windows.tcl. The first window is an ordinary window too,
so you can try maximizing, minimizing and the taskbar.

    python3 -m tuitkinter example/py/windows.py    (Ctrl-q quits)

Things to try:
  - Drag the title bar to move a window; drag the right or bottom edge to resize it
  - In the title bar, [_] minimizes, [^] maximizes ([v] restores) and [x] closes. Double-clicking the title maximizes
  - Click the taskbar on the bottom line to switch windows. F6 and Shift+F6 also move between them
  - Change the initial state with TUITK_OPTS=root:zoomed, TUITK_OPTS=root:fullscreen or TUITK_OPTS=taskbar:on|off

The taskbar and its list of windows (tuitk::taskbar) exist only in the terminal.
"""
import tkinter as tk
from tkinter import messagebox


def main():
    root = tk.Tk()
    root.title("Windows")
    root.bind("<Control-q>", lambda e: root.destroy())
    count = 0
    taskbar = tk.StringVar(root, root.tk.call("tuitk::taskbar"))

    def refresh():
        # List the state of each window and refresh it periodically.
        windows.delete(0, "end")
        for item in root.tk.splitlist(root.tk.call("tuitk::taskbar", "items")):
            w, state = root.tk.splitlist(item)[:2]
            windows.insert("end", "%-10s %-8s %s" % (w, state, root.tk.call("wm", "geometry", w)))
        root.after(300, refresh)

    def new_window():
        nonlocal count
        count += 1
        w = tk.Toplevel(root)
        w.title("Window %d" % count)
        # Open from the top right, shifting a little each time
        w.geometry("-%d+%d" % (3 * (count % 8), count % 8))
        tk.Label(w, text="This is %s" % w).pack(pady=1)
        b = tk.Frame(w)
        tk.Button(b, text="Maximize", command=lambda: w.state("zoomed")).pack(side="left", padx=1)
        tk.Button(b, text="Restore", command=lambda: w.state("normal")).pack(side="left", padx=1)
        tk.Button(b, text="Minimize", command=w.iconify).pack(side="left", padx=1)
        tk.Button(b, text="Close", command=w.destroy).pack(side="left", padx=1)
        b.pack(padx=1, pady=1)

    fixed = None

    def fixed_window():
        nonlocal fixed
        if fixed is not None and fixed.winfo_exists():
            fixed.deiconify()
            return
        fixed = tk.Toplevel(root)
        fixed.title("Fixed size")
        fixed.resizable(False, False)
        tk.Label(fixed, text="A window with resizable(False, False)\nhas no maximize button").pack(padx=2, pady=1)

    def dialog():
        messagebox.showinfo("Dialog", "A dialog (wm transient) stays off\nthe taskbar and has only a close button",
                            parent=root)

    def fullscreen():
        root.attributes("-fullscreen", not root.attributes("-fullscreen"))

    tk.Label(root, text="Try the title bar buttons, the taskbar and F6", anchor="w").pack(fill="x", padx=1)
    b = tk.Frame(root)
    tk.Button(b, text="New window", command=new_window).pack(side="left", padx=1)
    tk.Button(b, text="Fixed-size window", command=fixed_window).pack(side="left", padx=1)
    tk.Button(b, text="Dialog", command=dialog).pack(side="left", padx=1)
    s = tk.Frame(root)
    tk.Button(s, text="Maximize", command=lambda: root.state("zoomed")).pack(side="left", padx=1)
    tk.Button(s, text="Restore", command=lambda: root.state("normal")).pack(side="left", padx=1)
    tk.Button(s, text="Minimize", command=root.iconify).pack(side="left", padx=1)
    tk.Button(s, text="Toggle fullscreen", command=fullscreen).pack(side="left", padx=1)
    b.pack(anchor="w", padx=1, pady=1)
    s.pack(anchor="w", padx=1, pady=1)
    t = tk.LabelFrame(root, text="Taskbar")
    for mode in ("auto", "on", "off"):
        tk.Radiobutton(t, text=mode, value=mode, variable=taskbar,
                       command=lambda: root.tk.call("tuitk::taskbar", taskbar.get())).pack(side="left", padx=1)
    t.pack(fill="x", padx=1)
    windows = tk.Listbox(root, height=5, width=44)
    windows.pack(fill="both", expand=True, padx=1, pady=1)
    tk.Label(root, text="Ctrl-q quits", anchor="w").pack(fill="x", padx=1)

    new_window()
    refresh()
    root.mainloop()


if __name__ == "__main__":
    main()
