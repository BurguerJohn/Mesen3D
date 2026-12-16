"""Project state and jobs. This module has no dependency on a Tk event loop."""
from pathlib import Path
from queue import Queue
import threading

from launcher.catalog import Library
from launcher.runtime import LaunchOptions
from .audit import AuditIndex
from .emulator import Console, Take
from .project import Project, read_json
from .recording import Capture, CaptureHistory, Recording
from .review import Comparison, comparison_summary
from .traces import state_preview


class StudioController:
    def __init__(self, root):
        self.root = root
        self.projects = []
        self.project = self.scene = self.external = self.reports = None
        self.trials = []
        self.history = []
        self.worker = None
        self.live = None
        self.messages = Queue()
        self.audit_cancel = threading.Event()

    @property
    def key(self):
        return self.project, self.scene, self.external

    @property
    def source(self):
        if self.scene:
            return self.project.game.pack.scene_path(self.scene)
        return self.external

    def reload(self):
        old = self.project.game.path if self.project else None
        self.projects = [Project(self.root, game) for game in Library(self.root).games()]
        if not self.projects:
            self.project = self.scene = self.external = self.reports = None
            self.history = []
            self.trials = []
            return None
        index = next((i for i, p in enumerate(self.projects) if p.game.path == old), None)
        preferred = self.scene
        if index is None:
            recent = [project.latest_scene() for project in self.projects]
            index = max(range(len(recent)), key=lambda i: recent[i][0])
            preferred = recent[index][1]
        self.select(index, preferred)
        return index

    def select(self, index, preferred=None):
        self.project = self.projects[index]
        self.reports = AuditIndex(self.project)
        choices = self.project.scenes
        self.choose(preferred if preferred in choices else next(iter(choices), None))
        self.versions()

    def choose(self, scene=None, *, state=None):
        if state is not None:
            if scene is not None:
                raise ValueError("Escolha a cena ou o arquivo de estado.")
            state_preview(state)
        if scene is not None and scene not in self.project.scenes:
            raise ValueError("Cena indisponível neste pack.")
        self.scene, self.external = scene, state

    @staticmethod
    def short_date(stamp):
        return f"{stamp[6:8]}/{stamp[4:6]}  {stamp[9:11]}:{stamp[11:13]}:{stamp[13:15]}"

    def versions(self):
        versions = ["Instalada" if self.project.game.enhanced else "SNES original"]
        self.trials = list(self.project.trials())
        for test in self.trials:
            kind = {"": "Código", "study": "Edição"}.get(test.target, test.target.capitalize())
            versions.append(kind + "  ·  " + self.short_date(test.name))
        return versions

    def trial(self, index):
        if index > len(self.trials):
            raise ValueError("Atualize a lista de versões de teste.")
        return self.trials[index - 1].name if index > 0 else False

    def captures(self, selected=None):
        name = self.scene or ("state" if self.external else "boot")
        self.history = [None]
        names = ["Miniatura do estado" if self.source else "Início da ROM"]
        for rec in CaptureHistory(self.project).matches(name, self.source):
            kind = {"installed": "Instalada", "native": "SNES"}.get(rec.data["variant"], "Teste")
            if (rec.folder / "comparison.json").exists():
                kind = "A/B"
            names.append(self.short_date(rec.data["date"]) + "  ·  " + kind)
            self.history.append(rec.folder)
        preview = self.reports.preview(self.scene, self.source)
        if preview:
            self.history.append(preview)
            names.append(preview.label)
        index = self.history.index(selected) if selected and selected in self.history else min(1, len(self.history)-1)
        return names, index

    def recording(self, path):
        rec = Recording(path)
        comparison = path / "comparison.json"
        before = None
        note = rec.description
        if comparison.is_file():
            data = read_json(comparison)
            previous = next((p for p in self.history if isinstance(p, Path) and p.name == data["before"]), None)
            if previous:
                before = Recording(previous)
                Comparison(before, rec)
                note += "  ·  A/B  " + comparison_summary(data)
        return rec, before, note

    def options(self, camera="0", light=False, no_blur=False, original=False):
        if str(camera) not in {str(i) for i in self.project.cameras}:
            raise ValueError("Câmera indisponível para este jogo.")
        return LaunchOptions(scene=self.scene, state=self.external, camera=int(camera),
                             light=light, no_blur=no_blur, original=original)

    def capture_job(self, options, frames, stride, inputs, trial, compare=False, **features):
        project = self.project
        try:
            frames, stride = int(frames), int(stride)
        except ValueError as exc:
            raise ValueError("Preencha Quadros e Intervalo com números inteiros.") from exc
        take = Take(options, frames, stride, inputs, **features)

        def job(progress):
            runner = Capture(project, progress)
            if compare:
                return runner.compare(take, trial)[1]
            return runner.record(take, trial)
        return job

    def models(self):
        if not self.project or not self.project.game.pack:
            return []
        path = self.project.game.pack.root / "blender/rig.json"
        if not path.is_file():
            return []
        config = read_json(path)
        default = config.get("default")
        return sorted(config["models"], key=lambda name: (name != default, name.casefold()))

    def production_job(self, task, options, *, scope="scene", trial=False, frames=90, inputs="",
                       recording=None, before=None, actor=None, number=None, model=None, compare=False,
                       debug_view="", stride=6, telemetry_file=None):
        """Resolve the selection now. The background job never reads mutable widgets."""
        project = self.project
        if task == "verify":
            from .verify import Verifier
            return lambda progress: Verifier(project, progress).run(trial)
        if task == "telemetry":
            from .telemetry import TelemetryReport
            if telemetry_file:
                return lambda progress: TelemetryReport.read(telemetry_file).text()
            if scope == "capture" and recording:
                return lambda progress: TelemetryReport.read(recording.folder).text()
            if scope != "scene":
                raise ValueError("Escolha uma cena, um estado ou uma captura para ler a telemetria.")
            job = self.capture_job(options, frames, stride, inputs, trial,
                                   telemetry=True, debug_view=debug_view)

            def summarize(progress):
                rec = job(progress)
                return TelemetryReport.read(rec.folder).text(), rec.folder
            return summarize
        if task in ("turnaround", "preview-actor", "import"):
            if actor not in self.models():
                raise ValueError("Selecione um ator ou objeto do pack.")
            if task == "preview-actor":
                from .preview import ActorPreview
                source = recording.folder if scope == "capture" and recording else None
                return lambda progress: ActorPreview(project, progress).render(actor, trial=trial, capture=source)
            if task == "turnaround":
                from .turnaround import Turnaround
                return lambda progress: Turnaround(project, progress).render(actor, trial=trial)
            if not recording or number is None or not model:
                raise ValueError("Selecione um quadro 3D e um modelo GLB ou FBX.")
            from .study import Study
            study = Study(project, recording)
            return lambda progress: study.export(number, progress, actor=actor, import_model=model)
        params = {}
        if scope == "capture":
            if not recording:
                raise ValueError("Selecione uma captura no histórico da cena.")
            params["captures"] = [recording]
        elif scope == "scene":
            if options.scene:
                params["scenes"] = [options.scene]
            elif options.state:
                params["states"] = [options.state]
            elif task != "video":
                raise ValueError("Selecione um estado, uma cena ou uma captura.")
        elif scope != "highlights":
            raise ValueError("Origem indisponível.")
        if task == "video":
            from .video import VideoExporter
            if scope == "highlights":
                raise ValueError("Escolha uma única cena ou captura para gravar o vídeo.")
            if scope == "capture":
                if compare and not before:
                    raise ValueError("Selecione o resultado de uma comparação A / B no histórico.")
                return lambda progress: VideoExporter(project, progress).export(recording, before if compare else None)
            if compare and not trial:
                raise ValueError("Escolha a versão de teste para o vídeo A / B.")
            return lambda progress: VideoExporter(project, progress).record(
                options, int(frames), inputs, trial=trial, ab=compare)
        if task == "poses":
            from .poses import PoseCatalog
            return lambda progress: PoseCatalog(project, progress).run(
                inputs=inputs, trial=trial, frames=int(frames), **params)
        if task == "probe":
            from .probe_report import MemoryExplorer
            return lambda progress: MemoryExplorer(project, progress).run(
                inputs=inputs or None, frames=int(frames), **params)
        raise ValueError("Ferramenta de produção desconhecida.")

    def play_job(self, options, trial):
        project = self.project

        def launch(progress):
            if trial:
                with project.scratch() as tmp:
                    Console(project, Path(tmp) / "player", progress).play_trial(options, trial)
            else:
                progress("Mesen aberto  ·  Feche o emulador para iniciar outra sessão.")
                code = project.player.run(project.session(options))
                if code:
                    raise RuntimeError(f"O Mesen terminou com o código {code}.")
        return launch

    def with_reload(self, job):
        project = self.project

        def build(progress):
            result = job(progress)
            session = self.live
            if session and session.active() and session.project.game.id == project.game.id:
                progress("Atualizando malhas e shaders da sessão de desenvolvimento…")
                session.sync(result)
            return result
        return build

    def developer_job(self, options, trial):
        from .live import LiveSession
        if not trial:
            raise ValueError("Escolha uma versão de teste para ativar a recarga.")
        if self.live and self.live.active():
            raise ValueError("Já existe uma sessão com recarga automática.")
        session = LiveSession(self.project)
        return lambda progress: session.start(options, trial, progress)

    def start(self, job):
        if self.worker:
            return False

        def work():
            try:
                result = job(lambda note: self.messages.put(("status", note)))
            except Exception as error:
                self.messages.put(("error", error))
            else:
                self.messages.put(("done", result))

        self.worker = threading.Thread(target=work, name="studio-worker")
        self.worker.start()
        return True

    def event(self):
        kind, data = self.messages.get_nowait()
        if kind in ("done", "error"):
            self.worker = None
        return kind, data
