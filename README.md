# Mesen3D

Mesen3D is a Windows x64 fork of Mesen with optional graphics packs for specific cartridges. The emulator runs your game. The renderer reads each frame and builds a 3D scene in supported locations. The first pack covers Crono's house, Leene Square, the bell and Gato's arena in Chrono Trigger (USA). Other locations use the SNES graphics.

## Play on Windows

1. Download [Mesen3D-win-x64.zip](https://github.com/BurguerJohn/Mesen3D/releases/latest/download/Mesen3D-win-x64.zip) and extract the whole archive to a writable folder.
2. Put your own uncompressed SNES cartridge image in `roms/`. Keep the extension `.sfc` or `.smc`. You can rename the file.
3. Open **Mesen3D.exe**. With multiple files, choose a cartridge in the file picker. To switch games, close Mesen and reopen the launcher so it can select the right pack.

Use Windows 10 or 11 x64 with Direct3D 11. The Windows download includes the launcher and .NET runtime. The optional victory video uses Windows Media Foundation. The package includes no ROM. Save data and settings stay in `player/`. Back up that folder before upgrading.

The launcher matches the SHA-256 of the entire file. The included pack needs the 4,194,304-byte, unheadered USA release with digest `06d1c2b06b716052c5596aaa0c2e5632a027fee1a9a28439e509f813c30829a9`. A translation, patch, copier header or different revision changes the digest. Unmatched games run with native graphics. The launcher never patches or renames the original file.

## Controls

| Key | Action |
| --- | --- |
| Arrow keys | Move or select |
| X / Z | Confirm or talk / cancel or run |
| Enter | Start |
| 1 / 2 | Pack graphics / original SNES graphics |
| Ctrl + H | Toggle graphics |
| Ctrl + 0 | Reset camera |
| Ctrl + 7 | Frame Gato |
| Ctrl + G | Take control during a replay |
| Esc | Skip the victory video |

In a terminal inside the extracted folder, run `.\Mesen3D.exe --scene luta` to start in Gato's arena. Wait for Crono's gauge, select Att. and confirm with X. The victory clip runs once before the reward. Use `--light` to disable supersampling or `--original` for native video.

## Build and extend

Use a short checkout path on Windows. Install Python 3.9 or newer, .NET 8 SDK, Visual Studio 2022 with Desktop development with C++ (v143) and a Windows SDK. The first build restores NuGet dependencies.

```powershell
git clone https://github.com/BurguerJohn/Mesen3D.git
cd Mesen3D
.\tools\build.cmd
python iniciar.py --list
python iniciar.py --scene luta
```

Add your ROM to `roms/` before launching. Double-click `play.cmd` for a normal start from source. Use `python iniciar.py --rom "roms/my game.sfc" --check` to validate a specific cartridge and its assets. Check the reported title for a match.

| Directory | Contents |
| --- | --- |
| `engine/` | Emulator core, Windows backends and Avalonia UI |
| `diorama/src/` | Direct3D renderer, scene logic, media playback and HLSL |
| `diorama/modelos/`, `diorama/feira/` | Blender generators and animation tracks |
| `launcher/` | Cartridge matching, renderer configuration and portable defaults |
| `packs/<id>/` | One manifest and runtime assets per cartridge revision |
| `roms/` | Your local cartridge files |
| `work/` | Private drafts, Blender projects, recordings and build artifacts |
| `player/` | Local executable, configuration and saves |
| `tools/`, `tests/` | Build, distribution and regression checks |

See [Contributing](CONTRIBUTING.md) for pack registration, scene names, testing and release instructions. The code is based on [Mesen](https://github.com/SourMesen/Mesen2) and the local MesenCE fork. See the [GNU GPL v3 license](LICENSE) and the notices in the engine tree. This is an unofficial project. Game names and characters belong to their respective owners.
