"""標準のダイアログ: messagebox、simpledialog、filedialog、colorchooserを開き、画面の上で答える。"""
import os
import tempfile
import tkinter as tk
from tkinter import colorchooser, filedialog, messagebox, simpledialog

PIXELS = None
PACKAGES = []


def build():
    root = tk.Tk()
    root.title("Dialogs")
    tk.Label(root, text="dialogs").pack()
    return root


def check_messagebox(screen, root):
    screen.wait_for("dialogs")
    root.after(50, lambda: screen.click(screen.wait_for("Yes")))
    assert messagebox.askyesno("Question", "Continue?") is True, "askyesno"


def check_simpledialog(screen, root):
    root.after(50, lambda: (screen.wait_for("Your name"), screen.type("Ada\n")))
    answer = simpledialog.askstring("Name", "Your name")
    assert answer == "Ada", "askstring gave %r" % answer


def check_filedialog(screen, root):
    folder = tempfile.mkdtemp()
    path = os.path.join(folder, "notes.txt")
    open(path, "w").close()
    root.after(50, lambda: (screen.wait_for("notes.txt"), screen.type(path + "\n")))
    answer = filedialog.askopenfilename(initialdir=folder)
    assert answer and os.path.samefile(answer, path), "askopenfilename gave %r" % answer


def check_colorchooser(screen, root):
    root.after(50, lambda: (screen.wait_for("OK"), screen.click("OK")))
    answer = colorchooser.askcolor("#336699")
    assert answer[1] and answer[1].lower() == "#336699", "askcolor gave %r" % (answer,)

if __name__ == "__main__":
    build().mainloop()
