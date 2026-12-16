"""Exercise the extracted Windows archive using a private, temporary cartridge."""
import argparse
import os
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile
import zipfile


def check_release(archive, cartridge):
    with tempfile.TemporaryDirectory(prefix="Mesen3D QA ") as folder:
        root = Path(folder)
        with zipfile.ZipFile(archive) as bundle:
            excluded = (".mss", ".mmo", ".sfc", ".smc", ".sav", ".srm", ".bat", ".cmd", ".zip", ".pdb", "settings.json")
            assert not any(n.lower().endswith(excluded) for n in bundle.namelist())
            bundle.extractall(root)
        rom = root / "roms/Renamed cartridge.smc"
        shutil.copyfile(cartridge, rom)
        player = root / "player"
        env = dict(os.environ, DOTNET_MULTILEVEL_LOOKUP="0", DOTNET_ROOT=str(root / "unused"))
        pack = root / "packs/chrono-trigger-us"
        assert (pack / "videos/gato-victory.mp4").stat().st_size > 0
        subprocess.run([root / "Mesen3D.exe", "--rom", rom, "--check"],
                       cwd=root, env=env, check=True, timeout=55)
        print("Clean package passed", flush=True)
        demos = Path(__file__).resolve().parents[3] / "work/chrono-trigger-us/demos"
        if not all((demos / f).is_file() for f in ("states/battle.mss", "states/awakening.mss",
                                                    "replays/fair.mmo", "replays/tour.mmo")):
            print("Private demo fixtures unavailable, skipping playback")
            return
        shutil.copytree(demos, root / "work/chrono-trigger-us/demos")
        for scene in ("battle", "fair", "awakening"):
            subprocess.run([root / "Mesen3D.exe", "--scene", scene, "--verify-video"],
                           cwd=root, env=env, check=True, timeout=55)
            assert (player / "display-original.txt").read_text() == "256x224"
            image = player / "display.bgra"
            assert struct.unpack("<II", image.read_bytes()[:8]) == (1024, 896)
            image.unlink()
            if scene == "fair":
                assert (player / "display-tour.txt").read_text() == "True,False,False"
            print(scene, "passed", flush=True)

        movie = root / "test.mmo"
        # Use a real battle state and press A for four frames out of ten.
        inputs = ["|.." + "|" + ("A" if 80 <= i < 3480 and i % 10 < 4 else ".") + "." * 11
                  for i in range(3660)]
        with zipfile.ZipFile(demos / "replays/tour.mmo") as template, zipfile.ZipFile(movie, "w") as out:
            out.writestr("Input.txt", "\n".join(inputs) + "\n")
            out.writestr("GameSettings.txt", template.read("GameSettings.txt"))
            out.writestr("MovieInfo.txt", "Author QA\nDescription\nGato")
            out.write(demos / "states/battle.mss", "SaveState.mss")
        env.update(M3D_ASSET_ROOT=str(pack), M3D_RENDERER=pack.name, M3D_DIORAMA="1", M3D_VIEW="0", M3D_SS="1",
                   M3D_VICTORY_VIDEO=str(pack / "videos/gato-victory.mp4"),
                   M3D_MOVIE=str(movie), M3D_DISPLAY_CHECK="4")
        subprocess.run([player / "Mesen.exe", rom], cwd=player, env=env, check=True, timeout=150)
        pause, resume = (player / "display-film.txt").read_text().splitlines()
        assert pause.startswith("pause=True") and resume.startswith("resume=True")
        elapsed = int(resume.split()[1]) - int(pause.split()[1])
        assert 13000 < elapsed < 16500
        assert (player / "display.bgra").stat().st_size == 8 + 1024 * 896 * 4
        print("Victory and resume passed", elapsed, "ms")


if __name__ == "__main__":
    cli = argparse.ArgumentParser()
    cli.add_argument("archive", type=Path)
    cli.add_argument("cartridge", type=Path)
    args = cli.parse_args()
    check_release(args.archive, args.cartridge)
