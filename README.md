# Mesen3D

Mesen3D is a Windows x64 fork of Mesen. It matches a local SNES cartridge to a graphics pack using the SHA-256 digest of the entire file. The emulator runs the cartridge while the selected pack draws supported scenes. Unmatched cartridges use the native SNES graphics.

## Play on Windows

1. Download [Mesen3D-win-x64.zip](https://github.com/BurguerJohn/Mesen3D/releases/latest/download/Mesen3D-win-x64.zip) and extract the archive to a writable folder.
2. Put your own uncompressed `.sfc` or `.smc` files in `roms/`. Filenames can vary. The download includes no ROMs.
3. Run **Mesen3D.exe**. If several cartridges are present, select one in the file picker. To change games, exit the emulator and use the launcher again.

Windows 10 or 11 x64 and Direct3D 11 are required. The release bundles Python and .NET. Optional video playback uses Windows Media Foundation. The executable is unsigned.

**Included pack** • [Chrono Trigger (USA)](packs/chrono-trigger-us/README.md) covers Crono’s house, Leene Square, the bell and Gato’s arena. See the pack guide for the exact cartridge digest, scene names and controls.

| Key | Action |
| --- | --- |
| 1 / 2 | Pack graphics / original graphics |
| Ctrl + H | Switch graphics |
| Ctrl + 0 | Reset the camera |
| Ctrl + G | Take control during a replay |
| Esc | Skip the current cutscene |

## Saves and upgrades

Back up `player/` before upgrading. Extract each new release into a fresh folder. Settings live in `player/settings.json`. The launcher groups default battery saves and save states by cartridge digest under `player/data/<sha256>/Saves/` and `player/data/<sha256>/SaveStates/`. User-configured save locations take precedence.

When upgrading from 0.1.0, run the new launcher once to create the folders. Close the emulator. Copy the matching files from the old `player/Saves/` and `player/SaveStates/` directories to the new cartridge’s folders. Keep your original files. The emulator still uses the ROM filename for save filenames.

## Build from source

Install Python 3.9 or newer, .NET 8 SDK, Visual Studio 2022 with the v143 C++ desktop tools and the Windows SDK. The first build restores NuGet dependencies. Use a short path on Windows.

```powershell
git clone https://github.com/BurguerJohn/Mesen3D.git
cd Mesen3D
.\tools\build.cmd
python launch.py --list
python launch.py --rom "roms/my game.sfc" --check
```

Add your ROM before launching. Use `play.cmd` for a normal start from source. For multiple ROMs use `python launch.py --rom "roms/my game.sfc"`.

## Project layout

| Location | Purpose |
| --- | --- |
| `engine/` | Shared emulator, graphics interfaces and Avalonia UI |
| `launcher/` | Cartridge matching and portable settings |
| `packs/<id>/` | One revision’s assets, source, generators, documentation and tests |
| `tools/` and `tests/` | Shared build, distribution and launcher checks |
| `player/renderers/<id>/` | Compiled renderer for the selected pack |
| `roms/` | Private cartridge files |
| `work/<id>/` | Private drafts, captures and authoring output |

Read [Contributing](CONTRIBUTING.md) to add a game. Mesen3D builds on [Mesen](https://github.com/SourMesen/Mesen2) and the local MesenCE fork. See the [GNU GPL v3 license](LICENSE) and notices in the engine tree. This is an unofficial project. Game names and characters belong to their respective owners.
