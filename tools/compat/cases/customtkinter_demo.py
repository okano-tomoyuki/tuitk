"""CustomTkinter: よく使うウィジェット、タブ、スクロールする枠。"""
import customtkinter as ctk

PIXELS = (8, 16)
PACKAGES = ["customtkinter"]


def build():
    app = ctk.CTk()
    app.title("CustomTkinter")
    app.geometry("640x400")
    app.status = ctk.StringVar(value="ready")
    tabs = ctk.CTkTabview(app)
    tabs.pack(fill="both", expand=True, padx=8, pady=8)
    form = tabs.add("Form")
    tabs.add("List")
    app.tabs = tabs
    app.entry = ctk.CTkEntry(form, placeholder_text="name")
    app.entry.pack(pady=4)
    app.check = ctk.CTkCheckBox(form, text="Subscribe")
    app.check.pack(pady=4)
    app.switch = ctk.CTkSwitch(form, text="Dark mode",
                               command=lambda: ctk.set_appearance_mode("dark" if app.switch.get() else "light"))
    app.switch.pack(pady=4)
    app.option = ctk.CTkOptionMenu(form, values=["Small", "Medium", "Large"])
    app.option.pack(pady=4)
    app.slider = ctk.CTkSlider(form, from_=0, to=100)
    app.slider.pack(pady=4)
    ctk.CTkButton(form, text="Send", command=lambda: app.status.set("sent " + app.entry.get())).pack(pady=4)
    ctk.CTkLabel(form, textvariable=app.status).pack(pady=4)
    scroll = ctk.CTkScrollableFrame(tabs.tab("List"))
    scroll.pack(fill="both", expand=True)
    for i in range(50):
        ctk.CTkLabel(scroll, text="item %d" % i).pack(anchor="w")
    return app


def check_entry_and_button(screen, app):
    screen.wait_for("Send")
    screen.click("name")
    screen.type("Ada")
    screen.click("Send")
    screen.wait_for("sent Ada")


def check_check_box(screen, app):
    screen.click("Subscribe")
    assert app.check.get() == 1, "the check box did not change"


def check_switch(screen, app):
    screen.click("Dark mode")
    assert app.switch.get() == 1, "the switch did not change"


def check_option_menu(screen, app):
    screen.click("Small")
    screen.click(screen.wait_for("Large"))
    assert app.option.get() == "Large", "the option menu gave %r" % app.option.get()


def check_tab_view(screen, app):
    screen.click("List")
    screen.wait_for("item 0")


def check_scrollable_frame(screen, app):
    screen.scroll("item 3", -5)
    assert screen.find("item 0") is None, "the mouse wheel did not scroll the frame"


if __name__ == "__main__":
    build().mainloop()
