"""Tk views for producing comparisons, inspecting memory and working with actors."""
import os
from pathlib import Path
import tkinter as tk
from tkinter import filedialog, messagebox

from .emulator import DEBUG_VIEWS
from .widgets import (PANEL, DIM, FG, MINT, box, label, button, combo, entry,
                      heading, divider)


class ModelPicker:
    """Choose a real rig entry, including actors that have a house and a fair variant."""
    def __init__(self, parent, models):
        self.models = models
        line = box(parent)
        line.pack(fill="x", pady=(2, 8))
        self.query = tk.StringVar()
        search = entry(line, self.query, width=17)
        search.pack(side="left", padx=(0, 8))
        self.names = combo(line, models, width=28)
        self.names.pack(side="left", expand=True, fill="x")
        self.query.trace_add("write", self.filter)

    def filter(self, *_):
        needle = self.query.get().strip().casefold()
        names = [name for name in self.models if needle in name.casefold()]
        self.names["values"] = names
        self.names.set(names[0] if names else "")

    def selected(self):
        return self.names.get() or None


def choose_actor(parent, title, models):
    if not models:
        raise ValueError("Este pack ainda não tem modelos registrados em blender/rig.json.")
    window = tk.Toplevel(parent, bg=PANEL)
    window.title(title)
    window.transient(parent)
    window.resizable(False, False)
    body = box(window)
    body.pack(padx=22, pady=18)
    heading(body, "BUSCAR ATOR OU OBJETO")
    picker = ModelPicker(body, models)
    answer = []

    def accept(event=None):
        if picker.selected():
            answer.append(picker.selected())
            window.destroy()

    window.bind("<Return>", accept)
    window.bind("<Escape>", lambda _: window.destroy())
    button(body, "Usar modelo", accept, primary=True).pack(fill="x")
    window.grab_set()
    parent.wait_window(window)
    return answer[0] if answer else None


class ProductionDialog(tk.Toplevel):
    def __init__(self, studio):
        super().__init__(studio.window, bg=PANEL)
        self.studio = studio
        self.title("Produção · Mesen3D")
        self.transient(studio.window)
        self.resizable(False, False)
        self.bind("<Escape>", lambda _: self.destroy())
        self.body = body = box(self)
        body.pack(padx=24, pady=18)
        label(body, "Produção", FG, 23, True).pack(fill="x")
        label(body, studio.project.game.title, MINT, 14).pack(fill="x", pady=(1, 15))
        self.origins = {"Cena ou estado selecionado": "scene", "Destaques do pack": "highlights"}
        viewer = studio.viewer
        if viewer.recording:
            self.origins["Captura aberta"] = "capture"
        self.origin = combo(body, tuple(self.origins), width=43)
        self.origin.pack(fill="x")
        self.origin.bind("<<ComboboxSelected>>", self.update_scope)
        self.info = label(body, "", DIM, 13, wraplength=474, justify="left")
        self.info.pack(fill="x", pady=6)
        self.actions("Catálogo de poses", "poses", "Investigar WRAM", "probe")
        label(body, "Sem comandos definidos, a investigação usa movimentos de teste.",
              DIM, 13).pack(fill="x", pady=(6, 0))
        divider(body)
        heading(body, "VÍDEO COMPARATIVO   /   MP4 · 60 FPS")
        self.movie, self.ab = self.actions("SNES × 3D", "video", "Antes × depois", "ab")
        self.video_info = label(body, "", DIM, 13)
        self.video_info.pack(fill="x", pady=(6, 0))
        divider(body)
        heading(body, "MODELOS   /   BUSCAR ATOR OU OBJETO")
        models = studio.controller.models()
        self.picker = ModelPicker(body, models)
        if models and studio.project.settings.get("preview"):
            self.preview = button(body, "Prévia no shader do jogo · D3D11", lambda: self.launch("preview-actor"),
                                  primary=True)
            self.preview.pack(fill="x", pady=(0, 7))
        spin, load = self.actions("Ficha e giro 360°", "turnaround", "Importar GLB ou FBX…", "import")
        if not models:
            spin.configure(state="disabled")
        if not (models and viewer.row and viewer.row["mode"] == "3d"):
            load.configure(state="disabled")
        label(body, "Para importar em um estudo, abra um quadro 3D na janela principal.",
              DIM, 13).pack(fill="x", pady=(6, 0))
        divider(body)
        heading(body, "DIAGNÓSTICO   /   VERSÃO SELECIONADA")
        row = box(body)
        row.pack(fill="x", pady=(0, 6))
        label(row, "Visualização", DIM, 13).pack(side="left", padx=(0, 7))
        self.debug = combo(row, ("Normal", *DEBUG_VIEWS), width=14)
        self.debug.pack(side="left", fill="x", expand=True)
        button(row, "Abrir JSONL…", self.open_log, small=True).pack(side="right", padx=(8, 0))
        self.verify, self.telemetry = self.actions("Verificar cenários", "verify", "Telemetria", "telemetry")
        pack = studio.project.game.pack
        if not pack or not (pack.root / "tests/scenarios.json").is_file():
            self.verify.configure(state="disabled")
        self.update_scope()
        self.grab_set()

    def actions(self, first, key, second, other):
        bar = box(self.body)
        bar.pack(fill="x")
        bar.columnconfigure((0, 1), weight=1, uniform="pair")
        left = button(bar, first, lambda: self.launch(key), primary=True)
        right = button(bar, second, lambda: self.launch(other))
        left.grid(row=0, column=0, sticky="ew", padx=(0, 5))
        right.grid(row=0, column=1, sticky="ew", padx=(5, 0))
        return left, right

    def update_scope(self, *_):
        scope = self.origins[self.origin.get()]
        capture = scope == "capture"
        batch = scope == "highlights"
        studio = self.studio
        self.movie.configure(state="disabled" if batch else "normal")
        self.debug.configure(state="disabled" if batch or capture else "readonly")
        self.telemetry.configure(state="disabled" if batch else "normal",
                                 text="Resumo da captura" if capture else "Capturar telemetria")
        ab = studio.viewer.before if capture else studio.selected_trial()
        self.ab.configure(state="normal" if ab and not batch else "disabled")
        if capture:
            self.info.configure(text="Usa as imagens salvas. Investigar WRAM requer uma captura com --wram.")
            self.video_info.configure(text="Preserva a duração e mantém cada amostra até a próxima.")
        else:
            self.info.configure(text=f"{studio.frames.get()} quadros por cena · {studio.version.get()} · "
                                "controles da janela principal")
            hint = ("Escolha uma cena ou captura para gravar." if batch else
                    "Grava todos os quadros. Para A / B escolha uma versão de teste.")
            self.video_info.configure(text=hint)

    def open_log(self):
        path = filedialog.askopenfilename(parent=self, title="Resumo da telemetria",
                                          filetypes=[("Telemetria", "*.jsonl")])
        if path:
            self.launch("telemetry", Path(path))

    def launch(self, key, telemetry_file=None):
        studio = self.studio
        viewer = studio.viewer
        model = None
        if key == "import":
            file = filedialog.askopenfilename(parent=self, title="Importar substituto no estudo",
                                              filetypes=[("Malha 3D", "*.glb *.fbx")])
            if not file:
                return
            model = Path(file)
        try:
            job = studio.controller.production_job(
                "video" if key == "ab" else key, studio.options(), scope=self.origins[self.origin.get()],
                trial=studio.selected_trial(), inputs=studio.inputs.get(), frames=studio.frames.get(),
                recording=viewer.recording if key == "ab" else viewer.source, before=viewer.before,
                actor=self.picker.selected(), number=viewer.row["n"] if viewer.row else None,
                model=model, compare=key == "ab", telemetry_file=telemetry_file,
                debug_view=self.debug.get() if self.debug.current() > 0 else "", stride=studio.stride.get())
        except (ValueError, OSError, ImportError) as exc:
            messagebox.showerror("Produção", str(exc), parent=self)
            return

        def ready(path):
            if key == "verify":
                studio.status.set(path.description)
                os.startfile(path.folder / "index.html")
                return
            if key == "telemetry":
                if isinstance(path, tuple):
                    path, folder = path
                    studio.load_history(folder)
                    studio.select_capture()
                show_summary(studio.window, path)
                return
            studio.status.set(f"Concluído · {path.name} · {path.parent.name}")
            if key == "probe":
                studio.load_history()
            os.startfile(path if path.suffix in (".html", ".png") else path.parent)

        self.destroy()
        studio.start(job, ready)


def show_summary(parent, text):
    from tkinter.scrolledtext import ScrolledText
    window = tk.Toplevel(parent, bg=PANEL)
    window.title("Telemetria · Mesen3D")
    window.transient(parent)
    window.bind("<Escape>", lambda _: window.destroy())
    body = box(window)
    body.pack(fill="both", expand=True, padx=18, pady=16)
    label(body, "Telemetria", MINT, 20, True).pack(fill="x", pady=(0, 10))
    field = ScrolledText(body, width=88, height=19, bg=PANEL, fg=FG, relief="flat", wrap="word",
                         font=("Consolas", -14), spacing3=7)
    field.pack(fill="both", expand=True)
    field.insert("1.0", text)
    field.configure(state="disabled")
