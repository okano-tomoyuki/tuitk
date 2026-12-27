"""turtle(標準ライブラリ): 正方形と円を描き、canvasをクリックし、turtle.mainloop()が待つかを見る。"""
import time
import turtle

PIXELS = None
PACKAGES = []


def build():
    screen = turtle.Screen()
    screen.title("turtle")
    t = turtle.Turtle()
    t.speed(0)
    for _ in range(4):
        t.forward(20)
        t.left(90)
    t.circle(10)
    t.write("done", font=("Arial", 12, "normal"))
    screen.clicked = []
    screen.onclick(lambda x, y: screen.clicked.append((x, y)))
    root = screen.getcanvas().winfo_toplevel()
    root.turtle_screen = screen
    return root


def check_drawn(screen, root):
    screen.wait_for("done")


def check_click(screen, root):
    w, h = screen.size
    screen.click((w // 2, h // 2 + 6))
    assert root.turtle_screen.clicked, "the click did not reach onclick"


def check_mainloop_waits(screen, root):
    quit = root.after(500, root.quit)
    started = time.monotonic()
    turtle.mainloop()
    waited = time.monotonic() - started
    root.after_cancel(quit)
    assert waited > 0.4, "turtle.mainloop() returned after %.3f s, before the window was closed" % waited


def check_canvas_mainloop_waits(screen, root):
    quit = root.after(500, root.quit)
    started = time.monotonic()
    turtle.getcanvas().mainloop()
    waited = time.monotonic() - started
    root.after_cancel(quit)
    assert waited > 0.4, "getcanvas().mainloop() returned after %.3f s" % waited


if __name__ == "__main__":
    build()
    turtle.getcanvas().mainloop()       # tuitkinterでは、turtle.mainloop()はすぐに返る
