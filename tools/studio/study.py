"""Create a separate editable Blender study from a rendered sample."""
import gzip
import os
from pathlib import Path
import struct
import sys

from launcher.catalog import digest
from .asset_compiler import AssetCompiler
from .project import HERE, blender_executable, run, timestamp
from .traces import PACK_SIZE, exact


class Study:
    def __init__(self, project, recording):
        self.project = project
        self.recording = recording

    @property
    def supported(self):
        pack = self.project.game.pack
        return pack is not None and (pack.root / "blender/frame_scene.py").is_file()

    def _source(self):
        data = self.recording.data
        name = data["variant"]
        if data["sha256"] != self.project.game.sha256 or not self.supported:
            raise ValueError("Selecione uma captura de um pack com suporte à exportação 3D.")
        if name == "installed":
            source = self.project.variant()
        elif isinstance(name, str) and name and name != "native":
            source = self.project.variant(name)
        else:
            raise ValueError("A captura não tem uma versão 3D associada.")
        message = "O renderizador mudou. Grave uma nova captura para usar a versão atual."
        if source.renderer.is_file() and digest(source.renderer) == data["renderer_sha256"]:
            message = "Os modelos ou shaders mudaram. Grave uma nova captura."
            try:
                if not data.get("assets_sha256") or source.fingerprint(self.project.game.pack) == data["assets_sha256"]:
                    return source
            except OSError:
                pass
        if name == "installed":
            from .release import Installer
            archived = Installer(self.project).captured_version(data)
            if archived:
                return archived
        raise ValueError(message)

    def _write_sequence(self, folder, number):
        history = self.recording.folder / "poses.gz"
        if not history.is_file():
            raise ValueError("Captura anterior ao histórico de poses. Capture a cena novamente.")
        with gzip.open(history, "rb") as stream, (folder / "input.frames").open("wb") as output:
            for row in self.recording.frames:
                if row["mode"] != "3d":
                    continue
                data = exact(stream, PACK_SIZE)
                if struct.unpack_from("<III", data) != (0x31443343, row["n"], row["room"]):
                    raise ValueError("Sequência de poses fora de sincronia.")
                output.write(data)
                if row["n"] == number:
                    return
        raise ValueError("Quadro ausente na sequência de poses.")

    def solve(self, folder, number, source):
        self._write_sequence(folder, number)
        env = {k: v for k, v in os.environ.items() if not k.startswith(("M3D_", "CT_"))}
        env.update(M3D_ASSET_ROOT=str(source.assets), STUDIO_RENDERER=str(source.renderer))
        # Only trusted source-pack tools can be executed. Captures carry
        # data and numeric frame IDs, never paths to code or scripts.
        pack = self.project.game.pack.root
        solver = pack / "tools/frame.py"
        cmd = [sys.executable, solver] if solver.is_file() else [pack / "tools/frame.cmd"]
        run(cmd, folder, env=env)

    def export(self, number, progress=print, *, actor=None, import_model=None):
        if import_model:
            import_model = Path(import_model).resolve(strict=True)
            if not actor or import_model.suffix.lower() not in (".glb", ".fbx"):
                raise ValueError("Informe o ator e o modelo .glb ou .fbx para importar.")
        row = next((s for s in self.recording.samples if s["n"] == number), None)
        if not row or row["mode"] != "3d":
            raise ValueError("Escolha uma amostra com imagem 3D.")
        blender = blender_executable()
        source = self._source()
        pack = self.project.game.pack.root
        with self.project.scratch() as temp:
            folder = Path(temp)
            if not actor:
                progress(f"Calculando a pose e a câmera do quadro {number}…")
                self.solve(folder, number, source)
            progress("Blender · montando a cena em uma cópia editável…")
            run([blender, "--background", "--factory-startup", "--offline-mode", "--disable-autoexec",
                 "--python-exit-code", "1", "--python", HERE / "blender_study.py", "--",
                 pack, source.assets / "assets", self.recording.folder, str(number), str(row["room"]),
                 *([actor] if actor else []), *([import_model] if import_model else [])],
                folder, timeout=600)
            dest = self.recording.folder / f"study-{number}-{timestamp()}.blend"
            (folder / "study.blend").rename(dest)
            return dest

    def apply(self, path, progress=print, *, save=False, actor=None):
        path = path.resolve(strict=True)
        if (path.suffix.lower() != ".blend" or path.parent != self.recording.folder.resolve()
                or path.parent.parent != self.project.captures.resolve()):
            raise ValueError("Escolha um .blend na pasta da captura deste cartucho.")
        return AssetCompiler(self.project, progress).compile(path, source=self._source(), actor=actor,
                                                            study=self, save=save)
