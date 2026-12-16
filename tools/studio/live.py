"""Private interactive player. Mesh/shader updates never touch the installed pack."""
import os
from pathlib import Path
import shutil
import subprocess
from tempfile import TemporaryDirectory

from launcher.catalog import digest
from .project import timestamp

HOT_FILES = {".mq3", ".mqi", ".mesh", ".ao3", ".cso"}


class LiveSession:
    def __init__(self, project):
        self.project = project
        self.process = None
        self.directory = project.folder / "dev" / timestamp()
        self.assets = self.directory / "assets"
        self.player = None
        self.log = self.directory / "reload.log"
        self.log_offset = 0
        self.has_watcher = False

    @staticmethod
    def detects_watcher(renderer):
        # Older studies preserve their exact DLL and predate capability metadata.
        # Give a hint without loading the plug-in in Python or blocking other SDKs.
        flag = "M3D_DEV_RELOAD\0"
        code = renderer.read_bytes()
        return any(flag.encode(encoding) in code for encoding in ("ascii", "utf-16-le"))

    def feedback(self):
        """Consume complete lines only. The renderer may be halfway through a write."""
        try:
            with self.log.open("rb") as stream:
                if stream.seek(0, os.SEEK_END) < self.log_offset:
                    self.log_offset = 0
                stream.seek(self.log_offset)
                chunk = stream.read()
        except OSError:
            return None
        end = chunk.rfind(b"\n") + 1
        if not end:
            return None
        self.log_offset += end
        lines = chunk[:end].decode("utf-8", errors="replace").strip().splitlines()
        if not lines:
            return None
        # A failed reload writes a summary followed by a diagnostic.
        if len(lines) >= 2 and lines[-2].startswith("Falha na recarga."):
            return f"{lines[-2]} {lines[-1]}"
        return lines[-1]

    def start(self, options, trial, progress):
        from .emulator import Console
        source = self.project.variant(trial)
        self.has_watcher = self.detects_watcher(source.renderer)
        self.directory.mkdir(parents=True)
        shutil.copytree(source.assets / "assets", self.assets)
        self.player = TemporaryDirectory(dir=self.directory, prefix="player-")
        try:
            console = Console(self.project, Path(self.player.name), progress)
            env = console.trial_environment(options, source)
            env.update(M3D_ASSET_ROOT=str(self.directory), M3D_DEV_RELOAD="1", M3D_DEV_LOG=str(self.log))
            self.process = subprocess.Popen([console.folder / "Mesen.exe", self.project.game.path],
                                            cwd=console.folder, env=env)
        except BaseException:
            self.player.cleanup()
            raise
        return self

    def active(self):
        return self.process is not None and self.process.poll() is None

    def finish(self):
        if self.active():
            raise ValueError("Feche a sessão do Mesen antes de encerrar.")
        if self.player:
            self.player.cleanup()
            self.player = None

    def sync(self, variant):
        """Publish only complete files. Hold the watcher during a multi-file change."""
        source = variant.assets / "assets"
        changes = []
        for file in source.iterdir():
            if file.suffix.lower() not in HOT_FILES or not file.is_file():
                continue
            if file.name not in self.project.game.pack.assets and file.suffix != ".cso":
                continue
            target = self.assets / file.name
            if not target.is_file() or digest(file) != digest(target):
                changes.append((file, target))
        if not changes:
            return 0
        with TemporaryDirectory(dir=self.directory, prefix="incoming-") as temp:
            for file, target in changes:
                shutil.copyfile(file, Path(temp) / file.name)
                if target.exists():
                    shutil.copyfile(target, Path(temp) / (file.name + ".backup"))
            marker = self.assets / ".m3d-writing"
            marker.touch(exist_ok=False)
            installed = []
            try:
                for file, target in changes:
                    os.replace(Path(temp) / file.name, target)
                    installed.append(target)
            except BaseException:
                for target in reversed(installed):
                    backup = Path(temp) / (target.name + ".backup")
                    if backup.exists():
                        os.replace(backup, target)
                    else:
                        target.unlink(missing_ok=True)
                raise
            finally:
                marker.unlink(missing_ok=True)
        return len(changes)
