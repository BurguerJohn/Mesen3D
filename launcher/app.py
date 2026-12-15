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

from . import chrono
from .catalog import discover, select

FROZEN = getattr(sys, "frozen", False)
ROOT = Path(sys.executable).parent if FROZEN else Path(__file__).resolve().parents[1]
RENDERERS = {"chrono": chrono.configure}


def parser():
    cli = argparse.ArgumentParser(description="Mesen3D cartridge launcher")
    cli.add_argument("--rom", type=Path, help="Select a local cartridge by path")
    cli.add_argument("--list", action="store_true", help="Show detected cartridges and packs")
    cli.add_argument("--check", action="store_true", help="Validate assets without starting Mesen")
    scenes = cli.add_mutually_exclusive_group()
    scenes.add_argument("--scene", help="State or replay name from pack.json")
    scenes.add_argument("--estado", "--state", type=Path, help="Load a local Mesen state")
    for name in ("praca", "gato", "luta", "feira", "passeio", "acordar", "demo", "sala", "cozinha"):
        scenes.add_argument("--" + name, dest="scene", action="store_const",
                            const="quarto" if name == "demo" else name, help=argparse.SUPPRESS)
    modes = cli.add_mutually_exclusive_group()
    modes.add_argument("--original", action="store_true", help="Use native graphics")
    modes.add_argument("--pixel", action="store_true", help="Enable the 2x pixel pack")
    modes.add_argument("--sem-cenario", "--sprites", action="store_true", help="Use 2x sprites only")
    modes.add_argument("--edicao", "--edited", action="store_true", help="Load edited meshes")
    cli.add_argument("--camera", type=int, choices=range(10), default=0)
    cli.add_argument("--leve", "--light", action="store_true", help="Disable supersampling")
    cli.add_argument("--sem-desfoque", "--no-blur", action="store_true")
    cli.add_argument("--capturar", "--capture", action="store_true")
    cli.add_argument("--verificar-video", "--verify-video", action="store_true")
    cli.add_argument("--verificar-camera", "--verify-camera", action="store_true")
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
    env = {k: v for k, v in os.environ.items() if not k.startswith("CT_")}
    enhanced = pack and pack.renderer != "native" and not args.original
    if enhanced:
        env.update(RENDERERS[pack.renderer](pack, root / "player", args))
    elif args.pixel or args.sem_cenario or args.edicao:
        raise ValueError("This cartridge has no matching graphics pack.")
    state = args.estado
    if args.scene:
        if args.scene in pack.replays:
            movie = pack.root / "game" / (args.scene + ".mmo")
            env["CT_MOVIE"] = replay(movie, rom)
        else:
            state = pack.root / "states" / (args.scene + ".mss")
    if state:
        if not state.is_file():
            raise ValueError(f"Missing state {state}")
        env["CT_START_STATE"] = str(state.resolve())
    if args.verificar_video or args.verificar_camera:
        env["CT_DISPLAY_CHECK"] = "2" if args.verificar_camera else "3" if "CT_MOVIE" in env else "1"
    if args.capturar:
        path = root / "work" / "captures" / datetime.now().strftime("%Y%m%d-%H%M%S-%f.objbin")
        path.parent.mkdir(parents=True, exist_ok=True)
        env.update(CT_TRACE=os.path.relpath(path, root / "player"), CT_END="2147483647", CT_STEP="2")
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
    if "CT_DIORAMA" in env:
        required.append("Casa3D.dll")
    if any(not (player / file).is_file() for file in required):
        raise ValueError("Player missing. Extract the Windows release or run tools/build.cmd first.")
    settings = player / "settings.json"
    if not settings.exists():
        with settings.open("xb") as output:
            output.write((root / "launcher" / "defaults.json").read_bytes())
    timeout = 40 if "CT_DISPLAY_CHECK" in env else None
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
