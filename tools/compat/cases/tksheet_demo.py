"""tksheet: 1000行の表を、キーボードとマウスで選び、編集し、スクロールする。"""
import tkinter as tk

import tksheet

PIXELS = None
PACKAGES = ["tksheet"]


def build():
    root = tk.Tk()
    root.title("tksheet")
    root.sheet = tksheet.Sheet(root, data=[["r%dc%d" % (r, c) for c in range(5)] for r in range(1000)],
                               headers=["A", "B", "C", "D", "E"])
    root.sheet.enable_bindings()
    root.sheet.pack(fill="both", expand=True)
    return root


def check_select_with_the_mouse(screen, root):
    screen.wait_for("r0c0")
    screen.click("r2c1")
    selected = root.sheet.get_currently_selected()
    assert (selected.row, selected.column) == (2, 1), "clicked r2c1, selected %r" % (selected,)


def check_move_with_the_keyboard(screen, root):
    root.sheet.select_cell(2, 1)
    screen.press("Down")
    selected = root.sheet.get_currently_selected()
    assert (selected.row, selected.column) == (3, 1), "Down selected %r" % (selected,)


def check_edit_a_cell(screen, root):
    root.sheet.select_cell(3, 1)
    screen.press("F2")
    screen.press("Control-a")
    screen.type("edited\n")
    assert root.sheet.get_cell_data(3, 1) == "edited", "the cell holds %r" % root.sheet.get_cell_data(3, 1)
    screen.wait_for("edited")


def check_scroll_with_the_wheel(screen, root):
    screen.scroll("r5c0", -10)
    assert screen.find("r0c0") is None, "the mouse wheel did not scroll"


if __name__ == "__main__":
    build().mainloop()
