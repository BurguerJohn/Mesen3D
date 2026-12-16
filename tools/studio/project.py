"""Resolve a cartridge, its private workspace and safe development builds."""
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import unicodedata
from dataclasses import dataclass
from datetime import datetime
from pathlib import Path

from launcher.catalog import Cartridge, SCENE_ID, digest
from launcher.runtime import LaunchOptions, Player, Session, require_file

HERE = Path(__file__).resolve().parent


def timestamp():
    return datetime.now().strftime("%Y%m%d-%H%M%S-%f")


def read_json(path):
    return json.loads(path.read_text(encoding="utf-8"))


def write_json(path, data):
    path.write_text(json.dumps(data, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")


def run(command, cwd, *, env=None, timeout=300, report=None):
    """Keep the console player and all developer builds out of the foreground."""
    result = subprocess.run([str(arg) for arg in command], cwd=cwd, env=env,
                            stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                            creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0), timeout=timeout)
    text = result.stdout.decode("utf-8", errors="replace")
    if report:
        report.write_text(text, encoding="utf-8")
    if result.returncode:
        # Blender prints a full stack trace, then the validation error, then
        # shutdown messages. Surface the actionable message in the GUI.
        if Path(command[0]).stem.lower() == "blender":
            errors = re.findall(r"^ValueError: (.+)$", text, re.MULTILINE)
            if errors:
                raise ValueError(errors[-1].strip())
        raise RuntimeError(f"{Path(command[0]).name} ({result.returncode})\n{text[-2400:]}")
    return text


def blender_executable():
    configured = os.environ.get("BLENDER_EXE") or shutil.which("blender")
    if configured:
        return require_file(Path(configured), "Blender")
    folder = Path(os.environ.get("ProgramFiles", "C:/Program Files")) / "Blender Foundation"
    versions = list(folder.glob("Blender */blender.exe"))
    if not versions:
        raise ValueError("Blender não encontrado. Defina BLENDER_EXE com o caminho do blender.exe.")
    return max(versions, key=lambda p: tuple(map(int, re.findall(r"\d+", p.parent.name))))


@dataclass(frozen=True)
class Variant:
    name: str
    assets: Path
    renderer: Path
    target: str = ""

    def fingerprint(self, pack):
        """An asset-only change can invalidate a pose without changing the DLL."""
        h = hashlib.sha256()
        for name in sorted(pack.assets):
            h.update(name.encode("ascii") + b"\0")
            h.update(bytes.fromhex(digest(self.assets / "assets" / name)))
        return h.hexdigest()


class Project:
    def __init__(self, root, game: Cartridge):
        self.root = root
        self.game = game
        self.player = Player(root)
        self.folder = root / "work" / game.id / "studio"
        self.builds = self.folder / "builds"
        self.captures = self.folder / "captures"
        self.audits = self.folder / "audits"
        self.settings = {}
        if game.pack:
            file = game.pack.root / "studio.json"
            if file.is_file():
                self.settings = read_json(file)

    @property
    def scenes(self):
        if not self.game.pack:
            return []
        preferred = self.settings.get("scenes", {})
        choices = self.game.pack.scenes
        return [s for s in preferred if s in choices] + [s for s in choices if s not in preferred]

    @property
    def targets(self):
        return self.settings.get("blender", {})

    @property
    def highlights(self):
        preferred = self.settings.get("scenes", {})
        return [s for s in self.scenes if s in preferred] or self.scenes[:12]

    @property
    def cameras(self):
        return self.settings.get("cameras", list(range(10)) if self.game.enhanced else [0])

    def session(self, options: LaunchOptions):
        if digest(self.game.path) != self.game.sha256:
            raise ValueError("A ROM mudou. Atualize a lista de jogos.")
        if not options.original and options.camera not in self.cameras:
            raise ValueError(f"Câmera indisponível para este jogo. Use {self.cameras}.")
        return Session(self.root, self.game, options)

    def scratch(self):
        folder = self.root / "work" / "studio"
        folder.mkdir(parents=True, exist_ok=True)
        return tempfile.TemporaryDirectory(prefix="tmp-", dir=folder)

    def latest_scene(self):
        """Resume a named scene without persisting cartridge or external file paths."""
        scenes = set(self.scenes)
        for path in sorted(self.captures.glob("*/report.json"), reverse=True):
            match = re.fullmatch(r"(\d{8}-\d{6}-\d{6})-(.+)", path.parent.name)
            if match and match[2] in scenes:
                return match[1], match[2]
        return "", None

    def scene_choices(self, query="", include_boot=False):
        def searchable(value):
            decomposed = unicodedata.normalize("NFD", value.strip().casefold())
            return "".join(c for c in decomposed if not unicodedata.combining(c))

        preferred = self.settings.get("scenes", {})
        needle = searchable(query)
        if include_boot and needle in searchable("Início da ROM"):
            yield None, "Início da ROM"
        for key in self.scenes:
            name = f"{preferred[key]}  ·  {key}" if key in preferred else key
            if needle in searchable(name):
                yield key, name

    def trials(self):
        """Only complete, local builds for this cartridge, newest first."""
        if not self.game.enhanced:
            return
        for receipt in sorted(self.builds.glob("*/build.json"), reverse=True):
            folder = receipt.parent
            if not re.fullmatch(r"\d{8}-\d{6}-\d{6}", folder.name):
                continue
            try:
                data = read_json(receipt)
            except (ValueError, OSError):
                continue
            if (not isinstance(data, dict) or data.get("sha256") != self.game.sha256
                    or data.get("disabled") or not isinstance(data.get("target") or "", str)):
                continue
            dll = folder / "renderer.dll"
            if dll.is_file() and all((folder / "assets" / name).is_file() for name in self.game.pack.assets):
                yield Variant(folder.name, folder, dll, data.get("target") or "")

    def variant(self, trial=False):
        if not self.game.enhanced:
            if trial:
                raise ValueError("Não há renderizador 3D para este cartucho.")
            return None
        pack = self.game.pack
        if not trial:
            return Variant("installed", pack.root, self.player.renderer(pack))
        for version in self.trials():
            if trial is True or version.name == trial:
                return version
        if trial is not True:
            raise ValueError("Esta versão de teste está indisponível. Confira a identificação e os arquivos da versão.")
        raise ValueError("Compile uma versão de teste primeiro.")

    def validate(self, variant, options=LaunchOptions()):
        self.player.validate()
        if variant:
            require_file(variant.renderer, "renderer")
        return self.session(options).environment(variant.assets if variant else None)

    def monitor(self, progress):
        """Cache only the tool. The target renderer is copied afresh for every run."""
        sources = (HERE / "monitor.cpp", HERE / "monitor.cmd",
                   self.root / "engine/Core/SNES/PackFrame.h", self.root / "tools/compiler.cmd")
        key = "-".join(digest(s)[:12] for s in sources)
        output = self.root / "work" / "studio" / key / "monitor.dll"
        if not output.is_file():
            progress("Compilando monitor de quadros…")
            with self.scratch() as temp:
                run([HERE / "monitor.cmd"], temp)
                output.parent.mkdir(parents=True, exist_ok=True)
                try:
                    (Path(temp) / "monitor.dll").rename(output)
                except FileExistsError:
                    pass  # A simultaneous build already installed the same tool.
        return require_file(output, "monitor")


class Builder:
    """Mirror only build inputs. Existing scripts can safely write their usual paths."""

    def __init__(self, project, progress=print):
        self.project = project
        self.pack = project.game.pack
        self.progress = progress

    def _mirror(self, root, *, include_assets=True):
        pack = root / "packs" / self.pack.id
        sdk = self.project.root / "sdk"
        if sdk.is_dir():
            shutil.copytree(sdk, root / "sdk", ignore=shutil.ignore_patterns("__pycache__", "*.pyc"))
        for source in ("tools/compiler.cmd", "engine/Core/SNES/PackFrame.h"):
            (root / source).parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(self.project.root / source, root / source)
        for name in ("src", "tools", "shaders", "tests", "assets", "blender"):
            if not include_assets and name == "assets":
                continue
            source = self.pack.root / name
            if source.is_dir():
                def ignored(folder, names):
                    if Path(folder) == self.pack.root / "blender/models_src":
                        return [item for item in names if Path(item).suffix.lower() not in (".blend", ".glb", ".fbx")]
                    return shutil.ignore_patterns("__pycache__", "*.blend*", "*.fbx", "*.glb")(folder, names)
                shutil.copytree(source, pack / name, ignore=ignored)
        for name in ("pack.json", "studio.json"):
            source = self.pack.root / name
            if source.is_file():
                shutil.copyfile(source, pack / name)
        return pack

    def _export(self, pack, target):
        task = self.project.targets[target]
        script = (pack / "blender" / task["script"]).resolve()
        if script.suffix != ".py" or not script.is_relative_to((pack / "blender").resolve()):
            raise ValueError("Script do Blender fora do pack.")
        self.progress(f"Blender em segundo plano · {task['label']}")
        return run([blender_executable(), "--background", "--factory-startup", "--offline-mode",
                    "--disable-autoexec", "--python-exit-code", "1", "--python", script,
                    "--", *task.get("args", [])], pack, timeout=1800)

    def _pending_assets(self, pack, target):
        """Generators apply their own sources before baking. Include edits in other areas too."""
        directory = pack / "blender/models_src"
        files = [path for path in directory.glob("*")
                 if path.is_file() and path.suffix.lower() in (".blend", ".glb", ".fbx")]
        if not files:
            return []
        models = read_json(pack / "blender/rig.json")["models"]
        assets = {name.casefold(): data["asset"] for name, data in models.items()}
        handled = self.project.targets[target].get("model_assets", []) if target else []
        missing = [path.name for path in files if path.stem.casefold() not in assets]
        if missing:
            raise ValueError("Fontes sem modelo em blender/rig.json · " + ", ".join(sorted(missing)))
        sources = {path.stem.casefold() for path in files}
        required = {data["asset"] for name, data in models.items()
                    if name.casefold() in sources or data.get("source", "").casefold() in sources}
        return sorted(required - set(handled))

    def build(self, target=None, *, model=None):
        if not self.project.game.enhanced:
            raise ValueError("Este cartucho não possui um renderizador para compilar.")
        if target and (not SCENE_ID.fullmatch(target) or target not in self.project.targets):
            raise ValueError(f"Alvo do Blender inválido. Opções disponíveis: {', '.join(self.project.targets)}")
        self.progress("Preparando cópia de trabalho…")
        with self.project.scratch() as tmp:
            root = Path(tmp)
            pack = self._mirror(root)
            models = pack / "blender/models_src"
            if model:
                name, source = model
                models.mkdir(parents=True, exist_ok=True)
                if not re.fullmatch(r"[\w -]+", name):
                    raise ValueError("Nome inválido para a fonte editável.")
                shutil.copyfile(source, models / f"{name}.blend")
            pending = self._pending_assets(pack, target)
            log = self._export(pack, target) if target else ""
            if pending:
                self.progress("Blender · compilando fontes editáveis…")
                log += run([blender_executable(), "--background", "--factory-startup", "--offline-mode",
                            "--disable-autoexec", "--python-exit-code", "1", "--python",
                            root / "sdk/blender/build_sources.py", "--", pack, "--assets", *pending],
                           pack, timeout=900)
            stage = root / "candidate"
            stage.mkdir()
            log += self._compile(root, pack, stage)
            return self.accept(stage, "study" if model else target, log)

    def compile_edited_assets(self, stage):
        """Build the matching DLL and shaders without regenerating the edited meshes."""
        with self.project.scratch() as tmp:
            root = Path(tmp)
            pack = self._mirror(root, include_assets=False)
            (stage / "assets").rename(pack / "assets")
            return self._compile(root, pack, stage)

    def _compile(self, root, pack, stage):
        log = ""
        shaders = pack / "tools/shaders.cmd"
        if shaders.is_file() and not self.project.settings.get("build_compiles_shaders"):
            self.progress("Compilando shaders…")
            log += run([shaders], pack)
        self.progress("Compilando renderizador e executando testes…")
        log += run([pack / "tools/build.cmd", "test"], pack)
        native = root / "work" / self.pack.id / "native"
        dll = Player(root).renderer(self.pack)
        if not dll.exists():
            dll = native / "renderer.dll"
        (pack / "assets").rename(stage / "assets")
        # Optional bytecode must come from the same build as the renderer.
        for shader in native.glob("*.cso"):
            shutil.copyfile(shader, stage / "assets" / shader.name)
        dll.replace(stage / "renderer.dll")
        return log

    def accept(self, stage, target, log):
        """Publish a new private candidate only after all checks succeed."""
        dll = stage / "renderer.dll"
        self.project.validate(Variant("test", stage, dll))
        check = self.pack.root / "tools/validate.py"
        if check.is_file():
            (stage / "tools").mkdir()
            copy = stage / "tools/validate.py"
            shutil.copyfile(check, copy)
            log += run([sys.executable, copy], stage, env=dict(os.environ, PYTHONPATH=str(self.project.root)))
            copy.unlink()
            (stage / "tools").rmdir()
        (stage / "build.log").write_text(log, encoding="utf-8")
        files = {f"assets/{name}": digest(stage / "assets" / name) for name in self.pack.assets}
        files["renderer.dll"] = digest(dll)
        write_json(stage / "build.json", {"sha256": self.pack.sha256, "target": target,
                                          "renderer": files["renderer.dll"], "files": files})
        output = self.project.builds / timestamp()
        output.parent.mkdir(parents=True, exist_ok=True)
        stage.rename(output)
        return Variant(output.name, output, output / "renderer.dll", target or "")
