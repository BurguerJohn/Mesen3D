"""Command line and portable player lifecycle."""
import argparse
import subprocess
import sys
import zipfile
from pathlib import Path

from .catalog import Cartridge, Library, digest, discover
from .runtime import LaunchOptions, Player, Session, replay as replay

FROZEN = getattr(sys, "frozen", False)
ROOT = Path(sys.executable).parent if FROZEN else Path(__file__).resolve().parents[1]


def parser():
    cli = argparse.ArgumentParser(description="Mesen3D cartridge launcher")
    cli.add_argument("--rom", type=Path, help="Select a local cartridge by path")
    cli.add_argument("--pack", help="Select a cartridge by pack ID, regardless of its filename")
    cli.add_argument("--list", action="store_true", help="Show detected cartridges and packs")
    cli.add_argument("--check", action="store_true", help="Validate assets without starting Mesen")
    scenes = cli.add_mutually_exclusive_group()
    scenes.add_argument("--scene", help="State or replay name from --list")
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


def configuration(root, rom, pack, args):
    """Compatibility entry point for pack checks and local scripts."""
    game = Cartridge(rom, pack.sha256 if pack else digest(rom), pack)
    return Session(root, game, LaunchOptions.from_args(args)).environment()


def launch(root, args):
    library = Library(root)
    if args.list:
        for game in library.games(args.rom):
            pack = game.pack
            print(game.path.name, "->", f"{pack.title} [{pack.id}]" if pack else "Native SNES (no match)")
            if pack and pack.scenes:
                print("  Scenes", *pack.scenes)
        return 0
    game = library.select(args.rom, args.scene, args.pack)
    session = Session(root, game, LaunchOptions.from_args(args))
    if sys.stdout:
        print(game.path.name, "->", game.pack.title if game.pack else "Native SNES (no match)", flush=True)
    if args.check:
        session.environment()
        return 0
    return Player(root).run(session)


def main():
    cli = parser()
    try:
        options = cli.parse_args()
        if FROZEN and not options.rom and not options.pack and not options.scene and not options.list:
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
    except (OSError, ValueError, zipfile.BadZipFile, subprocess.TimeoutExpired) as error:
        if FROZEN:
            import ctypes
            ctypes.windll.user32.MessageBoxW(None, str(error), "Mesen3D", 0x30)
        else:
            print(f"Mesen3D could not start. {error}", file=sys.stderr)
        return 1
