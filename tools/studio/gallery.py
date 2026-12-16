"""Paged contact sheet of local Mesen thumbnails. No game launch or file writes."""
import os
import tkinter as tk
from zipfile import BadZipFile

from PIL import Image, ImageTk

from .audit import AuditIndex
from .recording import CaptureHistory
from .review import thumbnail
from .traces import state_preview
from .widgets import BG, DIM, FG, MINT, PANEL, SOFT, SURFACE, FONT, box, button, check, entry, label


class SceneGallery:
    columns = 4

    def __init__(self, parent, project, current, query, choose, verify=None):
        self.project, self.current, self.choose = project, current, choose
        self.window = dialog = tk.Toplevel(parent, bg=BG)
        dialog.title("Galeria de cenas  ·  Mesen3D")
        dialog.transient(parent)
        dialog.resizable(False, False)
        self.size = (256, 224) if dialog.winfo_screenwidth() >= 1200 else (208, 182)
        self.rows = 3 if dialog.winfo_screenheight() >= 3*self.size[1]+355 else 2
        self.limit = self.columns * self.rows
        self.history = CaptureHistory(project)
        self.reports = AuditIndex(project)
        self.verify = verify
        self.page = 0
        self.cards = []
        top = box(dialog)
        top.pack(fill="x")
        group = box(top)
        group.pack(side="left", padx=16, pady=10)
        label(group, "Galeria de cenas", FG, 19, True).pack(fill="x")
        label(group, project.game.title, DIM, 13).pack(fill="x")
        self.query = tk.StringVar(master=dialog, value=query)
        search = entry(top, self.query, width=22)
        search.pack(side="right", padx=(8, 16))
        label(top, "Buscar", DIM, 13).pack(side="right")
        options = box(top)
        options.pack(side="right", padx=18)
        self.captured = check(options, "Preferir capturas 3D", active=True)
        self.grid = box(dialog, BG)
        self.grid.pack(padx=10, pady=8)
        for i in range(self.limit):
            cell = box(self.grid, BG, width=self.size[0]+6, height=self.size[1]+36)
            cell.grid(row=i//self.columns, column=i%self.columns, padx=5, pady=5)
            cell.pack_propagate(False)
            card = tk.Button(cell, compound="top", font=(FONT, -14, "bold"), relief="flat", bd=0,
                             cursor="hand2", bg=PANEL, activebackground=SURFACE, activeforeground=MINT,
                             highlightthickness=0, padx=0, pady=0, command=lambda i=i: self.pick(i))
            self.cards.append(card)
        footer = box(dialog)
        footer.pack(fill="x")
        self.count = label(footer, "", DIM, 14)
        self.count.pack(side="left", padx=16, pady=12)
        self.next = button(footer, "Próxima  ›", lambda: self.turn(1), small=True)
        self.next.pack(side="right", padx=(4, 16))
        self.previous = button(footer, "‹  Anterior", lambda: self.turn(-1), small=True)
        self.previous.pack(side="right", padx=4)
        label(footer, "Rodinha muda de página", SOFT, 13).pack(side="right", padx=12)
        self.verify_button = button(footer, "Verificar lista", self.run_audit, small=True)
        if self.verify:
            self.verify_button.pack(side="left", padx=(10, 6))
        if self.reports.latest:
            button(footer, "Último relatório", lambda: os.startfile(self.reports.latest),
                   small=True).pack(side="left")
        self.search(current)
        self.query.trace_add("write", lambda *_: self.search())
        self.captured.trace_add("write", lambda *_: self.show())
        dialog.bind("<MouseWheel>", lambda e: self.turn(-1 if e.delta > 0 else 1))
        dialog.bind("<Prior>", lambda _: self.turn(-1))
        dialog.bind("<Next>", lambda _: self.turn(1))
        dialog.bind("<Escape>", lambda _: dialog.destroy())
        search.bind("<Return>", lambda _: self.pick(0))
        if parent.winfo_viewable():
            dialog.grab_set()
            search.focus_set()
            search.selection_range(0, "end")

    def search(self, selected=None):
        self.matches = list(self.project.scene_choices(self.query.get()))
        self.pages = max(1, (len(self.matches) + self.limit - 1) // self.limit)
        index = next((i for i, (key, _) in enumerate(self.matches) if key == selected), 0)
        self.page = index // self.limit
        self.show()

    def turn(self, delta):
        if 0 <= self.page + delta < self.pages:
            self.page += delta
            self.show()

    def preview(self, key, path):
        original = state_preview(path)
        dark = original.convert("L").resize((1, 1)).getpixel((0, 0)) < 12
        if self.captured.get() or dark:
            for rec in self.history.matches(key, path):
                row = rec.samples[rec.preview_index]
                use_3d = self.captured.get() and row["mode"] == "3d"
                if use_3d or dark:
                    try:
                        return rec.image(row, native=not use_3d), use_3d
                    except OSError:
                        continue
        if self.captured.get():
            preview = self.reports.preview(key, path)
            if preview:
                return preview.image(), True
        return original, False

    def show(self):
        self.previous.configure(state="normal" if self.page else "disabled")
        self.next.configure(state="normal" if self.page + 1 < self.pages else "disabled")
        start = self.page * self.limit
        self.visible = self.matches[start:start+self.limit]
        self.count.configure(text=f"{len(self.matches)} cenas    ·    Página {self.page+1} de {self.pages}"
                             if self.matches else "Nenhuma cena encontrada. Tente outro nome.")
        self.verify_button.configure(text=f"Verificar lista ({len(self.matches)})",
                                     state="normal" if self.matches else "disabled")
        # Decode only the current page. Buttons hold exactly one PhotoImage each.
        for i, card in enumerate(self.cards):
            if i >= len(self.visible):
                card.pack_forget()
                card.photo = None
                continue
            key, name = self.visible[i]
            path = self.project.game.pack.scene_path(key)
            try:
                preview, enhanced = self.preview(key, path)
                image = thumbnail(preview, self.size)
                if enhanced:
                    name = "3D   /   " + name
            except (OSError, KeyError, ValueError, BadZipFile):
                image = Image.new("RGB", self.size, SURFACE)
                name = key + "  ·  sem prévia"
            card.photo = ImageTk.PhotoImage(image, master=self.window)
            card.configure(image=card.photo, text=name, fg=MINT if key == self.current else FG,
                           bg=SURFACE if key == self.current else PANEL)
            card.pack(fill="both", expand=True)

    def pick(self, index):
        if index < len(self.visible):
            key, _ = self.visible[index]
            self.window.destroy()
            self.choose(key)

    def run_audit(self):
        self.window.destroy()
        self.verify([key for key, _ in self.matches])
