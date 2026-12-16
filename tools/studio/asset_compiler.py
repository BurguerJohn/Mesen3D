"""Launch Blender off-screen. Publish only validated candidates and clean actor sources."""
from pathlib import Path
import os
import shutil

from .project import Builder, HERE, blender_executable, read_json, run, timestamp, write_json
from .release import confined


def uses_atlas(folder):
    for path in (folder / "assets").glob("*.mesh"):
        with path.open("rb") as stream:
            if stream.read(4) == b"MSH4":
                return True
    return False


class AssetCompiler:
    def __init__(self, project, progress=print):
        self.project, self.progress = project, progress
        self.pack = project.game.pack

    def actor(self, name):
        rig = read_json(self.pack.root / "blender/rig.json")
        choices = {label.casefold(): label for label in rig["models"]}
        if name and name.casefold() not in choices:
            raise ValueError(f"Modelo '{name}' não encontrado em blender/rig.json.")
        return choices[name.casefold()] if name else None

    def compile(self, path, *, actor=None, save=False, source=None, study=None):
        path = Path(path).resolve(strict=True)
        if path.suffix.casefold() not in (".glb", ".fbx", ".blend"):
            raise ValueError("Use um arquivo .blend, .glb ou .fbx.")
        source = source or self.project.variant()
        actor = self.actor(actor)
        if path.suffix.lower() != ".blend" and not actor:
            raise ValueError("Escolha o modelo que receberá a nova malha.")
        with self.project.scratch() as folder:
            stage = Path(folder) / "candidate"
            self.progress("Preparando cópia dos assets…")
            shutil.copytree(source.assets / "assets", stage / "assets")
            shutil.copyfile(source.renderer, stage / "renderer.dll")
            self.progress("Blender · avaliando modificadores, juntas e cores…")
            capture = study.recording.folder.name if study else "-"
            command = [blender_executable(), "--background", "--factory-startup", "--offline-mode",
                       "--disable-autoexec", "--python-exit-code", "1", "--python", HERE / "blender_edits.py",
                       "--", self.pack.root, path, stage, capture, actor or "-", "save" if save else "test"]
            log = run(command, folder, timeout=900)
            request = Path(folder) / "legacy-frame.json"
            if request.is_file():
                if study is None:
                    raise ValueError("Abra o estudo antigo na pasta da captura para recuperar a pose.")
                number = read_json(request).get("frame")
                row = next((s for s in study.recording.samples if s["n"] == number), None)
                if not row or row["mode"] != "3d":
                    raise ValueError("O quadro original deste estudo não está disponível na captura.")
                self.progress(f"Recuperando juntas do estudo antigo no quadro {number}…")
                study.solve(Path(folder), number, source)
                log += run([*command, str(row["room"])], folder, timeout=900)
            if not save:
                builder = Builder(self.project, self.progress)
                # A first textured edit can be based on a pre-MSH4 installation.
                # Keep unrelated meshes from that exact version, including other edits.
                if uses_atlas(stage) and not uses_atlas(source.assets):
                    self.progress("Primeiro atlas UV · atualizando o renderizador de teste…")
                    log += builder.compile_edited_assets(stage)
                return builder.accept(stage, "study", log)
            edits = read_json(stage / "edits.json")
            if len(edits) != 1 or not (stage / "model.blend").is_file():
                raise ValueError("Exporte um novo estudo com apenas um modelo selecionado.")
            name = self.actor(next(iter(edits)))
            return self._save(name, stage / "model.blend", edits)

    def _save(self, actor, model, edits):
        directory = self.pack.root / "blender/models_src"
        target = confined(self.project.root, directory / f"{actor}.blend")
        if target.parent != directory or target.stem != actor:
            raise ValueError("Nome de modelo inválido.")
        if any((directory / f"{actor}.{ext}").exists() for ext in ("glb", "fbx")):
            raise ValueError(f"Já existe uma fonte GLB ou FBX para {actor}. Escolha uma única fonte.")
        # Reopen the stripped .blend in a fresh Blender, inside the mirror. An
        # error at any step must leave the previous source untouched.
        candidate = Builder(self.project, self.progress).build(model=(actor, model))
        write_json(candidate.assets / "edits.json", edits)
        directory.mkdir(parents=True, exist_ok=True)
        if target.exists():
            backup = confined(self.project.root, self.project.folder / "model-backups" / timestamp() / target.name)
            backup.parent.mkdir(parents=True)
            shutil.copyfile(target, backup)
            self.progress(f"Backup do modelo · {backup}")
        os.replace(model, target)
        self.progress(f"Modelo salvo · {target}")
        return candidate
