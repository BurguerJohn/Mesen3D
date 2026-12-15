import hashlib
import json
import os
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch
import zipfile

from launcher.app import ROOT, configuration, parser, replay
from launcher.catalog import catalog, select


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
