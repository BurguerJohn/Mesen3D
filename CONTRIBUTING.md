# Contributing to Mesen3D

Keep every game-specific change inside one folder under `packs/`. Each revision has its own directory, manifest and SHA-256. The shared launcher discovers packs at startup. The build finds their native build scripts automatically. No list of supported titles is maintained in the shared code.

## Register a cartridge

1. Add your own uncompressed cartridge to `roms/`. Run `Get-FileHash -Algorithm SHA256 -LiteralPath 'roms/example.sfc'`.
2. Create `packs/example-us/pack.json`. Use a short identifier with lowercase ASCII letters, digits, hyphens or underscores. Replace the example title and digest.
3. Run `python launch.py --list` and `python launch.py --rom "roms/example.sfc" --check`. Confirm the reported title. Launch the game and test original graphics before developing replacements.

```json
{
  "title": "Example (USA)",
  "sha256": "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef",
  "renderer": "native",
  "assets": [],
  "states": [],
  "replays": []
}
```

## Organize the pack

| Path inside the pack | Contents |
| --- | --- |
| `README.md` | Supported release, controls and development notes |
| `assets/` | Runtime files listed by filename in assets |
| `states/<id>.mss` | Curated demo states listed in states |
| `replays/<id>.mmo` | Input recordings listed in replays |
| `videos/` | Optional MP4 named by the victory field |
| `pixel/` | Optional 2x sprite and background data when pixel is true |
| `src/` | Game-specific memory interpretation, rendering and shader code |
| `blender/` | Source generators and animation tracks |
| `tools/` and `tests/` | Per-game builds, validators and regression tests |

Scene IDs must be unique within a pack. Different games can reuse them. Select a cartridge explicitly when two files match the same scene. Keep private drafts under `work/<id>/` and mesh overrides inside the ignored `packs/<id>/overrides/` folder. Review demo files for private metadata and add narrow ignore exceptions for approved files. Keep ROMs, personal saves and credentials out of the repository.

## Add enhanced rendering

Set renderer to `plugin` and add a trusted `tools/build.cmd` under the pack. It must create `player/renderers/<id>/renderer.dll`. Use the shared snapshot and callback types in `engine/Core/SNES/PackFrame.h`. Implement the exports IdentifyScene, SampleScene, ScrollScene, DrawPack and ReleasePack. Copy only the values needed for the frame. Never retain pointers into live emulator memory.

The native host loads modules from the installed renderer directory. The launcher supplies the active pack through M3D_ASSET_ROOT. A pack that declares a victory clip also supplies TakeVictory, StartFilm, UpdateFilm and EndFilm. The UI owns playback and pause handling. Keep game-specific triggers and offsets in the pack. Follow the existing pack for an example of each export.

## Test and package

From a clean checkout, run `tools/build.cmd` and `python -m unittest discover -s tests -v`. Run each affected pack’s own checks as described in its README. Include the cartridge revision, scene and reproduction steps in your pull request. Only contribute files you can share.

To create a Windows archive, install PyInstaller in your Python environment and run `python tools/package.py` after building. The tool reads tracked runtime paths from Git, adds the compiled renderer for each plugin and writes the ZIP and SHA-256 file under work. Inspect both the Git diff and the archive before publishing.
