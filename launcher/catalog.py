"""Match cartridges by digest. Game-specific data belongs in each pack."""
import hashlib
import json
import re
from dataclasses import dataclass, replace
from pathlib import Path
from typing import Optional, Tuple

SCENE_ID = re.compile(r"[a-z0-9_-]+")
PACK_ID = re.compile(r"[a-z0-9_-]{1,95}")
DIGEST = re.compile(r"[0-9a-f]{64}")
ASSET = re.compile(r"[a-zA-Z0-9_-]+[.][a-zA-Z0-9]+")


def demos(root):
    return root.parents[1] / "work" / root.name / "demos"


def digest(path):
    h = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest()


@dataclass(frozen=True)
class Pack:
    root: Path
    title: str
    sha256: str
    renderer: str
    states: Tuple[str, ...]
    replays: Tuple[str, ...]
    victory: Optional[str]
    pixel: bool = False
    assets: Tuple[str, ...] = ()

    @property
    def id(self):
        return self.root.name

    @property
    def scenes(self):
        return self.states + self.replays

    @property
    def work(self):
        return demos(self.root).parent

    def scene_path(self, scene):
        if scene not in self.scenes:
            raise ValueError(f"Unknown scene '{scene}' in {self.id}")
        kind, suffix = ("replays", ".mmo") if scene in self.replays else ("states", ".mss")
        local = Path(kind) / (scene + suffix)
        bundled = self.root / local
        return bundled if bundled.is_file() else demos(self.root) / local

    @classmethod
    def read(cls, path):
        try:
            data = json.loads(path.read_text(encoding="utf-8"))
            if not isinstance(data, dict) or not isinstance(data["title"], str) or not data["title"].strip():
                raise TypeError("missing title")
            for key in ("states", "replays", "assets"):
                if not isinstance(data.get(key, []), list):
                    raise TypeError(key)
            pack = cls(path.parent, data["title"], data["sha256"].lower(), data["renderer"],
                       tuple(data.get("states", [])), tuple(data.get("replays", [])),
                       data.get("victory"), data.get("pixel", False), tuple(data.get("assets", [])))
        except (KeyError, TypeError, AttributeError, ValueError) as error:
            raise ValueError(f"Invalid pack manifest {path}") from error
        if not PACK_ID.fullmatch(pack.id):
            raise ValueError(f"Invalid pack identifier in {path}")
        if not DIGEST.fullmatch(pack.sha256):
            raise ValueError(f"Invalid SHA-256 in {path}")
        if any(not isinstance(n, str) or not ASSET.fullmatch(n) for n in pack.assets):
            raise ValueError(f"Invalid asset name in {path}")
        if len(set(n.lower() for n in pack.assets)) != len(pack.assets):
            raise ValueError(f"Duplicate asset in {path}")
        if pack.renderer not in ("plugin", "native") or not isinstance(pack.pixel, bool):
            raise ValueError(f"Invalid renderer in {path}")
        if pack.victory is not None and (not isinstance(pack.victory, str) or
                                         not re.fullmatch(r"[A-Za-z0-9_-]+\.mp4", pack.victory)):
            raise ValueError(f"Invalid video name in {path}")
        if any(not isinstance(n, str) or not SCENE_ID.fullmatch(n) for n in pack.scenes):
            raise ValueError(f"Invalid scene name in {path}")
        if len(set(pack.scenes)) != len(pack.scenes):
            raise ValueError(f"Duplicate scene name in {path}")
        return pack

    def with_demos(self):
        def names(kind, suffix, declared):
            folder = demos(self.root) / kind
            local = sorted(p.stem for p in folder.glob("*" + suffix)
                           if p.is_file() and SCENE_ID.fullmatch(p.stem))
            return tuple(dict.fromkeys((*declared, *local)))

        pack = replace(self, states=names("states", ".mss", self.states),
                       replays=names("replays", ".mmo", self.replays))
        conflict = set(pack.states).intersection(pack.replays)
        if conflict:
            raise ValueError(f"Duplicate scene name in {demos(self.root)}: {min(conflict)}")
        return pack


def catalog(folder):
    packs = {}
    for path in sorted(folder.glob("*/pack.json")):
        pack = Pack.read(path).with_demos()
        if pack.sha256 in packs:
            raise ValueError(f"Invalid or duplicate SHA-256 in {path}")
        packs[pack.sha256] = pack
    return packs


@dataclass(frozen=True)
class Cartridge:
    path: Path
    sha256: str
    pack: Optional[Pack]

    @property
    def id(self):
        return self.pack.id if self.pack else self.sha256

    @property
    def title(self):
        return self.pack.title if self.pack else self.path.name

    @property
    def enhanced(self):
        return self.pack is not None and self.pack.renderer == "plugin"


class Library:
    """One scan of the manifests, and one hash per file during discovery."""

    def __init__(self, root):
        self.root = root
        self.packs = catalog(root / "packs")

    def games(self, explicit=None):
        if explicit is None:
            paths = sorted(p for p in (self.root / "roms").glob("*") if p.is_file()
                           and p.suffix.lower() in (".sfc", ".smc"))
        else:
            paths = [explicit.resolve()]
        for path in paths:
            if not path.is_file():
                raise ValueError(f"ROM not found at {path}")
            sha = digest(path)
            yield Cartridge(path, sha, self.packs.get(sha))

    def select(self, explicit=None, scene=None, pack_id=None):
        choices = list(self.games(explicit))
        if not choices:
            raise ValueError("Put your own uncompressed .sfc or .smc file in roms/ first.")
        if pack_id:
            choices = [game for game in choices if game.pack and game.pack.id == pack_id]
            if not choices:
                raise ValueError(f"No matching ROM for pack '{pack_id}'. Run --list to check the file.")
        if scene:
            choices = [game for game in choices if game.pack and scene in game.pack.scenes]
            if not choices:
                raise ValueError(f"No matching ROM and pack for '{scene}'. Run --list to check the file.")
        if len(choices) > 1:
            raise ValueError("Multiple ROMs found. Use --list and select one with --rom PATH.")
        return choices[0]


# Preserve the tuple API used by existing authoring and release scripts.
def discover(root, explicit=None):
    for game in Library(root).games(explicit):
        yield game.path, game.pack


def select(root, explicit=None, scene=None):
    game = Library(root).select(explicit, scene)
    return game.path, game.pack
