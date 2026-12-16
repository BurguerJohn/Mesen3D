# Chrono Trigger (USA)

The graphics pack supports the unheadered 4,194,304-byte USA release with SHA-256 `06d1c2b06b716052c5596aaa0c2e5632a027fee1a9a28439e509f813c30829a9`. A copier header, translation or patch changes the digest. Supply your own ROM in the project’s roms folder.

The bedroom, living room, kitchen, Leene Square, bell and Gato’s arena have enhanced graphics. Other locations use native graphics. Use the arrow keys to move, X to talk or confirm, Z to run or cancel and Enter to start. Ctrl + 7 frames Gato.

## Playing

Start the game normally. The Windows download includes the victory cutscene and excludes demo states and replays. Visit Leene Square, pass the fountain and head west from the bell to find Gato. Wait for Crono's gauge, select Att. and confirm Gato with X. The video plays before the reward. Esc skips it.

Use `--original` for SNES graphics, `--pixel` for 2x pixel art, `--sprites` for sprites only, `--light` to disable supersampling or `--no-blur` to disable depth of field. For local testing, place .mss files in `work/chrono-trigger-us/demos/states/` and .mmo files in `work/chrono-trigger-us/demos/replays/` at the repository root. Use `python launch.py --list` to see available names and `python launch.py --scene NAME` to load one. Ctrl + G takes control during a replay.

## Development

All paths below are relative to this pack unless stated otherwise. Use the [Studio diagnostics workflow](../../tools/studio/README.md#diagnóstico-e-regressão-do-chrono-trigger) from the repository root to build and verify a private candidate. The DLL and compiled shaders must come from the same build. `tools/build.cmd test` puts both in the native work folder. An ordinary `tools/build.cmd` installs both.

### Art review

The [art guide](ART_GUIDE.md) defines the scale, camera, palette, geometry budgets and review procedure. Edit [Crono.blend](blender/models_src/Crono.blend) directly. Its packed albedo and mask feed both Crono meshes through the Studio build. Running the native compiler alone leaves the meshes unchanged.

From the repository root, run `python -m tools.studio build --pack chrono-trigger-us`, then `python -m tools.studio preview-actor --pack chrono-trigger-us --actor Crono`. The Studio uses the trial DLL and its compiled shaders for all six views. Review the result in the bedroom, square and battle before installing.

### Adding a room

1. Declare the runtime files in `pack.json`. Add a unique, stable room ID and WRAM map ID in `studio.json` under `rooms`. Reordering entries does not affect recorded frames. The Studio catalog, Blender studies and compiled renderer share this data. Python generates `room_table.inc` at build time. The DLL has no runtime JSON dependency.
2. Specify the mesh and, for exterior maps, the AO volume. The camera array contains target X and Y, yaw and pitch in degrees, view span and oblique span. Each lamp row gives X, Y, Z and power. The three party slots start at `hero_slot`. Indoor detection uses the eight hexadecimal background words sampled by `RoomRegistry::interior`. Add exterior IDs to `page.rooms` so Studio can read FIR1 snapshots.
3. Select terrain, visual effects, visitors and encounter behavior explicitly. Add any new shader effect flag to `src/room_effects.h` and the registry validator. Write a scenario in `tests/scenarios.json` and keep the corresponding save under the local demos folder.

### Runtime contracts

- `src/scene.h` and `src/FairFrame.h` describe this ROM revision. The 17,176-byte snapshot ABI stays stable. For indoor parties, the two unused tiles at the end of the snapshot can hold a tagged sample. Original solo recordings work without it.
- `PartySystem` tracks the three WRAM party entries. Crono is the supported leader. Missing companion models are marked in amber with their IDs while the scene remains in 3D. A missing leader model or an unsupported battle formation selects native graphics. The journal records the policy and IDs.
- `SceneAssembler`, `CameraDirector`, `CombatSystem` and `GatoDuel` consume the same sample. `cinema.h` handles victory video events. `ReadPackPose` supports legacy studies with 64 or 160 transforms and current studies with 256, optionally followed by eight camera floats.
- MSH3 and MSH4 store 8-bit local joint indices. Each mesh instance has a separate range of 256 matrices in the D3D11 structured buffer at vertex slot t6. The draw offset and instance flags are in b1. The scene constants in b0 hold lighting, AO and contact data. Changing one actor's local joint 5 leaves other instances untouched.
- MSH4 adds an independent UV stream and embedded RGBA8 atlases. A material run carries the lighting role declared in `blender/rig.json`. For MSH3 the loader derives the same runs from the rig once per mesh. The actor role and the skinning indices are independent.
- Session and performance logs are opt-in. The SDK writes one event per change of fallback state, a count on exit for multi-frame runs, each new identifier once and a timing summary every 120 rendered frames plus any remaining samples on release.

Run Blender 5.2 in background mode with factory settings and the script `blender/models/build_house.py` or `blender/fair/build_fair.py`. The scripts regenerate tracked assets and save editable scenes to `work/chrono-trigger-us/blender/` at the repository root. Use a clean checkout and review changes before staging. Export edited house scenes with `blender/models/export_overrides.py`. Keep bedroom.mesh, living-room.mesh and actors.mesh together under the ignored overrides folder. Launch with `--edited`.

Run the following from the repository root.

```powershell
python packs/chrono-trigger-us/tests/test_assets.py
python launch.py --check
python packs/chrono-trigger-us/tests/test_release.py work/Mesen3D-win-x64.zip "roms/my game.sfc"
```

The release test checks the contents and launches a validation with a temporary ROM copy. With the local battle and awakening states and fair and tour replays, it also tests playback and verifies that emulation resumes after the victory cutscene.
