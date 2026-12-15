"""Resolve one local cartridge to a data pack without guessing by title."""
import hashlib
import json
import re
from dataclasses import dataclass
from pathlib import Path
from typing import Optional, Tuple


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


def catalog(folder):
    packs = {}
    for path in sorted(folder.glob("*/pack.json")):
        data = json.loads(path.read_text(encoding="utf-8"))
        try:
            pack = Pack(path.parent, data["title"], data["sha256"].lower(), data["renderer"],
                        tuple(data.get("states", [])), tuple(data.get("replays", [])),
                        data.get("victory"), data.get("pixel", False), tuple(data.get("assets", [])))
        except (KeyError, TypeError, AttributeError) as error:
            raise ValueError(f"Invalid pack manifest {path}") from error
        if not re.fullmatch("[0-9a-f]{64}", pack.sha256) or pack.sha256 in packs:
            raise ValueError(f"Invalid or duplicate SHA-256 in {path}")
        if not re.fullmatch(r"[a-z0-9_-]{1,95}", pack.root.name):
            raise ValueError(f"Invalid pack identifier in {path}")
        if any(not isinstance(n, str) or not re.fullmatch(r"[a-zA-Z0-9_-]+[.][a-zA-Z0-9]+", n)
               for n in pack.assets):
            raise ValueError(f"Invalid asset name in {path}")
        if pack.renderer not in ("plugin", "native"):
            raise ValueError(f"Unknown renderer in {path}")
        names = pack.states + pack.replays
        if any(not isinstance(n, str) or not re.fullmatch(r"[a-z0-9_-]+", n) for n in names):
            raise ValueError(f"Invalid scene name in {path}")
        if len(set(names)) != len(names):
            raise ValueError(f"Duplicate scene name in {path}")
        if pack.victory is not None and not re.fullmatch(r"[A-Za-z0-9_-]+\.mp4", pack.victory):
            raise ValueError(f"Invalid video name in {path}")
        packs[pack.sha256] = pack
    return packs


def digest(path):
    h = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest()


def discover(root, explicit=None):
    packs = catalog(root / "packs")
    folder = root / "roms"
    if explicit is not None:
        paths = [explicit.resolve()]
    else:
        paths = sorted(p for p in folder.iterdir() if p.is_file()
                       and p.suffix.lower() in (".sfc", ".smc"))
    for path in paths:
        if not path.is_file():
            raise ValueError(f"ROM not found at {path}")
        yield path, packs.get(digest(path))


def select(root, explicit=None, scene=None):
    choices = list(discover(root, explicit))
    if not choices:
        raise ValueError("Put your own uncompressed .sfc or .smc file in roms/ first.")
    if scene:
        choices = [(p, pack) for p, pack in choices if pack and scene in pack.states + pack.replays]
        if not choices:
            raise ValueError(f"No matching ROM and pack for '{scene}'. Run --list to check the file.")
    if len(choices) > 1:
        raise ValueError("Multiple ROMs found. Use --list and select one with --rom PATH.")
    return choices[0]
