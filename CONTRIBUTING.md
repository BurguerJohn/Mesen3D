# Contributing to Mesen3D

Start with the [Windows build](README.md#build-and-extend). Use a separate branch for each change. Include the affected cartridge revision, the scene name and a way to reproduce the issue in your pull request. Keep ROMs, personal saves, credentials, recordings and draft assets out of Git. Only submit work you can share.

## Add a cartridge

1. Put the uncompressed cartridge in `roms/`. Run `Get-FileHash -Algorithm SHA256 -LiteralPath 'roms/example.sfc'`.
2. Create `packs/<game>-<region>-<revision>/pack.json`. Give each digest its own directory. This example registers a native renderer. Replace the example digest and title.

```json
{
  "title": "Example (USA)",
  "sha256": "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef",
  "renderer": "native",
  "states": [],
  "replays": []
}
```

3. List curated scene IDs in `states` and supply `states/<id>.mss`. For input movies, use `replays` and `game/<id>.mmo`. IDs accept lowercase ASCII letters, digits, hyphens and underscores. State and replay IDs must be distinct within the pack. Review each demo for private metadata and add narrow exceptions to .gitignore for any approved files.
4. Run `python iniciar.py --list` and `python iniciar.py --rom "roms/example.sfc" --check`. Launch the game and verify its native fallback. For multiple matching scenes, select a ROM explicitly.

`launcher/catalog.py` handles identity and scene lookup. A new native pack can reuse these facilities immediately. A new enhanced renderer needs a renderer key in the catalog, a configuration function in `launcher/app.py` and native code to interpret that game's data. The `chrono` renderer reads addresses specific to Chrono Trigger USA. Verify those addresses before enabling it on any other revision.

## Work on Chrono Trigger

- The supported states are `acordar`, `quarto`, `sala`, `cozinha`, `praca`, `gato` and `luta`. The input movies are `passeio` and `feira`. Run `python iniciar.py --scene feira` to replay the fair.
- `engine/Core/SNES/HouseFrame.h` and `FairFrame.h` define the frame snapshots. `diorama/src/runtime.h` drives the scene. `duelo.h` poses the fighters. `cinema.h` reports the victory edge and handles playback. The main window owns pause and resume.
- Run `diorama/native.cmd` after changing the native renderer and `diorama/shaders.cmd` after changing HLSL. The pack includes compiled shaders. Close Mesen before replacing loaded libraries.
- Blender generators live in `diorama/modelos/fabricar.py` and `diorama/feira/construir.py`. Run the generators in Blender background mode with factory settings. They write editable projects to `work/blender/` and regenerate tracked game assets. Review changes before staging. Use `packs/chrono-trigger-us/edicao/` for private mesh overrides with `--edited`. Provide quarto.mesh, sala.mesh and atores.mesh together.
- `python iniciar.py --capture` writes local traces under `work/captures/`. Keep working files in `work/`. The root ignore rule requires explicitly opting in new top-level paths.

## Checks and distribution

Run `python -m unittest discover -s tests -v` without a ROM. For a real rendering check, run `python iniciar.py --scene luta --verify-video` with your own cartridge. It opens Mesen briefly and writes the original dimensions and the final frame under player.

Build Windows packages from a clean checkout. After `tools/build.cmd`, install PyInstaller into the Python environment, then run `python tools/package.py`. This produces a standalone launcher, a self-contained .NET player, a ZIP and a SHA-256 checksum in work. Packaging reads the list of tracked pack paths from Git. Inspect the archive before publishing.

```powershell
python tools/test_release.py work/Mesen3D-win-x64.zip "roms/your-game.sfc"
```

The Windows test extracts the archive into a temporary folder, copies the supplied USA cartridge under a new name, checks both renderers, runs a replay and waits for the victory movie and the next emulated frames. It does not use your existing player settings or saves.
