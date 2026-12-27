"""A tour of the supported widgets, the tkinter version of example/tcl/widgets.tcl.

    python3 -m tuitkinter example/py/widgets.py    in the terminal
    python3 -m tuitkinter --demo                   the same, from the installed package
    python3 example/py/widgets.py                  in a window, with the real Tk
"""
import tkinter as tk
from tkinter import messagebox, ttk

STATUS = "F10: menu  Tab: move  Space/Enter: activate  Ctrl+C: quit"


def main():
    root = tk.Tk()
    root.title("tuitk widgets")

    name = tk.StringVar(root)
    volume = tk.DoubleVar(root, 30)
    count = tk.StringVar(root, "1")
    notify = tk.BooleanVar(root)
    size = tk.StringVar(root, "M")
    color = tk.StringVar(root, "Green")
    wrap = tk.StringVar(root, "word")

    def greet():
        messagebox.showinfo("Greeting", "Hello, %s!" % name.get(), detail="Size: %s" % size.get(), parent=root)

    top = None

    def open_top():
        # Drag the title bar to move; drag the right or bottom edge or the grip at the bottom right to resize.
        nonlocal top
        if top is not None and top.winfo_exists():
            top.lift()
            top.ok.focus()
            return
        top = tk.Toplevel(root)
        top.title("Another window")
        tk.Message(top, aspect=300, text="Drag the title bar to move this window. Drag the right or bottom edge, "
                   "or the grip at the bottom right, to resize it.").grid(row=0, column=0, columnspan=2, sticky="ew")
        f = tk.Frame(top)
        t = tk.Text(f, width=30, height=4)
        s = tk.Scrollbar(f, command=t.yview)
        t.configure(yscrollcommand=s.set)
        s.pack(side="right", fill="y")
        t.pack(side="left", fill="both", expand=True)
        f.grid(row=1, column=0, columnspan=2, sticky="nsew")
        top.ok = tk.Button(top, text="Close", command=top.destroy)
        top.ok.grid(row=2, column=0)
        ttk.Sizegrip(top).grid(row=2, column=1, sticky="se")
        top.rowconfigure(1, weight=1)
        top.columnconfigure(0, weight=1)
        top.bind("<Escape>", lambda e: top.destroy())
        top.update_idletasks()
        top.minsize(20, top.winfo_reqheight())
        top.ok.focus()

    # Menus
    menu = tk.Menu(root)
    file = tk.Menu(menu, tearoff=False)
    menu.add_cascade(label="File", underline=0, menu=file)
    file.add_command(label="Greet", command=greet)
    file.add_command(label="Clear memo", command=lambda: memo.delete("1.0", "end"))
    file.add_command(label="Another window", command=open_top)
    file.add_separator()
    file.add_command(label="Quit", accelerator="Ctrl+C", command=root.destroy)
    view = tk.Menu(menu, tearoff=False)
    menu.add_cascade(label="View", menu=view)
    for mode, label in (("char", "Wrap at characters"), ("word", "Wrap at words"), ("none", "No wrap")):
        view.add_radiobutton(label=label, variable=wrap, value=mode, command=lambda: memo.configure(wrap=wrap.get()))
    root.configure(menu=menu)

    tk.Label(root, text="tuitk widget tour", bg="navy", fg="white", font=("Helvetica", 12, "bold")).pack(fill="x")

    body = tk.Frame(root)
    body.pack(fill="both", expand=True, padx=1, pady=1)

    # Input
    box = tk.LabelFrame(body, text="Input")
    box.grid(row=0, column=0, sticky="nsew")
    tk.Label(box, text="Name").grid(row=0, column=0, sticky="w", padx=1)
    first = tk.Entry(box, textvariable=name, width=24)
    first.grid(row=0, column=1, sticky="w", padx=1)
    tk.Label(box, text="Password").grid(row=1, column=0, sticky="w", padx=1)
    tk.Entry(box, show="*", width=24).grid(row=1, column=1, sticky="w", padx=1)
    tk.Label(box, text="Volume", anchor="w").grid(row=2, column=0, sticky="we", padx=1)
    ttk.Scale(box, to=100, variable=volume).grid(row=2, column=1, sticky="we", padx=1)
    tk.Label(box, text="Count").grid(row=3, column=0, sticky="w", padx=1)
    tk.Spinbox(box, from_=1, to=99, width=4, textvariable=count).grid(row=3, column=1, sticky="w", padx=1)
    ttk.Progressbar(box, variable=volume).grid(row=3, column=1, sticky="e", padx=1)

    # Options
    box = tk.LabelFrame(body, text="Options")
    box.grid(row=0, column=1, sticky="nsew")
    ttk.Checkbutton(box, text="Notify me", variable=notify).pack(anchor="w", padx=1)
    for s in "SML":
        ttk.Radiobutton(box, text="Size " + s, variable=size, value=s).pack(anchor="w", padx=1)

    # Cities
    box = tk.LabelFrame(body, text="Cities")
    box.grid(row=1, column=0, sticky="nsew")
    cities = tk.Listbox(box, height=5)
    s = tk.Scrollbar(box, command=cities.yview)
    cities.configure(yscrollcommand=s.set)
    for city in ("Amsterdam", "Berlin", "Cairo", "東京", "Lisbon", "Nairobi", "New York", "Paris", "São Paulo", "서울",
                 "Sydney"):
        cities.insert("end", city)
    ttk.Combobox(box, textvariable=color, values=("Red", "Green", "Blue", "Yellow"), state="readonly",
                 width=10).pack(side="right", anchor="n", padx=1)
    s.pack(side="right", fill="y")
    cities.pack(fill="both", expand=True)

    # Memo
    box = tk.LabelFrame(body, text="Memo")
    box.grid(row=1, column=1, sticky="nsew")
    memo = tk.Text(box, width=20, height=5, undo=True, wrap=wrap.get())
    s = tk.Scrollbar(box, command=memo.yview)
    memo.configure(yscrollcommand=s.set)
    s.pack(side="right", fill="y")
    memo.pack(fill="both", expand=True)
    memo.insert("end", "Text can have colors and underlines.\n", (), "Ctrl+Z", "key", " to undo")
    memo.tag_configure("key", underline=True, foreground="blue")

    body.rowconfigure(1, weight=1)
    body.columnconfigure(0, weight=2)
    body.columnconfigure(1, weight=1)

    ttk.Separator(root).pack(fill="x")
    status = tk.Label(root, anchor="w", text=STATUS)
    status.pack(fill="x", side="bottom")

    buttons = tk.Frame(root)
    buttons.pack(pady=1)
    tk.Button(buttons, text="Greet", command=greet).pack(side="left", padx=1)
    tk.Button(buttons, text="Another window", command=open_top).pack(side="left", padx=1)
    tk.Button(buttons, text="Quit", fg="red", command=root.destroy).pack(side="left", padx=1)

    def configured(event):
        if event.widget is root:
            status.configure(text="Screen: %dx%d  %s" % (event.width, event.height, STATUS))
    root.bind("<Configure>", configured)
    first.focus()
    root.mainloop()


if __name__ == "__main__":
    main()
