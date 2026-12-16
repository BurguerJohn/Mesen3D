"""Check all assets for the USA release."""
from pathlib import Path
import sys
import unittest
import zipfile

PACK = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(PACK.parents[1]), str(PACK / "tools")]
from validate import validate_scene
from launcher.app import ROOT, configuration, parser
from launcher.catalog import catalog, demos


class IncludedPack(unittest.TestCase):
    def test_assets_and_modes(self):
        pack = next(p for p in catalog(ROOT / "packs").values() if p.root.name == "chrono-trigger-us")
        validate_scene(pack.root)
        self.assertTrue((pack.root / "videos" / pack.victory).is_file())
        env = configuration(ROOT, None, pack, parser().parse_args([]))
        self.assertTrue(Path(env["M3D_VICTORY_VIDEO"]).is_file())
        self.assertNotIn("M3D_START_STATE", env)
        self.assertNotIn("M3D_MOVIE", env)
        for name in pack.states:
            args = parser().parse_args(["--scene", name])
            env = configuration(ROOT, None, pack, args)
            self.assertEqual(Path(env["M3D_ASSET_ROOT"]), pack.root)
            self.assertEqual(Path(env["M3D_START_STATE"]).stem, name)
            self.assertTrue(Path(env["M3D_VICTORY_VIDEO"]).is_file())
        for name in pack.replays:
            with zipfile.ZipFile(demos(pack.root) / "replays" / (name + ".mmo")) as archive:
                self.assertIsNone(archive.testzip())
                self.assertEqual(set(archive.namelist()), {"Input.txt", "SaveState.mss", "GameSettings.txt", "MovieInfo.txt"})
        pixel = configuration(ROOT, None, pack, parser().parse_args(["--pixel"]))
        self.assertIn("M3D_DECOR", pixel)
        self.assertNotIn("M3D_DIORAMA", pixel)
        native = configuration(ROOT, None, pack, parser().parse_args(["--original"]))
        self.assertNotIn("M3D_DIORAMA", native)


if __name__ == "__main__":
    unittest.main()
