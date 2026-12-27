"""canvas: a clock on the left and shapes you can move with the mouse on the right. The tkinter version of
example/tcl/canvas.tcl.

    python3 -m tuitkinter example/py/canvas.py    (Ctrl-q quits)

Coordinates can be written in pixels. Inside a canvas, 8x16 pixels make one cell.
"""
import math
import time
import tkinter as tk


def main():
    root = tk.Tk()
    root.title("canvas")
    root.bind("<Control-q>", lambda e: root.destroy())

    clock = tk.Canvas(root, width=200, height=208)
    board = tk.Canvas(root, width=384, height=208, scrollregion=(0, 0, 640, 400), bd=1, relief="solid")
    sx = tk.Scrollbar(root, orient="horizontal", command=board.xview)
    sy = tk.Scrollbar(root, command=board.yview)
    board.configure(xscrollcommand=sx.set, yscrollcommand=sy.set)
    clock.grid(row=0, column=0, sticky="nsew")
    board.grid(row=0, column=1, sticky="nsew")
    sy.grid(row=0, column=2, sticky="nsew")
    sx.grid(row=1, column=1, sticky="ew")
    tk.Label(root, text="Drag shapes to move them, right-click to bring one to the front. Drag the dots to reshape "
             "the line").grid(row=2, column=0, columnspan=3, sticky="w")
    root.columnconfigure(1, weight=1)
    root.rowconfigure(0, weight=1)

    # --- Clock
    clock.create_oval(10, 10, 190, 190)
    for h in range(1, 13):
        a = h * math.pi / 6
        clock.create_text(100 + 72 * math.sin(a), 100 - 72 * math.cos(a), text=str(h))
    clock.create_line(100, 100, 100, 100, tags="hour", width=6)
    clock.create_line(100, 100, 100, 100, tags="minute", width=1)
    clock.create_line(100, 100, 100, 100, tags="second", width=1, fill="red")

    def tick():
        now = time.localtime()
        h, m, s = now.tm_hour % 12, now.tm_min, now.tm_sec
        for hand, turn, length in (("hour", (h + m / 60) / 12, 42), ("minute", m / 60, 62), ("second", s / 60, 68)):
            a = 2 * math.pi * turn
            clock.coords(hand, 100, 100, 100 + length * math.sin(a), 100 - length * math.cos(a))
        root.after(1000, tick)
    tick()

    # --- Shapes to move
    board.create_rectangle(24, 24, 128, 88, fill="#204a87", tags="box")
    board.create_text(76, 56, text="Box", fill="white", tags="box")
    board.create_oval(168, 24, 272, 104, fill="#8ae234", tags="circle")
    board.create_polygon(320, 96, 352, 24, 376, 96, fill="#f57900", outline="", tags="triangle")
    board.create_line(32, 168, 128, 120, 224, 200, 344, 136, smooth=True, fill="#cc0000", tags="curve")
    board.create_line(130, 56, 166, 56, arrow="last")
    board.create_rectangle(420, 220, 620, 380, dash=(4, 4))
    board.create_text(520, 300, text="Scrolled area")
    back = tk.Button(board, text="Back to start", command=lambda: (board.xview_moveto(0), board.yview_moveto(0)))
    board.create_window(520, 340, window=back)

    points = board.coords("curve")
    for i in range(0, len(points), 2):
        x, y = points[i], points[i + 1]
        board.create_oval(x - 5, y - 5, x + 5, y + 5, fill="#cc0000", tags=("handle", "handle%d" % (i // 2)))

    drag = {}

    def press(event):
        drag["tags"] = board.gettags("current")
        drag["x"], drag["y"] = board.canvasx(event.x), board.canvasy(event.y)

    def motion(event):
        x, y = board.canvasx(event.x), board.canvasy(event.y)
        tags = drag.get("tags", ())
        if tags and tags[0] == "handle":
            n = int(tags[1][6:])
            board.move(tags[1], x - drag["x"], y - drag["y"])
            a, b, c, d = board.bbox("handle%d" % n)
            points = board.coords("curve")
            points[2 * n:2 * n + 2] = [(a + c) / 2, (b + d) / 2]
            board.coords("curve", *points)
        elif tags and tags[0] in ("box", "circle", "triangle"):
            board.move(tags[0], x - drag["x"], y - drag["y"])
        drag["x"], drag["y"] = x, y

    def front(event):
        tags = board.gettags("current")
        if tags:
            board.tag_raise(tags[0])

    board.tag_bind("all", "<Button-1>", press)
    board.tag_bind("all", "<B1-Motion>", motion)
    board.tag_bind("all", "<Button-3>", front)
    root.mainloop()


if __name__ == "__main__":
    main()
