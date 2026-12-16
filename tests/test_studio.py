"""Synthetic cartridge, sprite, video and pose data. No local saves or ROMs required."""
from io import BytesIO
from pathlib import Path
import struct
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch
import zipfile
import zlib

from launcher.catalog import Library, digest
from launcher.runtime import LaunchOptions
from tools.studio.emulator import Console, Take, controls
from tools.studio.project import Builder, Project, read_json, write_json

try:
    import PIL
except ImportError:
    PIL = None
else:
    from PIL import Image
    from tools.studio.audit import Audit, AuditIndex, AuditReport, classify
    from tools.studio.recording import Capture, CaptureHistory, Recording, summarize
    from tools.studio.review import Comparison
    from tools.studio.sprites import Objects
    from tools.studio.study import Study
    from tools.studio.traces import (OBJ_SIZE, PACK_SIZE, draws, field_values, ppu_frames,
                                    state_preview)


class ProjectCase(unittest.TestCase):
    def setUp(self):
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.rom = self.write("roms/renamed.smc", b"example")
        self.write("launcher/defaults.json", b'{"Video": {}}')
        self.write("player/settings.json", b"personal")
        self.write("player/data/user/SaveStates/mine.mss", b"private")
        for file in ("Mesen.exe", "MesenCore.dll", "Mesen.dll", "renderers/test/renderer.dll"):
            self.write("player/" + file)
        self.write("engine/Core/SNES/PackFrame.h")
        self.write("tools/compiler.cmd")
        self.write("packs/test/tools/build.cmd")
        self.write("packs/test/assets/item.bin", b"original")
        self.write("packs/test/videos/end.mp4")
        self.write("work/test/demos/states/home.mss")
        self.write("work/test/demos/states/garden.mss")
        write_json(self.root / "packs/test/pack.json",
                   dict(title="Sample", sha256=digest(self.rom), renderer="plugin",
                        assets=["item.bin"], victory="end.mp4"))
        write_json(self.root / "packs/test/studio.json", {"scenes": {"home": "Home"}})
        self.project = Project(self.root, Library(self.root).select())

    def write(self, name, data=b"example"):
        path = self.root / name
        path.parent.mkdir(exist_ok=True, parents=True)
        path.write_bytes(data)
        return path

    def test_preferred_scenes_and_cartridge_change(self):
        self.assertEqual(self.project.scenes, ["home", "garden"])
        self.project.settings["scenes"]["garden"] = "Praça"
        self.assertEqual(list(self.project.scene_choices("PRACA")), [("garden", "Praça  ·  garden")])
        self.rom.write_bytes(b"swapped")
        with self.assertRaisesRegex(ValueError, "ROM"):
            self.project.session(LaunchOptions())

    def test_disposable_player_cannot_reuse_user_directories(self):
        take = Take(LaunchOptions(scene="home"))
        env = self.project.validate(self.project.variant(), take.options)
        with self.project.scratch() as tmp:
            temp = Path(tmp) / "player"
            Console(self.project, temp)._prepare(None, env)
            self.assertEqual(Path(env["M3D_DATA"]), temp / "data")
            self.assertEqual(read_json(temp / "settings.json"), {"Video": {}})
            self.assertEqual(list((temp / "data/SaveStates").glob("*")), [])
            self.assertFalse((temp / "renderers").exists())
        self.assertEqual((self.root / "player/settings.json").read_bytes(), b"personal")
        self.assertEqual((self.root / "player/data/user/SaveStates/mine.mss").read_bytes(), b"private")
        self.assertTrue((self.root / "player/Mesen.exe").exists())

    def test_invalid_state_cannot_be_mistaken_for_a_recorded_boot(self):
        console = Console(self.project, self.root / "scratch")
        with self.assertRaisesRegex(ValueError, "assinatura MSS"):
            console.record(Take(LaunchOptions(scene="home")), self.project.variant())
        self.assertFalse(console.folder.exists())

    def test_failed_build_never_replaces_installed_or_last_good(self):
        def pretend_build(command, cwd):
            self.assertFalse(str(cwd).startswith(str(self.root / "packs")))
            (cwd / "assets/item.bin").write_bytes(b"new")
            native = cwd.parents[1] / "work/test/native"
            native.mkdir(parents=True)
            (native / "renderer.dll").write_bytes(b"compiled")
            return "OK"

        with patch("tools.studio.project.run", side_effect=pretend_build):
            candidate = Builder(self.project, lambda _: None).build()
        self.assertEqual(candidate, self.project.variant(True))
        env = self.project.validate(candidate)
        self.assertEqual(Path(env["M3D_ASSET_ROOT"]), candidate.assets)
        self.assertEqual(Path(env["M3D_VICTORY_VIDEO"]), self.root / "packs/test/videos/end.mp4")
        with patch("tools.studio.project.run", side_effect=RuntimeError("compilation failed")):
            with self.assertRaises(RuntimeError):
                Builder(self.project, lambda _: None).build()
        self.assertEqual(self.project.variant(True), candidate)
        self.assertEqual(self.project.variant().renderer.read_bytes(), b"example")
        self.assertEqual((self.root / "packs/test/assets/item.bin").read_bytes(), b"original")
        self.assertEqual(list((self.root / "work/studio").glob("tmp-*")), [])

    def test_no_arbitrary_blender_path(self):
        self.project.settings["blender"] = {"invalid": {"script": "../../script.py"}}
        with self.assertRaises(ValueError):
            Builder(self.project, lambda _: None).build("invalid")
        self.assertFalse(self.project.builds.exists())

    def test_targeted_build_keeps_model_sources_from_other_areas(self):
        self.project.settings["blender"] = {"room": {"model_assets": ["room.mesh"]}}
        self.write("packs/test/blender/models_src/Prop.blend")
        self.write("packs/test/blender/models_src/Prop.blend1")
        self.write("packs/test/blender/models_src/hero.glb")
        self.write("packs/test/blender/models_src/Friend.fbx")
        self.write("packs/test/blender/debug.blend")
        self.write("sdk/include/m3d/plugin.h")
        write_json(self.root / "packs/test/blender/rig.json", {"models": {
            "Prop": {"asset": "room.mesh"}, "Hero": {"asset": "people.mesh"},
            "Friend": {"asset": "people.mesh"}}})
        builder = Builder(self.project)
        with self.project.scratch() as temp:
            pack = builder._mirror(Path(temp))
            self.assertTrue((Path(temp) / "sdk/include/m3d/plugin.h").is_file())
            self.assertFalse((pack / "blender/debug.blend").exists())
            self.assertEqual({f.name for f in (pack / "blender/models_src").iterdir()},
                             {"Prop.blend", "hero.glb", "Friend.fbx"})
            self.assertEqual(builder._pending_assets(pack, "room"), ["people.mesh"])
            self.assertEqual(builder._pending_assets(pack, None), ["people.mesh", "room.mesh"])
            (pack / "blender/models_src/Unknown.blend").touch()
            with self.assertRaisesRegex(ValueError, "Unknown"):
                builder._pending_assets(pack, None)

    def test_build_history_only_offers_complete_local_trials(self):
        for i in range(5):
            folder = f"work/test/studio/builds/20261216-01230{i}-000000/"
            self.write(folder + "renderer.dll")
            if i != 2:
                self.write(folder + "assets/item.bin")
            receipt = self.write(folder + "build.json")
            if i != 4:
                write_json(receipt, dict(sha256="wrong" if i == 3 else digest(self.rom), target="study"))
        latest, first = self.project.trials()
        self.assertEqual(self.project.variant(True), latest)
        self.assertEqual(self.project.variant("20261216-012300-000000"), first)
        self.assertEqual(latest.target, "study")
        with self.assertRaisesRegex(ValueError, "indisponível"):
            self.project.variant("../outside")

    def test_resume_only_a_known_scene(self):
        self.assertEqual(self.project.latest_scene(), ("", None))
        for i, scene in enumerate(("home", "garden", "state", "unavailable")):
            self.write(f"work/test/studio/captures/20261216-01230{i}-000000-{scene}/report.json")
        self.assertEqual(self.project.latest_scene(), ("20261216-012301-000000", "garden"))


class Inputs(unittest.TestCase):
    def test_timing_and_neutral_state(self):
        self.assertEqual(controls("right:8,b+right:4,-:1,x", 15),
                         [(8, ["right"]), (12, ["b", "right"]), (13, []), (15, ["x"])])
        lua = Take(LaunchOptions(), 15, 1, "a+b").script()
        self.assertIn("a=true, b=true", lua)
        self.assertNotIn("setInput", Take(LaunchOptions()).script(replay=True))

    def test_bounded_inputs_only(self):
        for text in ("b=1", "left:0", "b:9,x:2", "A,B", "};emu.stop(1)", "x:2.5", "a:10,y"):
            with self.subTest(text=text), self.assertRaises(ValueError):
                controls(text, 10)
        with self.assertRaises(ValueError):
            Take(LaunchOptions(), 120, 1)
        with self.assertRaises(ValueError):
            Take(LaunchOptions(), 9, 3, "right").script(replay=True)


def make_pose(n, room=1):
    frame = bytearray(PACK_SIZE)
    struct.pack_into("<III", frame, 0, 0x31443343, n, room)
    return frame


def video(n, width=256):
    height = 239 if width == 256 else 478
    return struct.pack("<II", n, width) + b"\x1f\x00" * width * height


def monitor(numbers=(1, 2, 3), stride=2, verify=False):
    version = b"M3DMON03" if verify else b"M3DMON02"
    data = bytearray(struct.pack("<8sII", version, stride, PACK_SIZE))
    for n in numbers:
        data += struct.pack("<9I", n, 1, 2, 2, 1001, 0, 21, 42, 128)
        data += make_pose(n)
        if not n % stride:
            data += b"\xff\x00\x00\x00" * (256*224)
            data += b"\x00\xff\x00\x00" * 4
        elif verify:
            data += bytes([n]) * 32
    return bytes(data) + b"\xff" * 4


def obj(n):
    raw = bytearray(OBJ_SIZE)
    struct.pack_into("<I", raw, 0, n)
    raw[17:528:4] = bytes([224] * 128)
    return raw


def make_state(width=256):
    raw = video(0, width)[8:]
    compressed = zlib.compress(raw)
    return struct.pack("<3s8I", b"MSS", 1, 4, 0, len(raw), width, len(raw)//(2*width),
                       100, len(compressed)) + compressed


@unittest.skipUnless(PIL, "Pillow required for image checks")
class Traces(unittest.TestCase):
    def test_strided_monitor_has_all_poses_and_exact_bgra_samples(self):
        stream = BytesIO(monitor())
        index = draws(stream, 2)
        self.assertEqual(len(index), 3)
        self.assertEqual(index[1].pose(stream), make_pose(1))
        pose, snes, result = index[2].sample(stream)
        self.assertEqual(pose, make_pose(2))
        self.assertEqual(snes.getpixel((0, 0)), (0, 0, 255))
        self.assertEqual(result.getpixel((1, 1)), (0, 255, 0))

    def test_ab_monitor_keeps_a_digest_between_images_and_checks_its_version(self):
        stream = BytesIO(monitor(verify=True))
        index = draws(stream, 2, verify=True)
        self.assertEqual(index[1].rgb_hash, "01" * 32)
        self.assertEqual(index[2].rgb_hash, "")
        self.assertEqual(index[3].rgb_hash, "03" * 32)
        self.assertEqual(index[2].sample(stream)[2].getpixel((0, 0)), (0, 255, 0))
        with self.assertRaisesRegex(ValueError, "hashes"):
            draws(BytesIO(monitor()), 2, verify=True)
        with self.assertRaises(ValueError):
            draws(BytesIO(monitor(verify=True)[:-10]), 2)

    def test_monitor_rejects_wrong_version_truncation_and_duplicates(self):
        for content in (monitor()[:-1], monitor()[:-49], monitor((1, 1)), monitor()[1:], monitor()+b"x"):
            with self.assertRaises(ValueError):
                draws(BytesIO(content), 2)
        with self.assertRaises(ValueError):
            draws(BytesIO(monitor()), 1)

    def test_detects_dropped_or_misaligned_ppu_records(self):
        for a, b in ((obj(1), video(2)), (obj(1)[:-1], video(1)), (obj(1), video(1)[:-4])):
            with self.assertRaises(ValueError):
                list(ppu_frames(BytesIO(a), BytesIO(b), 1))
        with self.assertRaisesRegex(ValueError, "sequência"):
            list(ppu_frames(BytesIO(obj(1)+obj(3)), BytesIO(video(1)+video(3, 512)), 2))

    def test_optional_fields_are_scoped_by_signature_room_and_bounds(self):
        pose = make_pose(5)
        struct.pack_into("<4sh", pose, PACK_SIZE-8192, b"ABCD", -17)
        schema = {"signature": "41424344", "fields": {"x": [4, "h"]}}
        self.assertEqual(field_values(pose, schema), {"x": -17})
        self.assertFalse(field_values(pose, dict(schema, rooms=[2])))
        self.assertFalse(field_values(pose, dict(schema, signature="00")))
        for field in ([-1, "h"], [8191, "H"], [1, "9B"]):
            with self.assertRaises(ValueError):
                field_values(pose, dict(schema, fields={"bad": field}))

    def test_state_and_movie_previews_include_doubled_video(self):
        with TemporaryDirectory() as folder:
            path = Path(folder) / "demo.mss"
            path.write_bytes(make_state())
            self.assertEqual(state_preview(path).size, (256, 224))
            self.assertEqual(state_preview(path).getpixel((0, 0)), (255, 0, 0))
            movie = path.with_suffix(".mmo")
            with zipfile.ZipFile(movie, "w") as archive:
                archive.writestr("SaveState.mss", make_state(512))
            self.assertEqual(state_preview(movie).size, (512, 448))
            path.write_bytes(make_state()[:-4])
            with self.assertRaises(ValueError):
                state_preview(path)

    def test_snips_only_short_interior_gaps(self):
        modes = ["native", "3d", "declined", "3d", "native", "native", "3d", "native"]
        stats = summarize([dict(n=n+40, mode=mode, us=1000) for n, mode in enumerate(modes)])
        self.assertEqual(stats["brief_gaps"], [42, 44])
        self.assertEqual(stats["median_ms"], 1.0)

    def test_facing_spike_and_mixed_short_gap(self):
        rows = [dict(n=i, mode="3d", us=1, hero={"direction": d})
                for i, d in enumerate((2, 3, 2, 2, 2, 2, 2, 2, 2))]
        rows[4]["mode"], rows[5]["mode"] = "native", "declined"
        stats = summarize(rows)
        self.assertEqual(stats["brief_turns"], [1])
        self.assertEqual(stats["brief_gaps"], [4])


@unittest.skipUnless(PIL, "Pillow required for sprites")
class SpriteTests(unittest.TestCase):
    def test_cell_deinterleave_palette_and_flips(self):
        raw = obj(17)
        raw[16:20] = bytes((10, 6, 2, 0xc3))
        tile = 1072 + 258*32
        for offset in (0, 1, 16, 17):
            raw[tile+offset] = 128
        struct.pack_into("<H", raw, 560+2*(128+16+15), 0x03e0)
        layer = Objects(raw)
        self.assertEqual(len(layer.visible), 1)
        self.assertEqual(layer.pick(17, 13).slot, 0)
        self.assertEqual(layer.compose().getpixel((17, 13)), (0, 255, 0, 255))
        self.assertIsNone(layer.pick(10, 6))

    def test_signed_x_y_wrap_rectangular_mirror_and_large_flag(self):
        raw = obj(1)
        raw[4] = 6
        raw[16:20] = bytes((255, 254, 255, 0x80))
        raw[528] = 1 | (2 << 2)
        layer = Objects(raw)
        a, b = layer.sprite(0), layer.sprite(1)
        self.assertEqual((a.x, a.y, a.width, a.height), (-1, -2, 16, 32))
        self.assertEqual((b.width, b.height), (32, 64))
        self.assertEqual(a.tile_at(0, 0), 15)
        self.assertEqual(a.tile_at(1, 2), 32)

    def test_group_excludes_empty_margins_and_hidden_objects(self):
        raw = obj(9)
        for i, x in enumerate((10, 18, 26)):
            raw[16+4*i:20+4*i] = bytes((x, 4, i, 0))
        for i, row in enumerate((0xff, 0x80, 0x80)):
            raw[1072+32*i] = row
        layer = Objects(raw)
        group = layer.group(layer.pick(11, 4))
        self.assertEqual([s.slot for s in group], [0, 1])
        with TemporaryDirectory() as temp:
            dest = layer.export(Path(temp)/"pieces", group)
            self.assertEqual(len(read_json(dest/"objects.json")["objects"]), 2)
            with self.assertRaises(FileExistsError):
                layer.export(dest, group)


@unittest.skipUnless(PIL, "Pillow required for capture integration")
class Pipeline(unittest.TestCase):
    def setUp(self):
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        pack = self.root / "packs/demo"
        pack.mkdir(parents=True)
        rom = self.root / "roms/game.sfc"
        rom.parent.mkdir()
        rom.write_bytes(b"demo")
        write_json(pack/"pack.json", dict(title="Demo", sha256=digest(rom), renderer="plugin"))
        dll = self.root / "player/renderers/demo/renderer.dll"
        dll.parent.mkdir(parents=True)
        dll.write_bytes(b"dll")
        self.project = Project(self.root, Library(self.root).select())
        self.runner = Capture(self.project, lambda _: None)

    @staticmethod
    def emulate(console, numbers=(1, 2, 3), invalid=False):
        console.folder.mkdir()
        (console.folder/"objects.bin").write_bytes(b"".join(obj(i) for i in range(1, 5)))
        (console.folder/"native.bin").write_bytes(b"".join(video(i) for i in range(1, 5)))
        (console.folder/"monitor.bin").write_bytes(b"bad" if invalid else monitor(numbers))

    def record(self, numbers=(1, 2, 3), invalid=False):
        def emulate(console, take, variant):
            self.emulate(console, numbers, invalid)
        with patch.object(Console, "record", emulate):
            return self.runner.record(Take(LaunchOptions(), 3, 2))

    def test_scene_audit_retains_only_validated_previews_and_reports(self):
        states = self.root / "work/demo/demos/states"
        states.mkdir(parents=True)
        for key in ("alpha", "broken", "gamma"):
            (states / f"{key}.mss").write_bytes(make_state())
        project = Project(self.root, Library(self.root).select())

        def emulate(console, take, variant):
            if take.options.scene == "broken":
                raise ValueError("<test & trace>")
            self.emulate(console, (1, 3) if take.options.scene == "gamma" else (1, 2, 3))

        verify = Audit(project, lambda _: None)
        with patch.object(Console, "record", emulate), patch.object(project, "validate"):
            report = verify.run(frames=3, stride=2)
            self.assertEqual(report.totals, dict(continuous=1, inspect=1, error=1))
            self.assertIsNone(verify.run(cancelled=lambda: True))
        self.assertEqual(AuditReport.latest(project).folder, report.folder)
        self.assertEqual(len(list(project.audits.iterdir())), 1)
        self.assertFalse(project.captures.exists())
        self.assertFalse(list(report.folder.glob("*.frame")))
        self.assertEqual(list((self.root / "work/studio").glob("tmp-*")), [])
        self.assertIn("&lt;test &amp; trace&gt;", (report.folder / "index.html").read_text(encoding="utf-8"))
        self.assertTrue((report.folder / "audit.csv").is_file())
        path = states / "alpha.mss"
        index = AuditIndex(project)
        preview = index.preview("alpha", path)
        self.assertEqual(preview.image().size, (256, 224))
        self.assertEqual(index.latest, report.folder / "index.html")
        path.write_bytes(b"replaced")
        self.assertIsNone(index.preview("alpha", path))
        self.assertIsNone(index.preview("../alpha", path))
        self.assertEqual(classify({"3d": 0}, [], []), "native")
        self.assertEqual(classify({"3d": 10, "native": 1}, [], []), "transition")
        self.assertEqual(classify({"3d": 10}, [], [2]), "inspect")
        runs = [{"mode": "native", "length": 1}, {"mode": "3d", "length": 10}]
        self.assertEqual(classify({"3d": 10, "native": 1}, [], [], runs), "start")

    def test_dark_preview_extends_only_that_scene_and_detects_replaced_state(self):
        audit = Audit(self.project, lambda _: None)
        take = Take(LaunchOptions(scene="sample"), 24, 6)
        row = dict(source_sha256="same", counts={"3d": 0, "native": 24, "declined": 0})
        dark = Image.new("RGB", (256, 224), "black")
        bright = Image.new("RGB", (256, 224), "white")
        with patch.object(audit, "sample", return_value=(dict(source_sha256="same"), bright)) as sample:
            self.assertEqual(audit.extend(take, {}, row, bright), (row, bright))
            sample.assert_not_called()
            change, preview = audit.extend(take, {}, row, dark)
            sample.assert_called_once_with(Take(take.options, 180, 6), {})
            self.assertEqual(change["initial_counts"], row["counts"])
            self.assertIs(preview, bright)
        with patch.object(audit, "sample", return_value=(dict(source_sha256="replaced"), bright)):
            with self.assertRaisesRegex(ValueError, "estado mudou"):
                audit.extend(take, {}, row, dark)

    def test_sampled_video_preserves_unsampled_poses_and_discards_extra_shutdown_frames(self):
        recording = self.record((1, 2, 3, 4))
        self.assertEqual(len(recording.frames), 3)
        self.assertEqual(len(recording.samples), 1)
        self.assertEqual(recording.image(recording.samples[0]).getpixel((1, 1)), (0, 255, 0))
        self.assertTrue((recording.folder / "overview.png").is_file())
        with self.project.scratch() as tmp:
            Study(self.project, recording)._write_sequence(Path(tmp), 2)
            self.assertEqual((Path(tmp)/"input.frames").read_bytes(), make_pose(1)+make_pose(2))
        self.assertEqual(list(self.root.glob("work/studio/tmp-*")), [])

    def test_detect_no_renderer_between_two_3d_frames_and_keep_the_ppu_image(self):
        recording = self.record((1, 3))
        self.assertEqual(recording.summary["brief_gaps"], [2])
        self.assertEqual(recording.image(recording.samples[0]).getpixel((30, 50)), (255, 0, 0))
        self.assertFalse((recording.folder / "2-3d.png").exists())

    def test_never_publish_a_corrupt_capture(self):
        with self.assertRaises(ValueError):
            self.record(invalid=True)
        self.assertFalse(self.project.captures.exists())
        self.assertEqual(list(self.root.glob("work/studio/tmp-*")), [])

    def test_preview_avoids_fade_and_single_flash_but_retains_all_frames(self):
        rec = self.record()
        for levels, expected in (((9, 35, 62, 88, 115, 133, 133, 132), 5),
                                 ((1, 6, 12, 13, 255, 12), 2), ((0, 0, 0), 0)):
            rec.samples = [dict(mode="3d", luma=value) for value in levels]
            self.assertEqual(rec.preview_index, expected)
            self.assertEqual(len(rec.samples), len(levels))

    def test_history_excludes_other_sources_and_corrupt_reports(self):
        rec = self.record()
        bad = self.project.captures / "20261216-001200-000000-boot"
        bad.mkdir()
        (bad / "report.json").write_bytes(b"{")
        history = CaptureHistory(self.project)
        self.assertEqual([r.folder for r in history.matches("boot", None)], [rec.folder])
        (rec.folder / "2-3d.png").rename(rec.folder / "missing.png")
        self.assertEqual(list(history.matches("boot", None)), [])
        (rec.folder / "missing.png").rename(rec.folder / "2-3d.png")
        self.assertEqual(list(history.matches("boot", self.project.game.path)), [])
        self.assertEqual(list(history.matches("missing", None)), [])
        write_json(rec.folder / "report.json", {**rec.data, "sha256": "different"})
        self.assertEqual(list(history.matches("boot", None)), [])

    def test_comparison_finds_one_pixel_and_rejects_unsampled_input_mismatch(self):
        a, b = self.record(), self.record()
        self.assertEqual(Comparison(a, b).measure()["changed_samples"], 0)
        with Image.open(b.folder/"2-3d.png") as image:
            pixels = image.copy()
        pixels.putpixel((0, 0), (255, 255, 255))
        pixels.save(b.folder/"2-3d.png")
        stats = Comparison(a, Recording(b.folder)).save()
        self.assertEqual(stats["changed_samples"], 1)
        self.assertEqual(stats["samples"][0]["changed_pixels"], 1)
        b.frames[0]["input_sha256"] = "wrong"
        with self.assertRaisesRegex(ValueError, "divergiram"):
            Comparison(a, b)

    def test_unsampled_rgb_or_resolution_change_also_fails_a_comparison(self):
        a, b = self.record(), self.record()
        self.assertEqual(Comparison(a, b).measure()["checked_frames"], 1)
        for rec in a, b:
            for row in rec.frames:
                if not row["saved"]:
                    row["rgb_sha256"] = "aa" * 32
        b.frames[0]["rgb_sha256"] = "bb" * 32
        b.frames[-1]["size"] = [256, 224]
        result = Comparison(a, b).save()
        self.assertEqual(result["changed_samples"], 0)
        self.assertEqual(result["changed_frames"], [1, 3])
        self.assertEqual(result["checked_frames"], 3)

    def test_mode_regression_even_if_transition_not_sampled(self):
        a, b = self.record(), self.record((2, 3))
        self.assertEqual(Comparison(a, b).measure()["mode_changes"], [1])
        b.data["sha256"] = "bad"
        with self.assertRaisesRegex(ValueError, "cartucho"):
            Comparison(a, b)

    def test_study_never_uses_code_paths_provided_by_a_capture(self):
        record = self.record()
        (self.project.game.pack.root / "blender").mkdir()
        (self.project.game.pack.root / "blender/frame_scene.py").touch()
        study = Study(self.project, record)
        self.assertEqual(study._source(), self.project.variant())
        record.data["variant"] = "../../outside"
        with self.assertRaisesRegex(ValueError, "versão"):
            study._source()
        record.data["variant"] = "installed"
        record.data["assets_sha256"] = "changed"
        with self.assertRaisesRegex(ValueError, "modelos"):
            study._source()
        self.project.variant().renderer.write_bytes(b"changed")
        with self.assertRaisesRegex(ValueError, "mudou"):
            study._source()

    def test_invalid_capture_camera_cannot_pass_a_comparison(self):
        with TemporaryDirectory() as temp:
            raw = Path(temp)
            (raw / "objects.bin").write_bytes(obj(1))
            (raw / "native.bin").write_bytes(video(1))
            (raw / "monitor.bin").write_bytes(monitor((1,), stride=1))
            take = Take(LaunchOptions(camera=2), 1, 1)
            with self.assertRaisesRegex(ValueError, "Câmera incorreta"):
                self.runner._extract(take, raw, raw, True)


@unittest.skipUnless(PIL, "Pillow required for studio UI")
class DesktopTests(unittest.TestCase):
    def setUp(self):
        try:
            import tkinter as tk
        except ImportError:
            self.skipTest("Tk is optional outside the Windows development environment")
        try:
            self.window = tk.Tk()
        except tk.TclError:
            self.skipTest("Tk needs a local display")
        self.window.withdraw()
        self.addCleanup(self.window.destroy)
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.rom = self.root/"roms/local.sfc"
        self.rom.parent.mkdir()
        self.rom.write_bytes(b"unreleased")
        pack = self.root/"packs/first"
        pack.mkdir(parents=True)
        write_json(pack/"pack.json", dict(title="Example", sha256=digest(self.rom), renderer="plugin"))
        write_json(pack/"studio.json", dict(cameras=[0, 2, 3], scenes={"walking": "Walk"}))
        states = self.root/"work/first/demos/states"
        states.mkdir(parents=True)
        (states/"walking.mss").write_bytes(make_state())
        from tools.studio.desktop import Studio
        self.ui = Studio(self.window, self.root)

    def test_picker_external_state_and_reload(self):
        self.assertEqual(self.ui.scene, "walking")
        self.assertEqual(self.ui.viewer.preview.size, (256, 224))
        self.assertEqual(self.ui.camera_field["values"], ("0", "2", "3"))
        self.ui.search.set("alk")
        self.assertEqual(self.ui.scene_ids, ["walking"])
        path = self.root/"My Game 2.mss"
        path.write_bytes(make_state(512))
        self.ui.inputs.set("right:30")
        self.ui.use_state(path)
        self.assertEqual(self.ui.inputs.get(), "")
        self.assertEqual(self.ui.options().state, path)
        self.assertEqual(self.ui.viewer.preview.size, (512, 448))
        self.rom.unlink()
        self.ui.reload()
        self.assertEqual(self.ui.record_button["state"], "disabled")

    def test_inspector_follows_the_visible_version_on_mode_changes(self):
        def recording(name, mode):
            folder = self.root / name
            folder.mkdir()
            frames = [dict(n=17, mode=mode, us=50, room=2, saved=True)]
            write_json(folder/"report.json", dict(format=1, frames=frames, summary=summarize(frames)))
            return Recording(folder)

        before = recording("before", "3d")
        after = recording("after", "native")
        viewer = self.ui.viewer
        viewer.load(recording=after, before=before)
        self.assertEqual(viewer.row["mode"], "native")
        viewer.set_mode("Antes")
        self.assertEqual(viewer.source, before)
        self.assertEqual(viewer.row["mode"], "3d")
        self.assertIn("3D", self.ui.frame_text["text"])
        viewer.set_mode("Dividir")
        self.assertEqual(viewer.source, after)
        self.assertEqual(viewer.row["mode"], "native")

    def test_gallery_pages_filters_and_opens_the_chosen_state(self):
        states = self.root / "work/first/demos/states"
        for n in range(13):
            (states/f"scene{n:02}.mss").write_bytes(make_state())
        self.ui.reload()
        gallery = self.ui.open_gallery()
        self.assertEqual(len(gallery.matches), 14)
        self.assertEqual(gallery.pages, 2)
        gallery.turn(1)
        self.assertEqual(gallery.visible[-1][0], "scene12")
        gallery.query.set("missing")
        self.assertEqual(gallery.visible, [])
        gallery.captured.set(False)
        gallery.query.set("scene03")
        gallery.cards[0].invoke()
        self.assertEqual(self.ui.scene, "scene03")
        self.assertEqual(self.ui.source.name, "scene03.mss")

    def test_gallery_filtered_audit_and_matching_preview(self):
        path = self.ui.source
        for index, key in enumerate(("walking", "other")):
            folder = self.ui.project.audits / f"20261216-01230{index}-000000"
            folder.mkdir(parents=True)
            Image.new("RGB", (256, 224), "green").save(folder/f"preview-{key}.png")
            row = dict(scene=key, preview=132, frames=180, stride=3, mode="3d", source_sha256=digest(path))
            write_json(folder/"audit.json", dict(format=1, sha256=digest(self.rom), variant="installed", results=[row]))
        self.ui.reload()
        self.assertEqual(self.ui.viewer.position["text"], "Prévia 3D  ·  #132")
        self.assertEqual((self.ui.frames.get(), self.ui.stride.get()), ("180", "3"))
        self.assertEqual(self.ui.export_button["state"], "disabled")
        with patch.object(self.ui, "audit") as audit:
            gallery = self.ui.open_gallery()
            gallery.query.set("walk")
            gallery.verify_button.invoke()
            audit.assert_called_once_with(["walking"])
        path.write_bytes(make_state(512))
        self.ui.reload()
        self.assertEqual(self.ui.viewer.position["text"], "Miniatura do estado")

    def test_diagnostics_complete_on_event_loop(self):
        import time
        with patch("tools.studio.desktop.run", return_value="Pass") as command, \
                patch("tools.studio.desktop.messagebox.showinfo") as info, \
                patch("tools.studio.desktop.messagebox.showerror") as error:
            self.ui.diagnose()
            until = time.monotonic()+3
            while self.ui.worker and time.monotonic() < until:
                self.window.update()
                self.window.after(10)
            self.assertIsNone(self.ui.worker)
            command.assert_called_once()
            self.assertEqual(command.call_args.args[0][-1], "doctor")
            info.assert_called_once()
            error.assert_not_called()
