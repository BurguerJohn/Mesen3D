# The Magical Quest Starring Mickey Mouse (USA, Rev 1)

This pack matches an uncompressed 1,048,576-byte SNES cartridge with SHA-256 `b6778fd2ba0dbe967c1a2c015e1ba89ec8c3b151757cdc7019baf17792b5aff9`. Provide your own cartridge. The pack draws the four Treetops areas, including the boss. Other scenes and transitions can use the original SNES output. The cartridge still runs game logic and input.

From the checkout, use `python launch.py --pack magical-quest-us-r1` or [play.cmd](play.cmd). The shortcut loads your private `treetops.mss` when available and otherwise boots the ROM. Use `--original` to start in SNES mode. Cameras 0, 2 and 3 change the angle.

## Development

[Estúdio Mesen3D](../../tools/studio/README.md) supports captures, A/B comparisons and isolated character edits. To start at a known scene, add local states to `work/magical-quest-us-r1/demos/states/`. Suggested names such as `walk` and `swat` refer to local files only.

```powershell
python -m tools.studio doctor --pack magical-quest-us-r1
python -m tools.studio build --pack magical-quest-us-r1 --blender stage
python -m tools.studio ab --scene walk --frames 120 --step 6 --inputs right
```

The generator in `blender/stage.py` builds the full set of meshes and placements. The UI atlas comes from `tools/lettering.py`. Running those scripts directly replaces the corresponding pack assets. Test exports from the studio use a separate workspace. Use `python packs/magical-quest-us-r1/tools/validate.py` to check both formats and `packs\magical-quest-us-r1\tools\build.cmd test` for the native selection tests.

`src/game.h` reads revision-specific memory. `src/pose.h` solves the hero's joints. The Blender study tool invokes the same C++ scene assembly as the renderer through `tools/frame.cpp`, then reads the visible instance and joint buffers in `blender/frame_scene.py`.
