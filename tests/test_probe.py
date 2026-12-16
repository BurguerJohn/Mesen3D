"""No game data or pack-specific addresses. Synthesize an unrelated WRAM layout."""
import gzip
from io import BytesIO
from pathlib import Path
import struct
from tempfile import TemporaryDirectory
from types import SimpleNamespace
import unittest

import numpy as np

from tools.studio.probe import Probe, map_signatures
from tools.studio.probe_report import draft, render
from tools.studio.traces import field_values, PACK_SIZE
from tools.studio.wram import (HEADER, MAGIC, MASK_SIZE, RAM_SIZE, PAGE_SIZE,
                               read_trace, save_trace, snapshots)


def sample(number, scene):
    # Three adjacent OAM squares. The upper sprite changes every fifth tick.
    x, y = 42+number, 74+(number % 19)
    sx, sy = 17+number//2, 5+number//4
    pose = number//5 % 4
    oam = bytearray(bytes((0, 224, 0, 0))*128 + bytes(32))
    for i in range(3):
        oam[4*i:4*i+4] = bytes((x, y+i*8, 10+i+pose*3, 4))
    ram = bytearray(RAM_SIZE)
    struct.pack_into("<H", ram, 0x177, x+4+sx)
    struct.pack_into("<H", ram, 0x17a, y+12+sy)
    struct.pack_into("<H", ram, 0x5cb, sx)
    struct.pack_into("<H", ram, 0x5cf, sy)
    ram[0x18c] = pose
    ram[0x18d] = 5-number % 5
    ram[0x67f] = scene
    return HEADER.pack(number, sx, sy, 0)+oam, bytes(ram)


def trace(count, scene):
    result = BytesIO(MAGIC)
    result.seek(0, 2)
    last = bytes(RAM_SIZE)
    for n in range(count):
        prefix, data = sample(n, scene)
        result.write(prefix)
        mask = bytearray(MASK_SIZE)
        dirty = []
        for i in range(MASK_SIZE*8):
            pos = i*PAGE_SIZE
            if data[pos:pos+PAGE_SIZE] != last[pos:pos+PAGE_SIZE]:
                mask[i//8] |= 1 << (i % 8)
                dirty.append(data[pos:pos+PAGE_SIZE])
        result.write(mask)
        result.write(b"".join(dirty))
        last = data
    return result.getvalue()


class MemoryTests(unittest.TestCase):
    def setUp(self):
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)

    def recording(self, scene, count=42):
        raw = self.root / f"raw-{scene}"
        folder = self.root / f"scene-{scene}"
        raw.mkdir()
        folder.mkdir()
        (raw / "wram.bin").write_bytes(trace(count, scene))
        frames = [{"n": index, "saved": index == 0} for index in range(count)]
        prefix, _ = sample(0, scene)
        (folder / "0.objbin").write_bytes(bytes(16)+prefix[HEADER.size:])
        save_trace(raw, folder, frames)
        return SimpleNamespace(folder=folder, frames=frames, data={"inputs": "right", "scene": folder.name})

    def test_reconstruction_and_clock_validation(self):
        rec = self.recording(2)
        frames = list(read_trace(rec))
        self.assertEqual(frames[-1].ram, sample(41, 2)[1])
        self.assertEqual(frames[0].oam, sample(0, 2)[0][HEADER.size:])
        rec.frames[2]["n"] += 1
        with self.assertRaisesRegex(ValueError, "sincronia"):
            list(read_trace(rec))
        with self.assertRaises(ValueError):
            list(snapshots(BytesIO(trace(2, 1)[:-1])))
        with self.assertRaises(ValueError):
            list(snapshots(BytesIO(b"badtrace")))

    def test_extra_frame_or_wrong_obj_is_rejected(self):
        rec = self.recording(3)
        with gzip.open(rec.folder / "wram.gz", "ab") as output:
            output.write(b"extra")
        with self.assertRaisesRegex(ValueError, "excedentes"):
            list(read_trace(rec))
        (rec.folder / "0.objbin").write_bytes(bytes(560))
        with self.assertRaisesRegex(ValueError, "OBJ"):
            save_trace(self.root / "raw-3", rec.folder, rec.frames)

    def test_blind_scan_unaligned_coordinates_timers_and_draft(self):
        report = Probe([self.recording(2), self.recording(3)]).analyze()
        expected = {"x": 0x177, "y": 0x17a, "camera_x": 0x5cb, "camera_y": 0x5cf,
                    "pose": 0x18c, "timer": 0x18d, "room": 0x67f}
        for field, offset in expected.items():
            with self.subTest(field=field):
                self.assertEqual(report["rankings"][field][0]["offset"], offset)
        schema = draft(report["rankings"])
        self.assertEqual(schema["wram"]["X"], [0x177, "H"])
        page = schema["page"]
        fake = bytearray(PACK_SIZE)
        fake[-8192:-8188] = bytes.fromhex(page["signature"])
        struct.pack_into("<H", fake, -8192+page["fields"]["X"][0], 401)
        self.assertEqual(field_values(fake, page)["X"], 401)
        self.assertIn("0x0177", render(dict(report, pack="demo")))
        self.assertFalse(report["rankings"]["map_pages"])

    def test_matching_page_grids_are_grouped_by_dimensions_and_offsets(self):
        limits = [{"directory": "0x3000", "hex": "0x501", "y": 0x503, "origin": 1,
                   "values": [[9, 4], [9, 4], [9, 0], [9, 4]]}]
        table = [{"hex": "0x3000", "initial": [[0, 768, 1024], [256, 512, 768],
                                               [0, 768, 1024], [0, 768, 1024]]}]
        rows = map_signatures(limits, table)
        self.assertEqual([row["group"] for row in rows], [1, 2, 3, 1])
        self.assertEqual(rows[0]["pages"], [0, 3, 4])
        self.assertEqual(rows[2]["height"], 1)
        self.assertEqual(rows[1]["alignment"], 256)
        self.assertEqual(map_signatures([{}], table), [])

    def test_stride_inferred_through_empty_records(self):
        probe = object.__new__(Probe)
        probe.size = 8192
        probe.ram = np.zeros((50, probe.size), dtype=np.uint8)
        for index in (0, 3, 7):
            offset = 510+index*48
            probe.ram[:, offset:offset+39] = 1
            probe.ram[:, offset+7] = np.arange(50)+20
            probe.ram[:, offset+10] = 15+index
        rows = probe.actor_table(517, 520)
        self.assertEqual((rows[0]["offset"], rows[0]["stride"]), (510, 48))
