"""Prepare, compile and publish a first pack without modifying the cartridge."""
from pathlib import Path
import tempfile

from launcher.catalog import PACK_ID, Cartridge, Library, Pack, digest
from .project import Builder, HERE, Project, write_json
from .release import Installer, confined


class PackGenerator:
    def __init__(self, root, progress=print):
        self.root = Path(root).resolve()
        self.progress = progress

    def _check(self, rom, identifier):
        if (not PACK_ID.fullmatch(identifier) or Path(identifier).is_reserved()
                or identifier == "studio"):
            raise ValueError("ID de pack inválido. Use letras minúsculas, dígitos, hífen e sublinhado.")
        if rom.suffix.lower() not in (".sfc", ".smc") or not rom.is_file() or not rom.stat().st_size:
            raise ValueError("Escolha uma ROM SNES .sfc ou .smc descompactada e não vazia.")
        library = Library(self.root)
        checksum = digest(rom)
        if checksum in library.packs:
            raise ValueError(f"Já existe um pack para esse SHA-256: {library.packs[checksum].id}")
        for path in ("packs", "player/renderers"):
            folder = confined(self.root, self.root / path / identifier)
            if folder.exists():
                raise ValueError(f"O ID {identifier} já está em uso em {folder}.")
        confined(self.root, self.root / "work" / identifier / "studio")
        return checksum

    @staticmethod
    def _write(destination, identifier, title, checksum):
        source = HERE / "templates"
        for path in source.rglob("*.in"):
            relative = path.relative_to(source).with_suffix("")
            out = destination / relative
            out.parent.mkdir(parents=True, exist_ok=True)
            content = path.read_text(encoding="utf-8").replace("__PACK_ID__", identifier)
            if out.suffix == ".cmd":
                content = content.replace("\n", "\r\n")
            out.write_bytes(content.encode("utf-8"))
        (destination / "blender/models_src").mkdir()
        (destination / "assets").mkdir()
        write_json(destination / "assets/profile.json", {"format": 1, "pack": identifier})
        write_json(destination / "pack.json", {"title": title, "sha256": checksum,
                   "renderer": "plugin", "assets": ["profile.json"], "states": [], "replays": []})
        write_json(destination / "studio.json", {"scenes": {}, "cameras": [0],
                   "page": {"signature": b"M3D1".hex(), "fields": {}},
                   "pose_catalog": {"known": []}, "blender": {}})
        write_json(destination / "blender/rig.json", {"format": 1, "models": {}})

    def create(self, rom, identifier, title=None):
        rom = Path(rom).resolve()
        checksum = self._check(rom, identifier)
        self.progress(f"SHA-256 · {checksum}")
        folder = self.root / "packs" / identifier
        scratch = confined(self.root, self.root / "work/studio")
        scratch.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(dir=scratch, prefix="pack-") as temp:
            stage = Path(temp) / "packs" / identifier
            self._write(stage, identifier, title or rom.stem, checksum)
            pack = Pack.read(stage / "pack.json")
            project = Project(self.root, Cartridge(rom, checksum, pack))
            candidate = Builder(project, self.progress).build()
            # A failed compilation never exposes a partial manifest to Library.
            if self._check(rom, identifier) != checksum:
                raise ValueError("O cartucho foi alterado durante a compilação.")
            folder.parent.mkdir(parents=True, exist_ok=True)
            stage.rename(folder)
        project = Project(self.root, Library(self.root).select(rom, pack_id=identifier))
        Installer(project, self.progress).install(candidate.name)
        if rom.parent != (self.root / "roms").resolve():
            self.progress("ROM externa. Para descoberta automática, mantenha o cartucho em roms/.")
        self.progress("Pack instalado. O vídeo continua em SNES até o primeiro detector de sala.")
        return folder
