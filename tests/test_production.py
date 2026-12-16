"""Offline catalog, production controller and MP4 contracts with synthetic frames."""
from pathlib import Path
import struct
import subprocess
from tempfile import TemporaryDirectory
from types import SimpleNamespace
import unittest
from unittest.mock import patch

from PIL import Image

from launcher.runtime import LaunchOptions
from tools.studio.controller import StudioController
from tools.studio.emulator import Take
from tools.studio.poses import PoseCatalog
from tools.studio.project import read_json, write_json
from tools.studio.recording import Recording, summarize
from tools.studio.traces import OBJ_SIZE
from tools.studio.video import Layout, VideoExporter, encode, ffmpeg_executable, previous


def obj(number, visible=True):
    record = bytearray(OBJ_SIZE)
    struct.pack_into("<4I", record, 0, number, 0, 0, 0)
    for i in range(128):
        record[17+i*4] = 224
    if visible:
        record[16:20] = bytes((20, 30, 0, 0))
    struct.pack_into("<H", record, 560+129*2, 31)
    for i in range(8):
        record[1072+i*2] = 255
    return record


class SyntheticStudio(unittest.TestCase):
    def setUp(self):
        tmp = TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.project = SimpleNamespace(
            folder=self.root, game=SimpleNamespace(id="demo", sha256="test", pack=None),
            settings={"pose_catalog": {"pose": "p", "action": "a", "room": "r",
                                       "known": [[1, 2]], "palette": 0, "tiles": [0, 1]}})

    def capture(self, name="game", stride=1):
        folder = self.root / name
        folder.mkdir()
        rows = []
        for i in range(6):
            n = 31+i
            row = dict(n=n, saved=n % stride == 0, mode="3d" if i < 5 else "declined",
                       input_sha256=str(i), room=1, us=1000, fields={"p": 2 if i < 4 else 9,
                       "r": 7, "a": 3 if i < 3 else 5}, hero={"x": 24, "y": 34,
                       "direction": 2 if i == 1 else 3, "action": 0})
            rows.append(row)
            if not row["saved"]:
                continue
            (folder / f"{n}.objbin").write_bytes(obj(n, i != 4))
            Image.new("RGB", (256, 224), (n, 44, 33)).save(folder / f"{n}-snes.png")
            if i < 5:
                Image.new("RGB", (512, 448), (0, n, 255)).save(folder / f"{n}-3d.png")
        write_json(folder / "report.json", dict(format=1, title="Test", scene="demo<script>",
                   sha256="test", source_sha256="state", pack="demo", date=name, inputs="", stride=stride,
                   frames=rows, summary=summarize(rows), variant="installed"))
        return Recording(folder)


class CatalogTests(SyntheticStudio):
    def test_three_keys_exact_sprite_and_direction_warning(self):
        rec = self.capture()
        page = PoseCatalog(self.project, lambda _: None).run(captures=[rec])
        html = page.read_text(encoding="utf-8")
        self.assertIn("demo&lt;script&gt;", html)
        self.assertNotIn("demo<script>", html)
        self.assertIn("1 quadro<", html)
        self.assertIn("1 amostra<", html)
        self.assertIn("1 sessão.", html)
        report = read_json(page.with_suffix(".json"))
        poses = report["poses"]
        self.assertEqual([p["occurrences"] for p in poses], [3, 1, 2])
        self.assertEqual(poses[0]["flags"], {"abrupt_turn": 1})
        self.assertEqual(poses[0]["snes_box"], [20, 30, 28, 38])
        self.assertEqual(poses[2]["flags"]["invisible"], 1)
        self.assertEqual(poses[2]["flags"]["no_3d"], 1)
        self.assertEqual(poses[2]["flags"]["unknown_pose"], 2)
        with Image.open(page.parent / poses[0]["snes"]) as im:
            self.assertEqual(im.size, (8, 8))
            self.assertEqual(im.getpixel((3, 2)), (255, 0, 0, 255))
        with Image.open(page.parent / poses[0]["render"]) as im:
            self.assertEqual(im.getpixel((0, 0)), (0, poses[0]["frame"], 255))

    def test_missing_sample_keeps_count_and_does_not_borrow_a_neighbor(self):
        page = PoseCatalog(self.project, lambda _: None).run(captures=[self.capture(stride=3)])
        poses = read_json(page.with_suffix(".json"))["poses"]
        self.assertEqual(sum(item["occurrences"] for item in poses), 6)
        self.assertEqual(poses[1]["flags"], {"no_sample": 1})
        self.assertNotIn("render", poses[1])

    def test_mismatched_oam_and_different_rom(self):
        rec = self.capture()
        (rec.folder / "31.objbin").write_bytes(obj(999))
        with self.assertRaisesRegex(ValueError, "sincronia"):
            PoseCatalog(self.project, lambda _: None).run(captures=[rec])
        rec.data["sha256"] = "other"
        with self.assertRaisesRegex(ValueError, "outro cartucho"):
            PoseCatalog(self.project).run(captures=[rec])

    def test_controller_resolves_offline_sources_and_scope(self):
        controller = StudioController(self.root)
        controller.project = self.project
        options = LaunchOptions()
        with self.assertRaises(ValueError):
            controller.production_job("poses", options, scope="capture")
        with self.assertRaises(ValueError):
            controller.production_job("video", options, scope="highlights")
        with self.assertRaises(ValueError):
            controller.production_job("video", options, compare=True)
        job = controller.production_job("poses", options, scope="capture", recording=self.capture())
        controller.project = None
        self.assertTrue(job(lambda _: None).is_file())


class VideoTests(SyntheticStudio):
    def test_video_only_bypasses_sample_cap_at_full_rate(self):
        with self.assertRaises(ValueError):
            Take(LaunchOptions(), 61, 1)
        with self.assertRaises(ValueError):
            Take(LaunchOptions(), 61, 2, video=True)
        self.assertEqual(Take(LaunchOptions(), 61, 1, video=True).frames, 61)

    def test_sparse_video_holds_images_and_checks_ab_before_encoding(self):
        before, after = self.capture("a", stride=2), self.capture("b", stride=2)
        write_json(after.folder / "comparison.json", {"before": "a", "after": "b"})
        frames = Layout(after, previous(after)).frames()
        self.assertEqual([frame.getpixel((100, 100))[1] for frame in frames], [32, 32, 32, 34, 34, 44])
        before.frames[-1]["input_sha256"] = "desync"
        with self.assertRaisesRegex(ValueError, "divergiram"):
            VideoExporter(self.project).export(after, before, encoder="unused")
        write_json(after.folder / "comparison.json", {"before": "../a", "after": "b"})
        with self.assertRaises(ValueError):
            previous(after)

    def test_ffmpeg_missing_is_actionable(self):
        with patch("tools.studio.video.shutil.which", return_value=None), \
             patch("tools.studio.video.find_spec", return_value=None), \
             patch.dict("os.environ", {"FFMPEG_EXE": ""}):
            with self.assertRaisesRegex(ValueError, "FFMPEG_EXE"):
                ffmpeg_executable()

    def test_real_mp4_can_be_decoded_without_losing_frames(self):
        try:
            exe = ffmpeg_executable()
        except ValueError as exc:
            self.skipTest(str(exc))
        images = (Image.new("RGB", (128, 96), (i, 0, 100)) for i in range(62))
        output = encode(exe, self.root, images, (128, 96), 62, "preview", lambda _: None)
        decoded = subprocess.run([exe, "-v", "error", "-xerror", "-i", output, "-f", "rawvideo",
                                  "-pix_fmt", "rgb24", "pipe:1"], stdout=subprocess.PIPE, check=True, timeout=15)
        self.assertEqual(len(decoded.stdout), 62*128*96*3)
        with self.assertRaises(ValueError):
            encode(exe, self.root, (), (128, 96), 0, "preview", lambda _: None)
