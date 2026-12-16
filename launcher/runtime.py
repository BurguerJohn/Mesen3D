"""Prepare a launch without changing player settings during validation."""
import hashlib
import os
import subprocess
import zipfile
from dataclasses import dataclass
from datetime import datetime
from pathlib import Path
from typing import Optional

from .catalog import Cartridge


def replay(path, rom):
    with zipfile.ZipFile(path) as archive:
        required = {"GameSettings.txt", "SaveState.mss", "Input.txt"}
        if not required.issubset(archive.namelist()) or archive.testzip() is not None:
            raise ValueError(f"Incomplete replay {path}")
        fingerprint = hashlib.sha1(rom.read_bytes()).hexdigest().encode()
        if fingerprint not in archive.read("GameSettings.txt").lower():
            raise ValueError(f"Replay does not match cartridge {path}")
    return str(path)


def require_file(path, label):
    if not path.is_file() or not path.stat().st_size:
        raise ValueError(f"Missing or empty {label} {path}")
    return path


@dataclass(frozen=True)
class LaunchOptions:
    scene: Optional[str] = None
    state: Optional[Path] = None
    original: bool = False
    pixel: bool = False
    sprites: bool = False
    edited: bool = False
    camera: int = 0
    light: bool = False
    no_blur: bool = False
    capture: bool = False
    verify_camera: bool = False
    verify_video: bool = False

    @classmethod
    def from_args(cls, args):
        return cls(**{field: getattr(args, field) for field in cls.__dataclass_fields__})


@dataclass(frozen=True)
class Player:
    root: Path

    @property
    def folder(self):
        return self.root / "player"

    def renderer(self, pack):
        return self.folder / "renderers" / pack.id / "renderer.dll"

    def validate(self, pack=None):
        for name in ("Mesen.exe", "Mesen.dll", "MesenCore.dll"):
            require_file(self.folder / name, "player file (run tools/build.cmd)")
        if pack is not None:
            require_file(self.renderer(pack), "renderer (run tools/build.cmd)")

    def prepare(self, env):
        for folder in ("Saves", "SaveStates"):
            (Path(env["M3D_DATA"]) / folder).mkdir(parents=True, exist_ok=True)
        settings = self.folder / "settings.json"
        if not settings.exists():
            defaults = (self.root / "launcher" / "defaults.json").read_bytes()
            with settings.open("xb") as output:
                output.write(defaults)

    def run(self, session):
        env = session.environment()
        self.validate(session.game.pack if "M3D_RENDERER" in env else None)
        self.prepare(env)
        timeout = 40 if "M3D_DISPLAY_CHECK" in env else None
        return subprocess.run([self.folder / "Mesen.exe", session.game.path], cwd=self.folder,
                              env=env, timeout=timeout).returncode


@dataclass(frozen=True)
class Session:
    root: Path
    game: Cartridge
    options: LaunchOptions

    def _pixels(self, env):
        pack = self.game.pack
        if not pack.pixel:
            raise ValueError("This pack has no pixel renderer.")
        for key, name, magic, stride in (("M3D_PACK", "sprites", b"CTOBJ2X1", 1152),
                                        ("M3D_DECOR", "background", b"CTDECOR1", 294)):
            if key == "M3D_DECOR" and self.options.sprites:
                continue
            path = pack.root / "pixel" / (name + ".bin")
            with path.open("rb") as stream:
                if stream.read(8) != magic or (path.stat().st_size - 8) % stride:
                    raise ValueError(f"Invalid pixel asset {path}")
            env[key] = os.path.relpath(path, self.root / "player")

    def _models(self, env, asset_root):
        pack, args = self.game.pack, self.options
        for name in pack.assets:
            require_file(asset_root / "assets" / name, "asset")
        env.update(M3D_DIORAMA="1", M3D_VIEW=str(args.camera), M3D_SS="1" if args.light else "2")
        if pack.victory:
            video = require_file(pack.root / "videos" / pack.victory, "victory video")
            env["M3D_VICTORY_VIDEO"] = str(video)
        if args.edited:
            env["M3D_CUSTOM_MESH"] = "1"
        if args.no_blur:
            env["M3D_DOF"] = "0"

    def _start(self, env):
        args, pack = self.options, self.game.pack
        state = args.state
        if args.scene:
            if not pack:
                raise ValueError("A named scene requires a matching cartridge.")
            path = pack.scene_path(args.scene)
            if args.scene in pack.replays:
                env["M3D_MOVIE"] = replay(path, self.game.path)
            else:
                state = path
        if state:
            env["M3D_START_STATE"] = str(require_file(state, "state").resolve())

    def environment(self, asset_root=None):
        game, args = self.game, self.options
        env = {k: v for k, v in os.environ.items() if not k.startswith(("M3D_", "CT_"))}
        env["M3D_DATA"] = str(self.root / "player" / "data" / game.sha256)
        if game.enhanced and not args.original:
            assets = asset_root or game.pack.root
            env.update(M3D_RENDERER=game.pack.id, M3D_ASSET_ROOT=str(assets))
            if args.pixel or args.sprites:
                self._pixels(env)
            else:
                self._models(env, assets)
        elif args.pixel or args.sprites or args.edited:
            raise ValueError("This cartridge has no matching graphics pack.")
        self._start(env)
        if args.verify_video or args.verify_camera:
            env["M3D_DISPLAY_CHECK"] = "2" if args.verify_camera else "3" if "M3D_MOVIE" in env else "1"
        if args.capture:
            path = (self.root / "work" / game.id / "captures" /
                    datetime.now().strftime("%Y%m%d-%H%M%S-%f.objbin"))
            path.parent.mkdir(parents=True, exist_ok=True)
            env.update(M3D_TRACE=os.path.relpath(path, self.root / "player"),
                       M3D_END="2147483647", M3D_STEP="2")
        return env
