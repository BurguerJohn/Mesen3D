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
from launcher.chrono import validate_scene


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

    def test_native_ignores_inherited_pack(self):
        with patch.dict(os.environ, CT_DIORAMA="1", CT_ASSET_ROOT="wrong"):
            env = configuration(self.root, self.folder / "test.sfc", None, parser().parse_args([]))
        self.assertFalse(any(key.startswith("CT_") for key in env))

    def test_mismatched_replay(self):
        rom = self.folder / "test.sfc"
        rom.write_bytes(self.data)
        path = self.pack / "bad.mmo"
        with zipfile.ZipFile(path, "w") as out:
            for name in ("GameSettings.txt", "SaveState.mss", "Input.txt"):
                out.writestr(name, "invalid")
        with self.assertRaisesRegex(ValueError, "does not match"):
            replay(path, rom)


class IncludedPack(unittest.TestCase):
    def test_assets_and_modes(self):
        pack = next(p for p in catalog(ROOT / "packs").values() if p.root.name == "chrono-trigger-us")
        validate_scene(pack.root)
        self.assertTrue((pack.root / "videos" / pack.victory).is_file())
        for name in pack.states:
            args = parser().parse_args(["--scene", name])
            env = configuration(ROOT, None, pack, args)
            self.assertEqual(Path(env["CT_ASSET_ROOT"]), pack.root)
            self.assertEqual(Path(env["CT_START_STATE"]).stem, name)
            self.assertTrue(Path(env["CT_VICTORY_VIDEO"]).is_file())
        for name in pack.replays:
            with zipfile.ZipFile(pack.root / "game" / (name + ".mmo")) as archive:
                self.assertIsNone(archive.testzip())
                self.assertEqual(set(archive.namelist()), {"Input.txt", "SaveState.mss", "GameSettings.txt", "MovieInfo.txt"})
        pixel = configuration(ROOT, None, pack, parser().parse_args(["--pixel"]))
        self.assertIn("CT_DECOR", pixel)
        self.assertNotIn("CT_DIORAMA", pixel)
        native = configuration(ROOT, None, pack, parser().parse_args(["--original"]))
        self.assertNotIn("CT_DIORAMA", native)
