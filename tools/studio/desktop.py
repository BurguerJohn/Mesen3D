"""Tk event handlers and presentation of controller results."""
import os
from pathlib import Path
from queue import Empty
import sys
import tkinter as tk
from tkinter import filedialog, messagebox, simpledialog
import zipfile

from .asset_compiler import AssetCompiler
from .audit import Audit, AuditIndex, AuditPreview
from .controller import StudioController
from .gallery import SceneGallery
from .panels import Panels
from .project import Builder, read_json, run, timestamp
from .recording import DIRECTIONS, Recording
from .release import Installer
from .review import LABELS
from .study import Study
from .traces import state_preview
from .viewer import MODE_COLOR
from .widgets import MINT


class Studio(Panels):
    def __init__(self, window, root):
        self.window, self.root = window, root
        self.controller = StudioController(root)
        self.layout(window, root)

    @property
    def project(self):
        return self.controller.project

    @property
    def scene(self):
        return self.controller.scene

    @property
    def source(self):
        return self.controller.source

    @property
    def worker(self):
        return self.controller.worker

    def key(self, event, step):
        if event.widget.winfo_class() in ("Entry", "TCombobox", "Button", "Checkbutton"):
            return
        if step:
            self.viewer.step(step)
        else:
            self.viewer.toggle()
        return "break"

    def close(self):
        if self.controller.live and self.controller.live.active():
            self.status.set("Feche o Mesen de desenvolvimento antes de sair.")
            return
        if self.worker:
            self.status.set("Aguarde a tarefa em andamento ou feche o Mesen para sair.")
            return
        self.viewer.stop()
        self.window.destroy()

    def state_buttons(self):
        enabled = self.project is not None and not self.worker
        self.gallery_button.configure(state="normal" if self.project and self.project.scenes else "disabled")
        for btn in self.busy_buttons:
            btn.configure(state="normal" if enabled else "disabled")
        enhanced = enabled and self.project.game.enhanced
        if not enhanced:
            for btn in (self.build_button, self.edit_button, self.save_model, self.play_3d):
                btn.configure(state="disabled")
        elif not (self.project.game.pack.root / "blender/frame_scene.py").is_file():
            self.edit_button.configure(state="disabled")
            self.save_model.configure(state="disabled")
        trial = self.version.current() > 0
        self.install_button.configure(state="normal" if enhanced and trial else "disabled")
        backup = enhanced and next(Installer(self.project).history(), None)
        self.undo_button.configure(state="normal" if backup else "disabled")
        self.play_3d.configure(text="Testar 3D" if trial else "Jogar 3D")
        if not enhanced or len(self.version["values"]) < 2:
            self.compare_button.configure(state="disabled")
        if trial:
            self.status.set("Versão de teste selecionada. O botão Testar 3D abre uma sessão isolada.")

    def reload(self):
        if self.worker:
            return
        index = self.controller.reload()
        self.games["values"] = [p.game.title for p in self.controller.projects]
        if index is None:
            self.games.set("Nenhuma ROM encontrada")
            self.scenes.delete(0, "end")
            self.viewer.load()
            self.status.set("Coloque um arquivo .sfc ou .smc na pasta roms/ e pressione F5.")
            self.state_buttons()
            return
        self.games.current(index)
        self.display_project()

    def select_game(self, preferred=None):
        self.controller.select(self.games.current(), preferred)
        self.display_project()

    def display_project(self):
        game = self.project.game
        self.tag.configure(text=game.id if game.pack else "SNES")
        self.camera_field["values"] = self.project.cameras
        self.camera_field.current(0)
        self.search.set("")
        self.build_choice["values"] = ["Código e shaders"] + [
            "Blender · " + task["label"] for task in self.project.targets.values()]
        self.build_choice.current(0)
        self.versions()
        self.load_scene()
        self.state_buttons()

    def versions(self, select_test=False):
        versions = self.controller.versions()
        self.version["values"] = versions
        self.version.current(int(select_test and len(versions) > 1))

    def selected_trial(self):
        return self.controller.trial(self.version.current())

    def install(self, rollback=False):
        project = self.project
        installer = Installer(project)
        if rollback:
            backups = list(installer.history())
            if not backups:
                return
            identifier = simpledialog.askstring("Restaurar backup", "ID do backup\n" + "\n".join(backups[:6]),
                                                initialvalue=backups[0], parent=self.window)
        else:
            identifier = self.selected_trial()
        if not identifier or not messagebox.askyesno(
                "Restaurar" if rollback else "Promover",
                f"{project.game.title}\n{identifier}\n\nTrocar a DLL e os assets instalados? "
                "O Estúdio fará um backup antes da troca.", parent=self.window):
            return

        def ready(backup):
            if project is self.project:
                self.versions()
                self.state_buttons()
            self.status.set(f"Instalação concluída · backup {backup.name}")

        self.start(lambda progress: Installer(project, progress).install(identifier, rollback=rollback), ready)

    def filter_scenes(self):
        if not self.project:
            return
        self.scenes.delete(0, "end")
        self.scene_ids = []
        for key, name in self.project.scene_choices(self.search.get(), include_boot=True):
            self.scene_ids.append(key)
            self.scenes.insert("end", "  " + name)
            if key == self.scene and not self.controller.external:
                index = len(self.scene_ids)-1
                self.scenes.selection_set(index)
                self.scenes.see(index)
        self.count.configure(text=f"CENAS   /   {len(self.project.scenes)}")

    def open_gallery(self):
        if not self.project or not self.project.scenes:
            return

        def choose(key):
            self.controller.choose(key)
            self.search.set("")
            self.load_scene()
        verify = self.audit if not self.worker and self.project.game.enhanced else None
        return SceneGallery(self.window, self.project, self.scene, self.search.get(), choose, verify)

    def audit(self, keys):
        project, trial = self.project, self.selected_trial()
        self.controller.audit_cancel.clear()
        self.cancel_button.pack(side="right", padx=12)

        def run_audit(progress):
            return Audit(project, progress).run(keys, trial=trial, cancelled=self.controller.audit_cancel.is_set, extend_dark=True)

        def complete(report):
            if report:
                if self.project is project:
                    self.controller.reports = AuditIndex(project)
                self.status.set(report.description)
                os.startfile(report.folder / "index.html")
            else:
                self.status.set("Verificação cancelada. Relatórios anteriores preservados.")
        self.start(run_audit, complete)

    def pick_scene(self, event=None):
        selected = self.scenes.curselection()
        if not selected or not self.project:
            return
        self.controller.choose(self.scene_ids[selected[0]])
        self.load_scene()

    def open_state(self):
        if not self.project or self.worker:
            return
        initial = self.project.player.folder / "data" / self.project.game.sha256 / "SaveStates"
        if not initial.is_dir():
            initial = self.root / "work"
        name = filedialog.askopenfilename(parent=self.window, title="Estado do cartucho selecionado",
                                          initialdir=initial, filetypes=[("Estados do Mesen", "*.mss")])
        if name:
            self.use_state(Path(name))

    def use_state(self, path):
        self.controller.choose(state=path)
        self.scenes.selection_clear(0, "end")
        self.load_scene()
        self.status.set("Estado externo. Confira a miniatura e o cartucho antes de jogar.")

    def load_scene(self):
        pack = self.project.game.pack
        self.caption.configure(text=self.scene or (self.source.stem[:22] if self.source else "Início da ROM"))
        replay = pack and self.scene in pack.replays
        self.keys.configure(state="disabled" if replay else "normal")
        self.inputs.set("")
        self.load_history()
        self.select_capture()

    def load_history(self, selected=None):
        names, index = self.controller.captures(selected)
        self.recent["values"] = names
        self.recent.current(index)

    def select_capture(self):
        path = self.controller.history[self.recent.current()]
        if isinstance(path, AuditPreview):
            self.frames.set(str(path.duration))
            self.stride.set(str(path.stride))
            self.camera_field.current(0)
            self.inputs.set("")
            self.light.set(False)
            self.no_blur.set(False)
            self.viewer.load(preview=path.image(), preview_label=path.label)
            self.status.set("Prévia da versão instalada  ·  Capture para inspecionar a pose e exportar o modelo.")
            return
        if path is None:
            image = None
            try:
                if self.source:
                    image = state_preview(self.source)
            except (OSError, ValueError, zipfile.BadZipFile, KeyError) as exc:
                self.status.set(f"Miniatura indisponível · {exc}")
            else:
                self.status.set("Pronto  ·  Ctrl + Enter captura a cena selecionada.")
            self.viewer.load(preview=image)
            return
        rec, before, note = self.controller.recording(path)
        self.frames.set(str(len(rec.frames)))
        self.stride.set(str(rec.data["stride"]))
        self.camera.set(str(rec.data["camera"]))
        self.inputs.set(rec.data["inputs"])
        self.no_blur.set(rec.data["no_blur"])
        self.light.set(rec.data["light"])
        self.viewer.load(recording=rec, before=before)
        self.status.set(note)

    def open_folder(self):
        if not self.project:
            return
        path = self.viewer.source.folder if self.viewer.source else self.project.folder
        path.mkdir(parents=True, exist_ok=True)
        os.startfile(path)

    def changed(self, viewer):
        row = viewer.row
        study = (self.project and row and row["mode"] == "3d"
                 and Study(self.project, viewer.source).supported
                 and (viewer.source.folder / "poses.gz").is_file())
        self.rest_button.configure(state="normal" if study and not viewer.objects else "disabled")
        self.export_button.configure(text="Exportar sprites" if viewer.objects else "Exportar .blend",
                                     state="normal" if viewer.objects or study else "disabled")
        if row is None:
            self.frame_heading.configure(text="INSPEÇÃO")
            self.frame_text.configure(text="Prévia", fg=MINT)
            self.show_info("Capture para ver o modo gráfico, a pose e as peças de cada sprite.")
            return
        self.frame_heading.configure(text=f"QUADRO   /   {row['n']}")
        size = row.get("size", [0, 0])
        dims = f"   {size[0]} × {size[1]}" if size[0] else ""
        self.frame_text.configure(text=LABELS[row["mode"]] + dims, fg=MODE_COLOR[row["mode"]])
        lines = []
        if viewer.objects:
            objects = viewer.objects
            lines.append(f"{len(objects.visible)} objetos visíveis")
            if viewer.selected:
                slots = [str(s.slot) for s in viewer.selected]
                lines.append(f"{len(slots)} selecionados")
                lines.append("OBJ   " + ", ".join(slots[:8]) + ("…" if len(slots) > 8 else ""))
                tiles = sum(s.width*s.height//64 for s in viewer.selected)
                lines.append(f"{tiles} peças de 8 × 8")
                lines.append("Paleta   " + ", ".join(str(i) for i in sorted({s.palette for s in viewer.selected})))
            else:
                lines += ["", "Clique em uma peça para agrupar. Sem seleção, a exportação inclui todos os objetos."]
        else:
            if "us" in row:
                lines.append(f"Sala {row['room']}   ·   {row['us']/1000:.2f} ms no render")
            if "hero" in row:
                h = row["hero"]
                direction = DIRECTIONS[h["direction"]]
                lines.append(f"Herói  {direction}   ({h['x']}, {h['y']})")
            lines.extend(f"{name}     {value}" for name, value in row.get("fields", {}).items())
            if row["mode"] == "native":
                lines.append("Sem chamada ao renderizador 3D.")
            if row["mode"] == "declined":
                lines.append("O renderizador devolveu a imagem ao SNES.")
        self.show_info("\n".join(lines))

    def actor_name(self, title):
        from .production import choose_actor
        return choose_actor(self.window, title, self.controller.models())

    def export(self, rest=False):
        viewer = self.viewer
        if self.worker or not viewer.recording:
            return
        if not viewer.objects:
            study = Study(self.project, viewer.source)
            number = viewer.row["n"]
            def ready(path):
                self.status.set(f"Estudo editável salvo  ·  {path.name}")
                os.startfile(path.parent)
            actor = self.actor_name("Pose de repouso") if rest else None
            if not rest or actor:
                self.start(lambda progress: study.export(number, progress, actor=actor), ready)
            return
        folder = viewer.recording.folder / f"sprites-{viewer.row['n']}-{timestamp()}"
        viewer.objects.export(folder, viewer.selected or None)
        self.status.set(f"Sprites gravados em {folder.name}")
        os.startfile(folder)

    def options(self, original=False):
        return self.controller.options(self.camera.get(), self.light.get(), self.no_blur.get(), original)

    def capture(self, compare=False):
        if not self.project or self.worker:
            return
        scene_key = self.controller.key
        job = self.controller.capture_job(self.options(), self.frames.get(), self.stride.get(), self.inputs.get(),
                                          self.selected_trial(), compare)

        def complete(rec):
            if scene_key == self.controller.key:
                self.load_history(rec.folder)
                self.select_capture()
            else:
                self.status.set(f"Captura salva  ·  {rec.folder.name}")
        self.start(job, complete)

    def build(self):
        project = self.project
        target = [None, *project.targets][self.build_choice.current()]

        def complete(variant):
            if self.project is project:
                self.versions(select_test=True)
                self.state_buttons()
            self.status.set(f"Compilação pronta  ·  {variant.name}  ·  Use A / B para comparar com a instalada.")
        self.start(self.controller.with_reload(lambda progress: Builder(project, progress).build(target)), complete)

    def apply_edit(self, save=False):
        project = self.project
        initial = self.viewer.source.folder if self.viewer.source else project.captures
        chosen = filedialog.askopenfilename(parent=self.window, title="Modelo ou estudo editado",
                                           initialdir=initial, filetypes=[("Modelo 3D", "*.blend *.glb *.fbx")])
        if not chosen:
            return
        path = Path(chosen).resolve()
        study = None
        if path.suffix.lower() == ".blend" and path.parent.parent == project.captures.resolve():
            study = Study(project, Recording(path.parent))
        actor = None
        if save or not study:
            actor = self.actor_name("Salvar modelo no pack" if save else "Modelo de destino")
            if not actor:
                return

        def compile_model(progress):
            if study:
                return study.apply(path, progress, save=save, actor=actor)
            return AssetCompiler(project, progress).compile(path, actor=actor, save=save)

        def ready(variant):
            if self.project is project:
                self.versions(select_test=True)
                self.state_buttons()
            count = sum(read_json(variant.assets / "edits.json").values())
            note = f"Fonte salva · {actor}.blend" if save else "Versão de teste"
            self.status.set(f"{note} · {count} vértices compilados · Use A / B ou Testar 3D.")
        self.start(self.controller.with_reload(compile_model), ready)

    def play(self, original):
        trial = not original and self.selected_trial()
        options = self.options(original)
        if trial and self.dev_reload.get():
            self.start(self.controller.developer_job(options, trial), self.live_ready)
        else:
            job = self.controller.play_job(options, trial)
            self.start(job, lambda _: self.status.set("Sessão encerrada."))

    def live_ready(self, session):
        self.controller.live = session
        if session.has_watcher:
            self.status.set("Recarga ativa · Teste uma edição ou recompile para atualizar o Mesen aberto.")
        else:
            self.status.set("Recarga não detectada nesta DLL. Para atualizar ao vivo, abra um teste de Código e shaders.")
        self.window.after(500, self.check_live, session)

    def open_log(self):
        session = self.controller.live
        if session and session.log.is_file():
            os.startfile(session.log)

    def check_live(self, session):
        if session.active():
            if not self.worker:
                message = session.feedback()
                if message:
                    self.session_log.pack(side="right", padx=12)
                    self.status.set(f"{session.project.game.id} · {message}")
            self.window.after(500, self.check_live, session)
            return
        session.finish()
        if self.controller.live is session:
            self.controller.live = None
            self.session_log.pack_forget()
            self.status.set("Sessão de desenvolvimento encerrada.")

    def production(self):
        if self.worker or not self.project:
            return
        from .production import ProductionDialog
        self.viewer.stop()
        return ProductionDialog(self)

    def diagnose(self):
        def diagnose(progress):
            progress("Conferindo ROMs, player e arquivos dos packs…")
            return run([sys.executable, "-m", "tools.studio", "doctor"], self.root,
                       env=dict(os.environ, PYTHONUTF8="1"))
        self.start(diagnose, lambda result: messagebox.showinfo("Diagnóstico", result, parent=self.window))

    def start(self, job, callback):
        if not self.controller.start(job):
            return
        self.viewer.stop()
        self.status.set("Preparando…")
        self.state_buttons()
        self.progress.configure(mode="indeterminate")
        self.progress.start(16)
        self.window.after(70, self.poll, callback)

    def poll(self, callback):
        while True:
            try:
                kind, data = self.controller.event()
            except Empty:
                self.window.after(70, self.poll, callback)
                return
            if kind == "status":
                self.status.set(data)
                continue
            self.cancel_button.pack_forget()
            self.progress.stop()
            self.progress.configure(mode="determinate", value=0)
            self.state_buttons()
            self.status.set("Pronto")
            if kind == "error":
                self.error(data)
            else:
                callback(data)
            return

    def error(self, exc):
        self.status.set("Não foi possível concluir a tarefa.")
        messagebox.showerror("Estúdio Mesen3D", str(exc), parent=self.window)


def main(root):
    window = tk.Tk()
    studio = Studio(window, root)
    window.report_callback_exception = lambda kind, error, tb: studio.error(error)
    window.mainloop()
    return 0
