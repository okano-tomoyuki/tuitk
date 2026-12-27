"""Pillow: 多くのプログラムと同じく、ImageTk.PhotoImageで画像を出す。"""
import tkinter as tk

from PIL import Image, ImageDraw, ImageTk

PIXELS = None
PACKAGES = ["pillow"]


def picture():
    im = Image.new("RGB", (64, 32), "navy")
    ImageDraw.Draw(im).ellipse((8, 4, 56, 28), fill="gold")
    return im


def build():
    root = tk.Tk()
    root.title("ImageTk")
    root.photo = ImageTk.PhotoImage(picture())
    tk.Label(root, image=root.photo).pack()
    tk.Label(root, text="an image above").pack()
    return root


def check_shown(screen, root):
    screen.wait_for("an image above")


if __name__ == "__main__":
    build().mainloop()
