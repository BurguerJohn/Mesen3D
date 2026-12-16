"""Mesh adapters plus a true headless Blender evaluation when installed."""
import io
import json
import os
from pathlib import Path
import runpy
import struct
import tempfile
import unittest
from unittest.mock import patch

from tools.studio.project import blender_executable, run, Variant
from tools.studio.live import LiveSession
try:
    import numpy as np
    from sdk.blender.formats import Bundle, HEADER, Mesh, Model, MQ_VERTEX, Rig, SHAPE, limits
except ImportError:
    np = None

ROOT = Path(__file__).resolve().parents[1]


@unittest.skipUnless(np is not None, "NumPy necessário para as malhas")
class GeometryCompiler(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.path = Path(tmp.name) / "test.mq3"
        self.model = Model("Focus", self.path.name, "Focus", {"head": 1, "foot": 2})
        self.data = np.zeros(6, MQ_VERTEX)
        self.data["p"] = [(0, 0, 0), (1, 0, 0), (0, 1, 0), (3, 0, 0), (4, 0, 0), (3, 1, 0)]
        self.data["joint"][:3] = 1
        self.data["normal"][:, 2] = 127
        with self.path.open("wb") as stream:
            stream.write(HEADER.pack(b"MQSTAGE3", 2, 1, 6, 6))
            stream.write(SHAPE.pack(b"Focus", 0, 3))
            stream.write(SHAPE.pack(b"Other", 3, 3))
            stream.write(bytes(72))
            self.data.tofile(stream)
            np.arange(6, dtype="<u4").tofile(stream)

    def test_replace_topology_and_preserve_every_other_mesh_and_instance(self):
        bundle = Bundle(self.path)
        untouched = bundle.shape("Other")
        new = self.data[[0, 1, 2, 0]]
        new["p"][3] = [1, 1, 0]
        new["joint"][3] = 2
        bundle.replace(self.model, [Mesh(new, np.array([[0, 1, 2], [1, 3, 2]], dtype="<u4"))])
        bundle.save()
        fresh = Bundle(self.path)
        self.assertEqual(len(fresh.vertices), 7)
        self.assertEqual(fresh.indices.size, 9)
        self.assertEqual(fresh.instances, bundle.instances)
        np.testing.assert_array_equal(untouched.vertices, fresh.shape("Other").vertices)
        np.testing.assert_array_equal(untouched.faces, fresh.shape("Other").faces)

    def test_rig_matches_the_capacity_of_each_renderer(self):
        root = self.path.parent
        (root / "blender").mkdir()
        (root / "pack.json").write_text(json.dumps({"assets": ["test.mq3", "test.mesh"]}))
        path = root / "blender/rig.json"
        for asset, count in (("test.mq3", 73), ("test.mesh", 256)):
            with self.subTest(asset=asset):
                def configure(joints):
                    model = {"asset": asset, "joints": joints}
                    path.write_text(json.dumps({"models": {"Focus": model}}))
                    return Rig(root).model("Focus")

                self.assertEqual(configure({"Head": count - 1}).joint("head"), count - 1)
                for invalid in ({"head": count}, {"head": -1}, {"head": False}, {"a": 1, "A": 2}, {}):
                    with self.assertRaisesRegex(ValueError, "junta"):
                        configure(invalid)

    def test_reject_invalid_joint_nonfinite_or_zero_normal_and_overflow(self):
        for field, value in (("joint", 91), ("p", np.nan), ("normal", 0)):
            mesh = Bundle(self.path).extract(self.model)
            mesh.vertices[field][0] = value
            with self.subTest(field=field), self.assertRaises(ValueError):
                mesh.validate(self.model)
        with self.assertRaisesRegex(ValueError, "junta"):
            self.model.joint("nonexistent")
        with self.assertRaises(ValueError):
            limits(4_000_001, 3)
        with self.assertRaises(ValueError):
            limits(5, 21_000_000)


class PackValidators(unittest.TestCase):
    """The standalone validators also run inside the isolated promotion stage."""

    def test_treetops_joint_offset_coordinates_and_normals(self):
        validate = runpy.run_path(str(ROOT / "packs/magical-quest-us-r1/tools/validate.py"))
        vertex = bytearray(struct.pack("<3f4b8B", 1, 2, 3, 0, 0, 127, 0,
                                       255, 255, 255, 255, 255, 72, 255, 255))
        validate["validate_vertices"](io.BytesIO(vertex), 1)
        for offset, value in ((0, struct.pack("<f", float("inf"))), (14, b"\0"), (21, b"\x49")):
            broken = vertex.copy()
            broken[offset:offset+len(value)] = value
            with self.subTest(offset=offset), self.assertRaises(ValueError):
                validate["validate_vertices"](io.BytesIO(broken), 1)

    def test_chrono_indices_secondary_joint_and_shader_table(self):
        validate = runpy.run_path(str(ROOT / "packs/chrono-trigger-us/tools/validate.py"))
        with tempfile.TemporaryDirectory() as temp:
            mesh = Path(temp) / "fixture.mesh"
            data = bytearray(struct.pack("<4sII9fII3I", b"MSH3", 1, 3, 0, 0, 0, 0, 0, 1,
                                         0, 0, 0, 0xffffffff, (255 << 8) | 255, 0, 0, 0))
            mesh.write_bytes(data)
            validate["validate_mesh"](mesh)
            for offset, value in ((12, 0x7fc00000), (32, 0), (52, 256 << 8), (52, 0xffffffff), (56, 1)):
                broken = data.copy()
                struct.pack_into("<I", broken, offset, value)
                mesh.write_bytes(broken)
                with self.subTest(offset=offset, value=value), self.assertRaises(ValueError):
                    validate["validate_mesh"](mesh)
            shader = Path(temp) / "test.cso"
            dxbc = struct.pack("<4s20xIII4sI4x", b"DXBC", 48, 1, 36, b"TEST", 4)
            shader.write_bytes(dxbc)
            validate["validate_shader"](shader)
            for broken in (dxbc[:4], dxbc[:-1], dxbc[:32] + bytes(4) + dxbc[36:],
                           dxbc[:40] + struct.pack("<I", 8) + dxbc[44:]):
                shader.write_bytes(broken)
                with self.assertRaises(ValueError):
                    validate["validate_shader"](shader)


class ExternalCompiler(unittest.TestCase):
    def test_blender_modifiers_groups_materials_and_importers(self):
        try:
            blender = blender_executable()
        except ValueError:
            self.skipTest("Blender indisponível")
        with tempfile.TemporaryDirectory() as temp:
            text = run([blender, "--background", "--factory-startup", "--offline-mode", "--disable-autoexec",
                        "--python-exit-code", "1", "--python", ROOT / "tests/blender_compiler_case.py"], temp)
            self.assertIn("M3D geometry OK", text)

    @unittest.skipUnless(os.name == "nt", "Teste do SDK Direct3D no Windows")
    def test_reload_never_replaces_valid_resources_with_truncated_files(self):
        with tempfile.TemporaryDirectory() as temp:
            text = run([ROOT / "tests/reload.cmd"], temp)
            self.assertIn("M3D reload OK", text)
            self.assertIn("MSH4 texture reload OK", text)
            from tools.studio.telemetry import TelemetryReport
            report = TelemetryReport.read(Path(temp) / "reload.jsonl")
            self.assertEqual([row["phase"] for row in report.activities], ["start", "end"] * 4)
            results = report.activities[1::2]
            self.assertEqual([row["reason"] for row in results],
                             ["Applied", "PreviousKept", "PreviousKept", "Applied"])
            self.assertTrue(all(row["duration_ms"] >= 0 for row in results))
            self.assertEqual([row["error"] for row in results if row.get("error")], ["truncated"] * 2)

    def test_feedback_handles_old_dll_and_split_writes(self):
        with tempfile.TemporaryDirectory() as directory:
            session = LiveSession(unittest.mock.Mock(folder=Path(directory)))
            session.directory.mkdir(parents=True)
            dll = Path(directory) / "renderer.dll"
            dll.write_bytes(b"old")
            self.assertFalse(session.detects_watcher(dll))
            dll.write_bytes(b"M3D_DEV_RELOAD\0")
            self.assertTrue(session.detects_watcher(dll))
            self.assertIsNone(session.feedback())
            session.log.write_bytes("Recarga concluída.\nFalha na recarga. Vers".encode())
            self.assertEqual(session.feedback(), "Recarga concluída.")
            self.assertIsNone(session.feedback())
            with session.log.open("ab") as out:
                out.write("ão anterior preservada.\nMalha inválida\n".encode())
            self.assertEqual(session.feedback(), "Falha na recarga. Versão anterior preservada. Malha inválida")
            self.assertIsNone(session.feedback())
            session.log.write_bytes(b"Reinicio\n")
            self.assertEqual(session.feedback(), "Reinicio")

    def test_sync_rolls_back_a_partially_copied_set(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            source = root / "build"
            (source / "assets").mkdir(parents=True)
            project = unittest.mock.Mock(folder=root)
            project.game.pack.assets = ["a.mesh", "b.cso"]
            session = LiveSession(project)
            session.assets.mkdir(parents=True)
            variant = Variant("trial", source, source / "renderer.dll")
            for name in project.game.pack.assets:
                (session.assets / name).write_bytes(b"good")
                (source / "assets" / name).write_bytes(b"new")
            original, calls = os.replace, []

            def fail_second(src, dst):
                calls.append(dst)
                if len(calls) == 2:
                    raise PermissionError()
                original(src, dst)
            with patch("tools.studio.live.os.replace", side_effect=fail_second), self.assertRaises(PermissionError):
                session.sync(variant)
            self.assertFalse((session.assets / ".m3d-writing").exists())
            self.assertTrue(all(p.read_bytes() == b"good" for p in session.assets.iterdir()))
            self.assertEqual(session.sync(variant), 2)
            self.assertEqual(session.sync(variant), 0)
