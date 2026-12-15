"""Command line and portable player lifecycle."""
import argparse
import hashlib
import os
import struct
import subprocess
import sys
import zipfile
from datetime import datetime
from pathlib import Path

from .catalog import digest, discover, select

FROZEN = getattr(sys, "frozen", False)
ROOT = Path(sys.executable).parent if FROZEN else Path(__file__).resolve().parents[1]


def parser():
    cli = argparse.ArgumentParser(description="Mesen3D cartridge launcher")
    cli.add_argument("--rom", type=Path, help="Select a local cartridge by path")
    cli.add_argument("--list", action="store_true", help="Show detected cartridges and packs")
    cli.add_argument("--check", action="store_true", help="Validate assets without starting Mesen")
    scenes = cli.add_mutually_exclusive_group()
    scenes.add_argument("--scene", help="State or replay name from pack.json")
    scenes.add_argument("--state", type=Path, help="Load a local Mesen state")
    modes = cli.add_mutually_exclusive_group()
    modes.add_argument("--original", action="store_true", help="Use native graphics")
    modes.add_argument("--pixel", action="store_true", help="Enable the 2x pixel pack")
    modes.add_argument("--sprites", action="store_true", help="Use 2x sprites only")
    modes.add_argument("--edited", action="store_true", help="Load edited meshes")
    cli.add_argument("--camera", type=int, choices=range(10), default=0)
    cli.add_argument("--light", action="store_true", help="Disable supersampling")
    cli.add_argument("--no-blur", action="store_true")
    cli.add_argument("--capture", action="store_true")
    cli.add_argument("--verify-video", action="store_true")
    cli.add_argument("--verify-camera", action="store_true")
    return cli


def replay(path, rom):
    with zipfile.ZipFile(path) as archive:
        required = {"GameSettings.txt", "SaveState.mss", "Input.txt"}
        if not required.issubset(archive.namelist()) or archive.testzip() is not None:
            raise ValueError(f"Incomplete replay {path}")
        fingerprint = hashlib.sha1(rom.read_bytes()).hexdigest().encode()
        if fingerprint not in archive.read("GameSettings.txt").lower():
            raise ValueError(f"Replay does not match cartridge {path}")
    return str(path)


def configuration(root, rom, pack, args):
    env = {k: v for k, v in os.environ.items() if not k.startswith(("M3D_", "CT_"))}
    cartridge = pack.sha256 if pack else digest(rom)
    env["M3D_DATA"] = str(root / "player" / "data" / cartridge)
    enhanced = pack and pack.renderer != "native" and not args.original
    if enhanced:
        env["M3D_RENDERER"] = pack.root.name
        env["M3D_ASSET_ROOT"] = str(pack.root)
        if args.pixel or args.sprites:
            if not pack.pixel:
                raise ValueError("This pack has no pixel renderer.")
            for key, name, magic, stride in (("M3D_PACK", "sprites", b"CTOBJ2X1", 1152),
                                            ("M3D_DECOR", "background", b"CTDECOR1", 294)):
                if key == "M3D_DECOR" and args.sprites:
                    continue
                path = pack.root / "pixel" / (name + ".bin")
                data = path.read_bytes()
                if data[:8] != magic or (len(data) - 8) % stride:
                    raise ValueError(f"Invalid pixel asset {path}")
                env[key] = os.path.relpath(path, root / "player")
        else:
            for name in pack.assets:
                path = pack.root / "assets" / name
                if not path.is_file() or not path.stat().st_size:
                    raise ValueError(f"Missing or empty asset {path}")
            env.update(M3D_DIORAMA="1", M3D_VIEW=str(args.camera), M3D_SS="1" if args.light else "2")
            if pack.victory:
                env["M3D_VICTORY_VIDEO"] = str(pack.root / "videos" / pack.victory)
            if args.edited:
                env["M3D_CUSTOM_MESH"] = "1"
            if args.no_blur:
                env["M3D_DOF"] = "0"
    elif args.pixel or args.sprites or args.edited:
        raise ValueError("This cartridge has no matching graphics pack.")
    state = args.state
    if args.scene:
        if args.scene in pack.replays:
            movie = pack.root / "replays" / (args.scene + ".mmo")
            env["M3D_MOVIE"] = replay(movie, rom)
        else:
            state = pack.root / "states" / (args.scene + ".mss")
    if state:
        if not state.is_file():
            raise ValueError(f"Missing state {state}")
        env["M3D_START_STATE"] = str(state.resolve())
    if args.verify_video or args.verify_camera:
        env["M3D_DISPLAY_CHECK"] = "2" if args.verify_camera else "3" if "M3D_MOVIE" in env else "1"
    if args.capture:
        path = root / "work" / (pack.root.name if pack else cartridge) / "captures" / datetime.now().strftime("%Y%m%d-%H%M%S-%f.objbin")
        path.parent.mkdir(parents=True, exist_ok=True)
        env.update(M3D_TRACE=os.path.relpath(path, root / "player"), M3D_END="2147483647", M3D_STEP="2")
    return env


def launch(root, args):
    if args.list:
        for path, pack in discover(root, args.rom):
            print(path.name, "->", pack.title if pack else "Native SNES (no match)")
            if pack:
                print("  Scenes", *pack.states, *pack.replays)
        return 0
    rom, pack = select(root, args.rom, args.scene)
    env = configuration(root, rom, pack, args)
    if sys.stdout:
        print(rom.name, "->", pack.title if pack else "Native SNES (no match)", flush=True)
    if args.check:
        return 0
    player = root / "player"
    required = ["Mesen.exe", "Mesen.dll", "MesenCore.dll"]
    if "M3D_RENDERER" in env:
        required.append(f"renderers/{pack.root.name}/renderer.dll")
    if any(not (player / file).is_file() for file in required):
        raise ValueError("Player missing. Extract the Windows release or run tools/build.cmd first.")
    for folder in ("Saves", "SaveStates"):
        (Path(env["M3D_DATA"]) / folder).mkdir(parents=True, exist_ok=True)
    settings = player / "settings.json"
    if not settings.exists():
        with settings.open("xb") as output:
            output.write((root / "launcher" / "defaults.json").read_bytes())
    timeout = 40 if "M3D_DISPLAY_CHECK" in env else None
    return subprocess.run([player / "Mesen.exe", rom], cwd=player, env=env, timeout=timeout).returncode


def main():
    cli = parser()
    try:
        options = cli.parse_args()
        if FROZEN and not options.rom and not options.scene and not options.list:
            files = list(discover(ROOT))
            if len(files) > 1:
                from tkinter import Tk, filedialog
                window = Tk()
                window.withdraw()
                selected = filedialog.askopenfilename(
                    title="Select a cartridge", initialdir=ROOT / "roms",
                    filetypes=[("SNES cartridges", "*.sfc *.smc")])
                window.destroy()
                if not selected:
                    return 0
                options.rom = Path(selected)
        return launch(ROOT, options)
    except (OSError, ValueError, struct.error, zipfile.BadZipFile, subprocess.TimeoutExpired) as error:
        if FROZEN:
            import ctypes
            ctypes.windll.user32.MessageBoxW(None, str(error), "Mesen3D", 0x30)
        else:
            print(f"Mesen3D could not start. {error}", file=sys.stderr)
        return 1
