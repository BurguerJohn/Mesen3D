"""UV streams, material ownership and compatibility of visible/nonvisible parts."""
from pathlib import Path
import runpy
import struct
import tempfile
import unittest
import zlib

import numpy as np

from sdk import msh4
from sdk.blender.formats import Bundle, CT_VERTEX, Mesh, Model, Rig
from tools.studio.preview import Subject
from tools.studio.project import blender_executable, run

ROOT = Path(__file__).resolve().parents[1]
PACK = ROOT / "packs/chrono-trigger-us"
validate = runpy.run_path(str(PACK/"tools/validate.py"))["validate_mesh"]


def triangle(joint=1):
    v = np.zeros(3, CT_VERTEX)
    v["p"] = [(0, 0, 0), (2, 0, 0), (0, 0, 2)]
    v["normal"][:, 1] = -1
    v["color"] = [255, 255, 255, 11]
    v["joint"] = joint
    return Mesh(v, np.array([[0, 1, 2]], "<u4"))


def mapped(alpha=255, mask=True):
    part = triangle()
    part.vertices["uv"][:] = [3., -2., .25]
    part.vertices["joint"][1] = 1 | (2 << 8)
    atlas = msh4.Atlas(2, 2, bytes([174, 75, 45, alpha])*4, bytes([11, 100, 74, 255])*4 if mask else b"")
    part.surfaces = (msh4.Surface(3, atlas),)
    part.slots = np.array([0], np.uint32)
    part.texcoords = np.array([[.2, .1], [.7, .7], [1.2, .2]], "<f4")
    return part


class FormatTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.folder = Path(temp.name)
        self.file = self.folder/"actor.mesh"

    def test_uv_independent_of_two_bone_weight_and_procedural_attributes(self):
        part = mapped()
        part.save_mesh(self.file)
        validate(self.file)
        result = Bundle(self.file).shape("")
        np.testing.assert_array_equal(part.vertices, result.vertices)
        np.testing.assert_array_equal(part.texcoords, result.texcoords)
        self.assertEqual(part.surfaces, result.surfaces)
        self.assertEqual(result.vertices["uv"][1, 2], .25)
        self.assertEqual(self.file.read_bytes()[:4], b"MSH4")

    def test_albedo_only_and_mixed_runs_keep_ownership_on_edit(self):
        model = Model("Actor", "actor.mesh", "", {"hip": 1, "arm": 2})
        other = Model("Guest", "actor.mesh", "", {"hip": 12})
        plain = triangle(12)
        plain.surfaces = (msh4.Surface(1),)
        plain.slots = np.zeros(1, dtype=np.uint32)
        Mesh.join([plain, mapped(mask=False), mapped()]).save_mesh(self.file)
        bundle = Bundle(self.file)
        self.assertEqual([s.role for s in bundle.surfaces], [1, 3, 3])
        self.assertEqual(len(bundle.surfaces[1].atlas.mask), 0)
        before = bundle.extract(other).vertices.tobytes()
        bundle.replace(model, [mapped(alpha=0)])
        bundle.save()
        updated = Bundle(self.file)
        self.assertEqual(updated.extract(other).vertices.tobytes(), before)
        self.assertEqual(updated.surfaces[1].atlas.albedo[3], 0)
        self.assertEqual(len(updated.surfaces), 2)
        updated.replace(model, [triangle()])
        updated.save()
        validate(self.file)
        self.assertEqual(self.file.read_bytes()[:4], b"MSH3")

    def test_reject_damaged_texture_bad_crc_invalid_flags_and_uv_even_with_valid_crc(self):
        mapped().save_mesh(self.file)
        source = self.file.read_bytes()
        base = 12 + 44*3 + 3*4
        start = base + msh4.EXTENSION.size
        invalid = [source[:-1], source + b"a", source[:-1]+b"\0"]
        for offset, value in ((0, 0x7fc00000), (24, 4), (28, 2), (32, 5), (36, 8192), (44, 2), (48, 3)):
            bad = bytearray(source)
            struct.pack_into("<I", bad, start+offset, value)
            struct.pack_into("<I", bad, base+12, zlib.crc32(bad[start:]))
            invalid.append(bad)
        for i, data in enumerate(invalid):
            with self.subTest(i=i):
                self.file.write_bytes(data)
                with self.assertRaises(ValueError):
                    validate(self.file)
                with self.assertRaises(ValueError):
                    Bundle(self.file)
        bad = mapped()
        bad.texcoords[0, 1] = float("inf")
        with self.assertRaisesRegex(ValueError, "UV"):
            bad.save_mesh(self.file)

    def test_material_bits_and_joint_weights_do_not_overwrite_instance_flags(self):
        part = mapped()
        part.save_mesh(self.file)
        source = self.file.read_bytes()
        for offset, fmt, value in [(39, "B", 32), (44+32, "f", 1.2), (44+32, "f", -.1),
                                   (40, "I", 256 << 8), (16, "f", 0.)]:
            with self.subTest(offset=offset, value=value):
                data = bytearray(source)
                struct.pack_into("<"+fmt, data, 12+offset, value)
                self.file.write_bytes(data)
                with self.assertRaises(ValueError):
                    validate(self.file)
                with self.assertRaises(ValueError):
                    Bundle(self.file)
        part.vertices["color"][0, 3] = 128
        with self.assertRaisesRegex(ValueError, "m3d_ink"):
            part.save_mesh(self.file)

    def test_surface_signature_tracks_uv_address_and_per_face_assignments(self):
        from dataclasses import replace
        mesh = Mesh.join([mapped(), mapped(alpha=5), mapped()])
        key = mesh.signatures([1])
        mesh.slots[:] = [0, 0, 1]
        self.assertNotEqual(mesh.signatures([1]), key)
        mesh.slots[:] = [1, 0, 1]
        mesh.surfaces = mesh.surfaces[::-1]
        self.assertEqual(mesh.signatures([1]), key)
        one, two = mesh.surfaces
        mesh.surfaces = (replace(one, atlas=replace(one.atlas, address=2)), two)
        self.assertNotEqual(mesh.signatures([1]), key)

    def test_rig_resolves_shared_pose_and_respects_a_separate_house_source(self):
        import shutil
        (self.folder/"blender/models_src").mkdir(parents=True)
        for path in ["pack.json", "blender/rig.json"]:
            shutil.copyfile(PACK/path, self.folder/path)
        rig = Rig(self.folder)
        hero = rig.model("Crono")
        source = self.folder/"blender/models_src/Crono.blend"
        source.touch()
        self.assertEqual([hero], [model for model, _ in rig.sources(["actors.mesh"])])
        self.assertEqual([hero, rig.model("Crono-house")], list(rig.targets(hero)))
        source.with_name("Crono-house.blend").touch()
        self.assertEqual([hero], list(rig.targets(hero)))

    def test_preview_camera_fits_all_angles_and_hides_alternative_expressions(self):
        model = Model("Actor", "actor.mesh", "", {"body": 1, "arm": 2, "lid": 3}, hidden=(3,))
        hidden = triangle(3)
        hidden.vertices["p"] += 700
        Mesh.join([mapped(), hidden]).save_mesh(self.file)
        subject = Subject(model, self.folder, {"Actor": [0, 0, 1, 1]})
        self.assertEqual(subject.info["triangles"], 2)
        self.assertEqual(subject.info["visible_triangles"], 1)
        self.assertEqual(subject.info["height"], 2.)
        views = list(subject.views(0))
        self.assertEqual([v[0]["id"] for v in views], ["front", "left", "right", "profile", "back", "face"])
        self.assertEqual(len(views[0][1]), 32 + 256*48)
        self.assertEqual(len({v[0]["span"] for v in views[:-1]}), 1)
        self.assertEqual(views[-1][0]["span"], 1)

    def test_blender_maps_roundtrip_preserves_rgba_mask_uv_seam_and_fallback(self):
        try:
            blender = blender_executable()
        except ValueError:
            self.skipTest("Blender indisponível.")
        log = run([blender, "--background", "--factory-startup", "--offline-mode", "--disable-autoexec",
                   "--python-exit-code", "1", "--python", ROOT/"tests/blender_uv_case.py"], self.folder)
        self.assertIn("MSH4 Blender OK", log)
