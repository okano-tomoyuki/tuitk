"""matplotlib: FigureCanvasTkAggに折れ線を描く(ナビゲーションのツールバーはアイコンにPIL.ImageTkを使う)。"""
import tkinter as tk

import matplotlib

matplotlib.use("TkAgg")
from matplotlib.backends.backend_tkagg import FigureCanvasTkAgg  # noqa: E402
from matplotlib.figure import Figure  # noqa: E402

PIXELS = (8, 16)
PACKAGES = ["matplotlib"]


def build():
    root = tk.Tk()
    root.title("matplotlib")
    fig = Figure(figsize=(6, 3), dpi=72)
    fig.add_subplot().plot([1, 3, 2, 4])
    root.canvas = FigureCanvasTkAgg(fig, root)
    root.canvas.get_tk_widget().pack(fill="both", expand=True)
    tk.Label(root, text="a plot above").pack()
    return root


def check_draw(screen, root):
    root.canvas.draw()
    screen.wait_for("a plot above")


if __name__ == "__main__":
    build().mainloop()
