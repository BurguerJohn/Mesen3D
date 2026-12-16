import hashlib
import json
import os
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch
import zipfile

from launcher.app import configuration, launch, parser, replay
from launcher.catalog import Library, catalog, select
from launcher.runtime import LaunchOptions, Player, Session


class Cartridges(unittest.TestCase):
    def setUp(self):
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.folder = self.root / "roms"
        self.folder.mkdir()
        self.pack = self.root / "packs/test"
        self.pack.mkdir(parents=True)
        self.data = b"synthetic test data"
        self.manifest = dict(title="Example", renderer="native", states=["intro"],
                             sha256=hashlib.sha256(self.data).hexdigest())
        self.save()

    def save(self):
        (self.pack / "pack.json").write_text(json.dumps(self.manifest))

    def test_empty_and_ignored_files(self):
        (self.folder / "README.md").touch()
        with self.assertRaisesRegex(ValueError, "uncompressed"):
            select(self.root)

    def test_selection_by_content(self):
        renamed = self.folder / "random name.SMC"
        renamed.write_bytes(self.data)
        self.assertEqual(select(self.root)[1].title, "Example")
        wrong = self.folder / "Example.sfc"
        wrong.write_bytes(b"wrong")
        with self.assertRaisesRegex(ValueError, "Multiple"):
            select(self.root)
        self.assertEqual(select(self.root, scene="intro")[0], renamed)
        self.assertIsNone(select(self.root, wrong)[1])
        with self.assertRaisesRegex(ValueError, "No matching"):
            select(self.root, wrong, "intro")

    def test_private_demos_are_optional(self):
        self.manifest["states"] = []
        self.save()
        rom = self.folder / "game.sfc"
        rom.write_bytes(self.data)
        self.assertEqual(select(self.root)[1].states, ())
        state = self.root / "work/test/demos/states/intro.mss"
        state.parent.mkdir(parents=True)
        state.write_bytes(b"demo")
        _, pack = select(self.root, scene="intro")
        env = configuration(self.root, rom, pack, parser().parse_args(["--scene", "intro"]))
        self.assertEqual(Path(env["M3D_START_STATE"]), state.resolve())
        self.assertNotIn("M3D_START_STATE", configuration(self.root, rom, pack, parser().parse_args([])))

    def test_second_pack_and_duplicate_hash(self):
        second = self.root / "packs/second"
        second.mkdir()
        file = second / "pack.json"
        file.write_text(json.dumps(self.manifest))
        with self.assertRaisesRegex(ValueError, "duplicate"):
            catalog(self.root / "packs")
        file.write_text(json.dumps(dict(self.manifest, title="Other", sha256=hashlib.sha256(b"x").hexdigest())))
        (self.folder / "other.sfc").write_bytes(b"x")
        self.assertEqual(select(self.root)[1].root, second)

    def test_invalid_manifest_paths(self):
        self.manifest["states"] = ["../file"]
        self.save()
        with self.assertRaises(ValueError):
            catalog(self.root / "packs")

    def test_two_plugins_with_identical_scene_names_are_isolated(self):
        roots = []
        for index, name in enumerate(("test", "second")):
            pack = self.root / "packs" / name
            rom = self.folder / (name + ".sfc")
            rom.write_bytes(bytes([index]))
            manifest = dict(self.manifest, renderer="plugin", victory="win.mp4",
                            assets=["world.mesh"], sha256=hashlib.sha256(rom.read_bytes()).hexdigest())
            for sub in ("assets", "states", "videos"):
                (pack / sub).mkdir(parents=True)
            for path in ("assets/world.mesh", "states/intro.mss", "videos/win.mp4"):
                (pack / path).write_bytes(rom.read_bytes())
            (pack / "pack.json").write_text(json.dumps(manifest))
            roots.append((rom, pack))
        with self.assertRaisesRegex(ValueError, "Multiple"):
            select(self.root, scene="intro")
        saves = set()
        for rom, root in roots:
            path, pack = select(self.root, rom, "intro")
            env = configuration(self.root, path, pack, parser().parse_args(["--scene", "intro"]))
            self.assertEqual(env["M3D_RENDERER"], root.name)
            self.assertEqual(Path(env["M3D_ASSET_ROOT"]), root)
            self.assertEqual(Path(env["M3D_START_STATE"]), root / "states/intro.mss")
            self.assertEqual(Path(env["M3D_VICTORY_VIDEO"]), root / "videos/win.mp4")
            saves.add(env["M3D_DATA"])
        self.assertEqual(len(saves), 2)
        (roots[1][1] / "assets/world.mesh").unlink()
        rom, pack = select(self.root, roots[1][0])
        with self.assertRaisesRegex(ValueError, "Missing or empty asset"):
            configuration(self.root, rom, pack, parser().parse_args([]))

    def test_native_ignores_inherited_pack(self):
        cartridge = self.folder / "test.sfc"
        cartridge.write_bytes(self.data)
        with patch.dict(os.environ, M3D_DIORAMA="1", M3D_ASSET_ROOT="wrong"):
            env = configuration(self.root, cartridge, None, parser().parse_args([]))
        self.assertEqual([key for key in env if key.startswith("M3D_")], ["M3D_DATA"])

    def test_mismatched_replay(self):
        rom = self.folder / "test.sfc"
        rom.write_bytes(self.data)
        path = self.pack / "bad.mmo"
        with zipfile.ZipFile(path, "w") as out:
            for name in ("GameSettings.txt", "SaveState.mss", "Input.txt"):
                out.writestr(name, "invalid")
        with self.assertRaisesRegex(ValueError, "does not match"):
            replay(path, rom)

    def test_pack_selector_is_independent_of_filename(self):
        rom = self.folder / "renamed.sfc"
        rom.write_bytes(self.data)
        (self.folder / "other.sfc").write_bytes(b"other game")
        game = Library(self.root).select(pack_id="test")
        self.assertEqual(game.path, rom)
        self.assertEqual(game.id, "test")
        options = parser().parse_args(["--pack", "test", "--check"])
        with patch("builtins.print"):
            self.assertEqual(launch(self.root, options), 0)
        self.assertFalse((self.root / "player").exists())
        with self.assertRaisesRegex(ValueError, "matching ROM"):
            Library(self.root).select(self.folder / "other.sfc", pack_id="test")

    def test_local_state_with_spaces_does_not_break_the_catalog(self):
        folder = self.root / "work/test/demos/states"
        folder.mkdir(parents=True)
        (folder / "Slot 2.mss").touch()
        (folder / "valid_name.mss").touch()
        self.assertEqual(next(iter(catalog(self.root / "packs").values())).states,
                         ("intro", "valid_name"))

    def test_manifest_arrays_and_case_collisions(self):
        for invalid in ({"states": "intro"}, {"assets": ["X.bin", "x.bin"]}, {"pixel": 1},
                        {"assets": ["../bad.bin"]}, {"victory": 7}, {"states": ["a", "a"]}):
            with self.subTest(invalid=invalid), self.assertRaises(ValueError):
                (self.pack / "pack.json").write_text(json.dumps(dict(self.manifest, **invalid)))
                catalog(self.root / "packs")

    def test_player_preserves_settings_and_prepares_only_this_save_root(self):
        (self.folder / "game.sfc").write_bytes(self.data)
        game = Library(self.root).select()
        player = Player(self.root)
        player.folder.mkdir()
        settings = player.folder / "settings.json"
        settings.write_bytes(b"personal")
        session = Session(self.root, game, LaunchOptions())
        player.prepare(session.environment())
        self.assertEqual(settings.read_bytes(), b"personal")
        data = player.folder / "data" / game.sha256
        self.assertTrue((data / "Saves").is_dir())
        self.assertTrue((data / "SaveStates").is_dir())

    def test_user_selected_state_does_not_require_a_named_scene(self):
        state = self.root / "Slot 3.mss"
        state.write_bytes(b"state")
        (self.folder / "game.sfc").write_bytes(self.data)
        game = Library(self.root).select()
        args = LaunchOptions(state=state, original=True)
        env = Session(self.root, game, args).environment()
        self.assertEqual(Path(env["M3D_START_STATE"]), state)
        self.assertNotIn("M3D_RENDERER", env)
