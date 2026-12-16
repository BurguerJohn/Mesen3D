"""Install exactly the files declared by the cartridge, keeping reversible snapshots."""
import os
import re
import shutil
import subprocess
import sys
from contextlib import contextmanager
from pathlib import Path

from launcher.catalog import Library, digest
from .project import Project, Variant, read_json, run, timestamp, write_json

STAMP = re.compile(r"\d{8}-\d{6}-\d{6}")


def tracked_files(root):
    if not (root / ".git").exists():
        return None
    try:
        result = subprocess.check_output(["git", "ls-files", "-z", "--", "packs"], cwd=root,
                                         stderr=subprocess.PIPE, timeout=15)
    except (OSError, subprocess.SubprocessError):
        return None
    return set(result.decode("utf-8", "replace").split("\0"))


def untracked(pack, tracked):
    if tracked is None:
        return []
    paths = ["pack.json", *("assets/" + name for name in pack.assets)]
    if pack.victory:
        paths.append("videos/" + pack.victory)
    if pack.pixel:
        paths.extend("pixel/" + p.name for p in (pack.root / "pixel").glob("*.bin"))
    return [path for path in paths if f"packs/{pack.id}/{path}" not in tracked]


def find_project(root, identifier, pack_id=None, rollback=False):
    if not STAMP.fullmatch(identifier):
        raise ValueError("Use o identificador completo da versão ou do backup.")
    projects = {}
    for game in Library(root).games():
        if game.enhanced and (pack_id is None or game.id == pack_id):
            project = Project(root, game)
            folder = project.folder / ("backups" if rollback else "builds") / identifier
            if folder.is_dir():
                projects[game.id] = project
    if len(projects) != 1:
        raise ValueError("Versão ou backup indisponível. Confira o ID e indique --pack em caso de empate.")
    return next(iter(projects.values()))


def confined(root, path):
    """Reject links and junctions in paths used as copy sources or destinations."""
    current = root
    for part in path.relative_to(root).parts:
        current = current / part
        if current.is_symlink() or current.resolve() != root.resolve() / current.relative_to(root):
            raise ValueError(f"Caminho redirecionado fora da instalação permitida: {current}")
    return path


class Installer:
    def __init__(self, project, progress=print):
        self.project = project
        self.pack = project.game.pack
        self.progress = progress
        self.backups = project.folder / "backups"
        self.files = {f"assets/{name}": self.pack.root / "assets" / name for name in self.pack.assets}
        self.files["renderer.dll"] = project.player.renderer(self.pack)

    def history(self):
        for path in sorted(self.backups.glob("*/backup.json"), reverse=True):
            if STAMP.fullmatch(path.parent.name):
                yield path.parent.name

    def captured_version(self, data):
        """An installed capture may still have its exact binary and assets in a backup."""
        renderer_hash = data.get("renderer_sha256")
        assets_hash = data.get("assets_sha256")
        if not renderer_hash or not assets_hash:
            return None
        for name in self.history():
            try:
                folder = confined(self.project.root, self.backups / name)
                metadata = read_json(confined(self.project.root, folder / "backup.json"))
                if not isinstance(metadata, dict) or metadata.get("sha256") != self.pack.sha256:
                    continue
                files = metadata.get("files")
                if (not isinstance(files, dict) or files.keys() != self.files.keys()
                        or files.get("renderer.dll") != renderer_hash):
                    continue
                for key in self.files:
                    confined(self.project.root, folder / key)
                source = Variant(name, folder, folder / "renderer.dll")
                if digest(source.renderer) == renderer_hash and source.fingerprint(self.pack) == assets_hash:
                    return source
            except (ValueError, OSError):
                continue
        return None

    @contextmanager
    def _lock(self):
        lock = confined(self.project.root, self.project.folder / "install.lock")
        lock.parent.mkdir(parents=True, exist_ok=True)
        try:
            owner = lock.open("x")
        except FileExistsError:
            raise ValueError("Instalação em andamento. Se houve interrupção, confira install.lock e o backup.")
        try:
            with owner:
                yield owner
        finally:
            lock.unlink(missing_ok=True)

    def _snapshot(self, identifier):
        backup = confined(self.project.root, self.backups / timestamp())
        backup.mkdir(parents=True)
        previous = {}
        for key, path in self.files.items():
            confined(self.project.root, path)
            if not path.exists():
                previous[key] = None
                continue
            dest = backup / key
            dest.parent.mkdir(exist_ok=True)
            shutil.copyfile(path, dest)
            previous[key] = digest(dest)
            if previous[key] != digest(path):
                raise ValueError(f"A instalação mudou durante o backup de {key}. Tente novamente.")
        write_json(backup / "backup.json", {"sha256": self.pack.sha256, "files": previous, "for": identifier})
        return backup, previous

    def _prepare(self, identifier, stage, rollback):
        if not STAMP.fullmatch(identifier):
            raise ValueError("Identificação inválida.")
        if rollback:
            source = self.backups / identifier
            receipt = read_json(confined(self.project.root, source / "backup.json"))
        else:
            source = self.project.variant(identifier).assets
            receipt = read_json(confined(self.project.root, source / "build.json"))
        if not isinstance(receipt, dict) or receipt.get("sha256") != self.pack.sha256:
            raise ValueError("Este arquivo não corresponde ao cartucho.")
        checksums = receipt.get("files")
        if not rollback and checksums is None and receipt.get("renderer"):
            # Older builds stored only the DLL hash. Validate their copied assets below.
            checksums = {key: digest(confined(self.project.root, source / key)) for key in self.files}
            checksums["renderer.dll"] = receipt["renderer"]
        if not isinstance(checksums, dict) or checksums.keys() != self.files.keys():
            raise ValueError("Inventário incompatível. Recompile a versão de teste.")
        if not rollback and checksums["renderer.dll"] != receipt.get("renderer"):
            raise ValueError("A identificação da DLL não confere.")
        (stage / "assets").mkdir()
        for key, expected in checksums.items():
            if rollback and expected is None:
                continue
            shutil.copyfile(confined(self.project.root, source / key), stage / key)
            if digest(stage / key) != expected:
                raise ValueError(f"Arquivo alterado após a validação: {key}")
        if not rollback:
            self.progress("Validando cópia da DLL e dos assets…")
            self.project.validate(Variant(identifier, stage, stage / "renderer.dll"))
            validator = self.pack.root / "tools/validate.py"
            (stage / "tools").mkdir()
            shutil.copyfile(validator, stage / "tools/validate.py")
            run([sys.executable, "tools/validate.py"], stage,
                env=dict(os.environ, PYTHONPATH=str(self.project.root)))
            for key, expected in checksums.items():
                if digest(stage / key) != expected:
                    raise ValueError(f"Arquivo alterado durante a validação: {key}")
        return checksums

    @staticmethod
    def _replace(path, source, checksum):
        if checksum is None:
            path.unlink(missing_ok=True)
            return
        path.parent.mkdir(parents=True, exist_ok=True)
        os.replace(source, path)

    def install(self, identifier, *, rollback=False):
        with self._lock() as owner, self.project.scratch() as tmp:
            stage = Path(tmp)
            wanted = self._prepare(identifier, stage, rollback)
            backup, previous = self._snapshot(identifier)
            owner.write(backup.name)
            owner.flush()
            self.progress(f"Backup {backup.name}")
            changed = []
            try:
                for key, path in self.files.items():
                    if wanted[key] == previous[key]:
                        continue
                    self._replace(path, stage / key, wanted[key])
                    changed.append(key)
            except BaseException as error:
                failures = []
                for key in reversed(changed):
                    try:
                        if previous[key] is not None:
                            shutil.copyfile(backup / key, stage / key)
                        self._replace(self.files[key], stage / key, previous[key])
                    except OSError:
                        failures.append(key)
                if failures:
                    raise RuntimeError(f"Reversão incompleta ({', '.join(failures)}). Backup {backup}") from error
                raise
            return backup
