"""Exercise a real Blender source, compiler, HLSL and DLL with no ROM or running player."""
import os
from pathlib import Path
import struct
import tempfile
import unittest

import numpy as np
from PIL import Image

from launcher.catalog import Cartridge, Pack, digest
from sdk.blender.formats import Bundle, Rig
from tools.studio.preview import ActorPreview, preview_model
from tools.studio.project import Builder, Project, blender_executable, read_json, run, write_json

ROOT = Path(__file__).resolve().parents[1]
PACK = ROOT / "packs/chrono-trigger-us"


class PreviewAssemblies(unittest.TestCase):
    def test_every_visitor_part_resolves_to_the_same_character(self):
        rig = Rig(PACK)
        groups = read_json(PACK / "studio.json")["preview"]["assemblies"]
        for room, mesh in [(3, "square"), (4, "bell")]:
            data = (PACK / f"assets/visitors{room}.bin").read_bytes()
            for slot, root, *_ in struct.iter_unpack("<II5f", data):
                head = 64 + 6 * ((root - 20) // 3)
                if room == 4 and slot == 13:
                    parts = [root, head]
                    joints = {root, head, head + 1}
                else:
                    parts = [root, root + 1, root + 2, head]
                    joints = set(parts) | set(range(head, head + 6))
                names = [f"{mesh}-actor-{j}" for j in parts]
                for name in names:
                    model, pieces = preview_model(rig, rig.model(name), groups)
                    self.assertEqual(pieces, names)
                    self.assertEqual(model.joints["head"], head)
                    self.assertEqual(set(model.joints.values()), joints)
                self.assertEqual(rig.model(names[0]).joints, {"root": root})
        hero = rig.model("Crono")
        self.assertIs(preview_model(rig, hero, groups)[0], hero)

    def test_reject_mixed_duplicate_or_invalid_parts(self):
        rig = Rig(PACK)
        name = "square-actor-20"
        for other, head in [("bell-actor-20", 20), (name, 20), ("square-actor-21", 65)]:
            with self.assertRaises(ValueError):
                preview_model(rig, rig.model(name), [{"parts": [name, other], "head": head}])


@unittest.skipUnless(os.name == "nt", "O renderizador requer D3D11.")
class NativePreview(unittest.TestCase):
    def test_editable_hero_both_bundles_and_real_d3d11_views(self):
        try:
            blender = blender_executable()
        except ValueError:
            self.skipTest("Blender indisponível.")
        pack = Pack.read(PACK / "pack.json")
        game = Cartridge(Path("unused.sfc"), pack.sha256, pack)
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            builder = Builder(Project(ROOT, game), lambda _: None)
            copy = builder._mirror(root)
            rig = Rig(copy)
            self.assertTrue((copy / "blender/models_src/Crono.blend").is_file())
            original = Bundle(copy / "assets/actors.mesh")
            run([blender, "--background", "--factory-startup", "--offline-mode", "--disable-autoexec",
                 "--python-exit-code", "1", "--python", root / "sdk/blender/build_sources.py",
                 "--", copy, "--assets", "actors.mesh", "crono.mesh"], copy)
            project = Project(root, game)
            stage = project.builds / "20000101-000000-000000"
            stage.mkdir(parents=True)
            builder._compile(root, copy, stage)
            write_json(stage / "build.json", {"sha256": pack.sha256})
            house = Bundle(stage / "assets/actors.mesh")
            field = Bundle(stage / "assets/crono.mesh")
            for name in ("Gina", "Cat"):
                actor = rig.model(name)
                before, after = original.extract(actor), house.extract(actor)
                np.testing.assert_array_equal(before.vertices, after.vertices)
                np.testing.assert_array_equal(before.faces, after.faces)
            hero = field.extract(rig.model("Crono"))
            local = house.extract(rig.model("Crono-house"))
            self.assertTrue(4_000 <= len(hero.faces) <= 12_000)
            self.assertFalse({17, 18}.intersection(local.owners))
            self.assertTrue({4, 16, 17, 18, 59, 60, 61}.issubset(hero.owners))
            for part in (hero, local):
                self.assertIsNotNone(part.texcoords)
                self.assertTrue((part.vertices["joint"] > 255).any())
                self.assertTrue(all(part.surfaces[i].role == 3 for i in np.unique(part.slots)))
                # UVs on the caps and the ends of the hair must stay paintable.
                uv = part.texcoords[part.faces].astype(np.float64) * 1024
                areas = np.abs(np.linalg.det(uv[:, 1:] - uv[:, :1])) * .5
                self.assertGreaterEqual(areas.min(), 1., "Crono · face sem área suficiente no atlas")
                corners = part.vertices["p"][part.faces]
                edges = corners[:, 1:] - corners[:, :1]
                self.assertTrue((np.linalg.norm(np.cross(edges[:, 0], edges[:, 1]), axis=1) > 0).all())
                np.testing.assert_allclose(np.linalg.norm(part.vertices["normal"], axis=1), 1., atol=1e-5)
            self.assertEqual({hero.surfaces[i].atlas for i in np.unique(hero.slots)},
                             {local.surfaces[i].atlas for i in np.unique(local.slots)})

            preview = ActorPreview(project, lambda _: None)
            path = preview.render("Crono")
            report = read_json(path.with_suffix(".json"))
            self.assertEqual(report["backend"], "D3D11")
            self.assertEqual(report["renderer_sha256"], digest(stage / "renderer.dll"))
            self.assertEqual(report["shaders"]["ScenePS.cso"], digest(stage / "assets/ScenePS.cso"))
            self.assertEqual(report["actor"]["format"], "MSH4")
            self.assertEqual(report["actor"]["atlases"], [[1024, 1024, True]])
            self.assertEqual(report["actor"]["triangles"], len(hero.faces))
            self.assertEqual(len({v["sha256"] for v in report["views"]}), 6)
            self.assertIsNone(report["sprite"])
            with Image.open(path) as board:
                self.assertEqual(board.size, (2400, 1560))
                board.verify()
            for view in report["views"]:
                with Image.open(path.parent / view["file"]) as image:
                    self.assertEqual(image.size, (960, 960))
                    self.assertEqual(list(image.getbbox()), view["bounds"])
                    self.assertGreater(image.getchannel("A").histogram()[-1], 1000)
                    if view["id"] != "face":
                        left, top, right, bottom = image.getbbox()
                        self.assertTrue(0 < left < right < image.width and 0 < top < bottom < image.height)

            comparison = preview.render("Gato")
            report = read_json(comparison.with_suffix(".json"))
            self.assertEqual(report["reference"]["name"], "Crono")
            self.assertEqual(report["views"][-1]["id"], "reference")
            self.assertTrue((comparison.parent / "reference.png").is_file())

            visitor = preview.render("square-actor-100")
            report = read_json(visitor.with_suffix(".json"))
            self.assertEqual(report["detail"], "face")
            self.assertGreater(report["actor"]["height"], 33)
            self.assertEqual(report["actor"]["parts"], [f"square-actor-{j}" for j in (38, 39, 40, 100)])
            self.assertTrue(all(v["bounds"] for v in report["views"]))
