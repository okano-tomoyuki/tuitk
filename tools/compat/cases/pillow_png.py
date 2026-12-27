"""Pillow: ImageTkを避ける書き方。PNGに変えて、標準のPhotoImageで出す。"""
import io
import tkinter as tk

from PIL import Image, ImageDraw

PIXELS = None
PACKAGES = ["pillow"]


def build():
    root = tk.Tk()
    root.title("Pillow and PNG")
    im = Image.new("RGB", (64, 32), "navy")
    ImageDraw.Draw(im).ellipse((8, 4, 56, 28), fill="gold")
    buf = io.BytesIO()
    im.save(buf, "PNG")
    root.photo = tk.PhotoImage(data=buf.getvalue())
    tk.Label(root, image=root.photo).pack()
    tk.Label(root, text="an image above").pack()
    return root


def check_shown(screen, root):
    screen.wait_for("an image above")
    assert (root.photo.width(), root.photo.height()) == (64, 32), "the photo is %dx%d" % (
        root.photo.width(), root.photo.height())


if __name__ == "__main__":
    build().mainloop()
