"""Pack adapter for the Studio catalog. Replay in the same order as DrawPack."""
from functools import lru_cache
from itertools import product
import json
import math
import os
from pathlib import Path
import struct
import zlib

import numpy as np

from frame import timeline

ASSETS = Path(os.environ["M3D_ASSET_ROOT"]) / "assets"
STUDIO = json.loads((Path(__file__).parents[1] / "studio.json").read_text(encoding="utf-8"))
ROOMS = {room["id"]: room for room in STUDIO["rooms"]}
PARTS = json.loads((Path(__file__).parents[1] / "blender/rig.json").read_text(encoding="utf-8"))["models"]


def pose_dictionary():
    data = (ASSETS / "poses.bin").read_bytes()
    if data[:4] != b"POS3" or len(data) != 8 + 516 * struct.unpack_from("<I", data, 4)[0]:
        raise ValueError("Dicionário de poses incompatível.")
    return {tile: index for index, actor, yaw, tile in struct.iter_unpack("<BBh512s", data[8:])
            if 1 <= actor <= 16}


def sprite_id(frame, poses):
    # The four 16x16 quadrants share a fixed tile bank. DMA rewrites their
    # contents, including the quadrant that can be parked outside the screen.
    tiles = memoryview(frame)[-16384:]
    key = b"".join(tiles[32*t:32*t+64] for base in (8, 10, 12, 14) for t in (base, base+16))
    if not any(key):
        return None
    return poses.get(key, f"obj-{zlib.crc32(key):08x}")


@lru_cache(maxsize=2)
def boxes(house):
    model = PARTS["Crono-house" if house else "Crono"]
    with (ASSETS / model["asset"]).open("rb") as stream:
        tag, count, indices = struct.unpack("<4sII", stream.read(12))
        if tag not in (b"MSH3", b"MSH4") or not 0 < count <= 4_000_000:
            raise ValueError("Malha do protagonista incompatível.")
        layout = np.dtype([("point", "<f4", 3), ("extra", "V28"), ("joint", "<u4")])
        vertices = np.fromfile(stream, layout, count)
    owners = vertices["joint"] & 255
    bounds, ids = [], []
    for joint in set(model["joints"].values()):
        points = vertices["point"][owners == joint]
        if len(points):
            bounds.append(list(product(*zip(points.min(axis=0), points.max(axis=0)))))
            ids.append(joint)
    return np.array(ids, dtype=int), np.array(bounds)


def project(scene, room):
    """Project the joint boxes into a normalized 8:7 frame using the actual camera."""
    data = np.frombuffer(scene, "<f4")
    x, y, z, yaw, pitch, span = data[-8:-2]
    if span <= 0 or not np.isfinite(data).all():
        raise ValueError("Câmera inválida no catálogo.")
    angle, tilt = math.radians(yaw), math.radians(pitch)
    right = np.array([math.cos(angle), math.sin(angle), 0])
    up = np.array([-math.sin(angle)*math.sin(tilt), math.cos(angle)*math.sin(tilt), math.cos(tilt)])
    ids, points = boxes("outdoor" not in ROOMS[room]["effects"])
    transforms = data[:-8].reshape(-1, 3, 4)[ids]
    visible = np.abs(np.linalg.det(transforms[:, :, :3])) > 1.e-8
    if not visible.any():
        return None
    transforms = transforms[visible]
    world = np.einsum("nij,nkj->nki", transforms[:, :, :3], points[visible]) + transforms[:, None, :, 3]
    delta = world.reshape(-1, 3) - (x, y, z)
    screen = np.stack([128 + delta @ right * (256/span), 112 - delta @ up * (256/span)], axis=1)
    return [*screen.min(axis=0).tolist(), *screen.max(axis=0).tolist()]


def main():
    poses = pose_dictionary()
    results = {}
    for frame, scene in timeline():
        number, room = struct.unpack_from("<II", frame, 4)
        results[number] = {"pose_id": sprite_id(frame, poses), "bounds": project(scene, room)}
    Path("catalog.json").write_text(json.dumps(results, allow_nan=False), encoding="utf-8")


if __name__ == "__main__":
    main()
