"""ttkbootstrap: テーマを付けた窓に、ボタン、丸いトグル、入力欄、進み具合の棒を置く。"""
import ttkbootstrap as tb

PIXELS = (8, 16)
PACKAGES = ["ttkbootstrap", "pillow"]


def build():
    app = tb.Window(themename="superhero")
    app.title("ttkbootstrap")
    app.count = tb.IntVar(value=0)
    tb.Button(app, text="Primary", bootstyle="primary",
              command=lambda: app.count.set(app.count.get() + 1)).pack(pady=4)
    tb.Checkbutton(app, text="Round toggle", bootstyle="round-toggle").pack(pady=4)
    tb.Entry(app).pack(pady=4)
    tb.Progressbar(app, value=60, bootstyle="success").pack(pady=4)
    return app


def check_button(screen, app):
    screen.click(screen.wait_for("Primary"))
    assert app.count.get() == 1, "the button did not run its command"


if __name__ == "__main__":
    build().mainloop()
