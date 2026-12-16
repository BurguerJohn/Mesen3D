"""Small set of desktop controls, shared by the scene picker and frame viewer."""
import tkinter as tk
from tkinter import ttk

BG = "#0c1119"
PANEL = "#151d29"
SURFACE = "#1f2b3a"
EDGE = "#304055"
FG = "#f3f7ff"
DIM = "#a7b8ce"
SOFT = "#7d93ae"
MINT = "#62e8c3"
AMBER = "#ffbe70"
BLUE = "#81aaff"
INK = "#082721"
FONT = "Segoe UI"


def style(root):
    root.configure(bg=BG)
    root.option_add("*Font", (FONT, -14))
    root.option_add("*TCombobox*Listbox.background", SURFACE)
    root.option_add("*TCombobox*Listbox.foreground", FG)
    root.option_add("*TCombobox*Listbox.selectBackground", EDGE)
    root.option_add("*TCombobox*Listbox.selectForeground", MINT)
    look = ttk.Style(root)
    look.theme_use("clam")
    look.configure("TCombobox", fieldbackground=SURFACE, foreground=FG, background=SURFACE,
                   bordercolor=EDGE, arrowcolor=DIM, padding=5, lightcolor=SURFACE, darkcolor=SURFACE)
    look.map("TCombobox", fieldbackground=[("readonly", SURFACE)], foreground=[("disabled", SOFT)],
             selectbackground=[("readonly", SURFACE)], selectforeground=[("readonly", FG)],
             arrowcolor=[("active", MINT)], bordercolor=[("focus", MINT)])
    look.configure("Vertical.TScrollbar", background=EDGE, borderwidth=0, width=12,
                   troughcolor=PANEL, arrowcolor=DIM, lightcolor=EDGE, darkcolor=EDGE)
    look.configure("TProgressbar", background=MINT, troughcolor=BG, bordercolor=BG,
                   lightcolor=MINT, darkcolor=MINT, thickness=3)


def box(parent, bg=PANEL, **kw):
    return tk.Frame(parent, bg=bg, **kw)


def label(parent, text="", color=FG, size=14, bold=False, **kw):
    return tk.Label(parent, text=text, bg=parent["bg"], fg=color, bd=0, padx=0, pady=0,
                    font=(FONT, -size, "bold" if bold else "normal"), anchor="w", **kw)


def button(parent, text, command, primary=False, small=False):
    return tk.Button(parent, text=text, command=command, bg=MINT if primary else SURFACE,
                     fg=INK if primary else FG, activebackground="#95f8dc" if primary else EDGE,
                     activeforeground=INK if primary else FG, disabledforeground=SOFT,
                     cursor="hand2", font=(FONT, -13 if small else -14, "bold"), relief="flat",
                     bd=0, highlightthickness=0, padx=8 if small else 12, pady=5 if small else 7)


def entry(parent, variable, width=12):
    return tk.Entry(parent, textvariable=variable, width=width, bg=SURFACE, fg=FG,
                    insertbackground=MINT, relief="flat", highlightcolor=MINT, highlightbackground=EDGE,
                    selectbackground=EDGE, selectforeground=FG, highlightthickness=1, bd=5)


def combo(parent, choices=(), width=12):
    field = ttk.Combobox(parent, width=width, values=choices, state="readonly", font=(FONT, -14))
    if choices:
        field.current(0)
    field.bind("<MouseWheel>", lambda _: "break")
    return field


def check(parent, name, active=False):
    var = tk.BooleanVar(value=active)
    widget = tk.Checkbutton(parent, text=name, variable=var, bg=parent["bg"], selectcolor=SURFACE,
                            fg=DIM, activeforeground=FG, activebackground=parent["bg"],
                            font=(FONT, -13), cursor="hand2", bd=0, highlightthickness=0,
                            anchor="w", padx=0, pady=2)
    widget.pack(fill="x")
    return var


def divider(parent):
    box(parent, EDGE, height=1).pack(fill="x", pady=12)


def heading(parent, text):
    widget = label(parent, text, DIM, 12, True)
    widget.pack(fill="x", pady=(0, 7))
    return widget
