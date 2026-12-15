# Chrono Trigger (USA)

The graphics pack supports the unheadered 4,194,304-byte USA release with SHA-256 `06d1c2b06b716052c5596aaa0c2e5632a027fee1a9a28439e509f813c30829a9`. A copier header, translation or patch changes the digest. Supply your own ROM in the project’s roms folder.

The bedroom, living room, kitchen, Leene Square, bell and Gato’s arena have enhanced graphics. Other locations use native graphics. Use the arrow keys to move, X to talk or confirm, Z to run or cancel and Enter to start. Ctrl + 7 frames Gato.

## Scenes

Run `.\Mesen3D.exe --scene battle` from the Windows download or `python launch.py --scene battle` from source. In battle, wait for Crono’s gauge, select Att. and confirm Gato with X. The victory clip plays before the reward. Esc skips it.

| Scene | Starting point |
| --- | --- |
| awakening | Opening sequence |
| bedroom | Crono’s room after the conversation |
| living-room | Downstairs |
| kitchen | After talking to Gina |
| square | Entrance to Leene Square |
| gato | Gato’s challenge |
| battle | Start of the battle |
| tour | Replay from the bedroom to the kitchen |
| fair | Replay through the fair and Gato’s arena |

Use `--original` for SNES graphics, `--pixel` for 2x pixel art, `--sprites` for sprites only, `--light` to disable supersampling or `--no-blur` to disable depth of field. Press Ctrl + G during a replay to take control.

## Development

All paths below are relative to this pack unless stated otherwise. The addresses in `src/scene.h` and `src/FairFrame.h` apply only to this revision. The renderer reads the frame snapshots in `src/runtime.h`. The battle poses and victory detection live in `src/duel.h` and `src/cinema.h`. Use `tools/build.cmd` for the renderer and `tools/shaders.cmd` for HLSL changes.

Run Blender 5.2 in background mode with factory settings and the script `blender/models/build_house.py` or `blender/fair/build_fair.py`. The scripts regenerate tracked assets and save editable scenes to `work/chrono-trigger-us/blender/` at the repository root. Use a clean checkout and review changes before staging. Export edited house scenes with `blender/models/export_overrides.py`. Keep bedroom.mesh, living-room.mesh and actors.mesh together under the ignored overrides folder. Launch with `--edited`.

Run the following from the repository root.

```powershell
python packs/chrono-trigger-us/tests/test_assets.py
python launch.py --scene battle --verify-video
python packs/chrono-trigger-us/tests/test_release.py work/Mesen3D-win-x64.zip "roms/my game.sfc"
```

The release test uses a temporary copy of your ROM, checks both renderers, exercises a replay, finishes the battle and verifies that emulation resumes after the cutscene.
