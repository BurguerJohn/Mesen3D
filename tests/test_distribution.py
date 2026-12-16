"""Keep developer data and private captures out of both Windows pack layouts."""
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch
import zipfile

from tools import package
from sdk import msh4


class Distribution(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.folder = self.root / "packs/sample"
        self.folder.mkdir(parents=True)
        (self.folder / "pack.json").write_text(
            '{"renderer":"plugin", "assets":["demo.mq3","font.mqi"], "victory":"end.mp4"}')
        self.target = self.root / "bundle.zip"

    def test_developer_files_skipped_and_plugin_and_film_included(self):
        paths = ["packs/sample/" + name for name in (
            "pack.json", "assets/demo.mq3", "assets/font.mqi", "videos/end.mp4",
            "studio.json", "tools/frame.cmd", "blender/frame_scene.py", "states/home.mss",
            "replays/tour.mmo", "overrides/actor.mesh", "blender/models_src/Actor.blend",
            "blender/models_src/Actor.glb", "assets/source.BLEND1", "assets/new.fbx")]
        with patch.object(package, "ROOT", self.root):
            entries = list(package.pack_files(paths))
        self.assertEqual({name for _, name in entries}, {
            "packs/sample/pack.json", "packs/sample/assets/demo.mq3", "packs/sample/assets/font.mqi",
            "packs/sample/videos/end.mp4", "player/renderers/sample/renderer.dll"})
        entries.append((self.root / "hostfxr.dll", "player/hostfxr.dll"))
        for path, name in entries:
            if not path.exists():
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(b"example")
        package.write_archive(self.target, entries)
        with zipfile.ZipFile(self.target) as archive:
            self.assertEqual(set(archive.namelist()), {name for _, name in entries})
        with self.assertRaises(KeyError):
            package.write_archive(self.target, [(p, n) for p, n in entries if not n.endswith(".mqi")])

    def test_private_files_rejected_even_when_explicitly_supplied(self):
        source = self.folder / "pack.json"
        for private in ("work/run/preview.png", "tools/studio/a.py", "roms/game.SFC",
                        "packs/sample/studio.json", "video.objbin", "test.blend", "poses.gz",
                        "hero.BLEND1", "models_src/hero.mesh", "character.GLB", "scene.fbx"):
            with self.subTest(path=private), self.assertRaisesRegex(ValueError, "Private file"):
                package.write_archive(self.target, [(source, "player/hostfxr.dll"), (source, private)])

    def test_msh4_runtime_atlas_is_embedded_and_checked_inside_zip(self):
        import struct
        manifest = self.folder/"pack.json"
        manifest.write_text('{"renderer":"plugin","assets":["hero.mesh"]}')
        texture = msh4.Atlas(1, 1, bytes([89, 120, 70, 255]), bytes([10, 60, 220, 255]))
        vertex = struct.pack("<9f4BI", 0, 0, 0, 0, 0, 1, 0, 0, 0, 255, 255, 255, 10, 1)
        mesh = self.folder/"hero.mesh"
        mesh.write_bytes(msh4.HEADER.pack(b"MSH4", 1, 3) + vertex + bytes(12) +
                         msh4.encode(bytes(8), [(3, 3, 1)], [texture], 1, 3))
        entries = [(manifest, "packs/sample/pack.json"), (mesh, "packs/sample/assets/hero.mesh"),
                   (manifest, "player/hostfxr.dll")]
        package.write_archive(self.target, entries)
        with zipfile.ZipFile(self.target) as archive:
            self.assertEqual(mesh.read_bytes(), archive.read("packs/sample/assets/hero.mesh"))
        mesh.write_bytes(mesh.read_bytes()[:-1])
        with self.assertRaisesRegex(ValueError, "MSH4"):
            package.write_archive(self.target, entries)
