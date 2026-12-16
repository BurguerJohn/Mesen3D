"""Check the shipped stage, not a portrait-only mesh exported for a close-up."""
from array import array
from pathlib import Path
import math
import struct
import sys

HEADER = struct.Struct("<8s4I")
SHAPE = struct.Struct("<32sII")
PLACE = struct.Struct("<II16f")
VERTEX = struct.Struct("<3f3b6xB2x")
JOINT_COUNT = 73
REQUIRED = {"Mickey", "Guard", "Nightwing", "Serpent", "Magician", "Pendulum", "Otter", "Starfish"}


def validate_vertices(source, count):
    while count:
        batch = min(count, 16384)
        data = source.read(batch * VERTEX.size)
        if len(data) != batch * VERTEX.size:
            raise ValueError("Dados de vértice incompletos em Treetops.")
        for x, y, z, nx, ny, nz, joint in VERTEX.iter_unpack(data):
            if not (math.isfinite(x) and math.isfinite(y) and math.isfinite(z)):
                raise ValueError("Coordenada não finita em Treetops.")
            if joint >= JOINT_COUNT:
                raise ValueError(f"Índice de junta inválido em Treetops ({joint}).")
            if not (nx or ny or nz):
                raise ValueError("Normal nula em Treetops.")
        count -= batch


def validate_stage(path):
    with path.open("rb") as source:
        tag, count, placed, vertices, indices = HEADER.unpack(source.read(HEADER.size))
        if (tag != b"MQSTAGE3" or not 1 <= count <= 1024 or not 1 <= placed <= 80000
                or not 1 <= vertices <= 4000000 or not 1 <= indices <= 20000000 or indices % 3):
            raise ValueError(f"Invalid stage header in {path}")
        size = HEADER.size + count * SHAPE.size + placed * PLACE.size + vertices * VERTEX.size + indices * 4
        if size != path.stat().st_size:
            raise ValueError(f"Invalid stage size in {path}")
        names = set()
        for _ in range(count):
            key, start, length = SHAPE.unpack(source.read(SHAPE.size))
            name = key.split(b"\0")[0].decode("utf-8")
            if not name or key[-1] or name in names or not length or start + length > indices or length % 3:
                raise ValueError(f"Invalid mesh {name!r} in {path}")
            names.add(name)
        if not REQUIRED <= names:
            raise ValueError(f"Missing stage meshes: {sorted(REQUIRED - names)}")
        areas = set()
        for _ in range(placed):
            shape, layer, *coords = PLACE.unpack(source.read(PLACE.size))
            if shape >= count or not all(map(math.isfinite, coords)):
                raise ValueError(f"Invalid stage instance in {path}")
            areas.add(layer >> 4)
        if areas != {0, 1, 2, 3}:
            raise ValueError("Missing or invalid Treetops areas")
        validate_vertices(source, vertices)
        data = array("I")
        data.fromfile(source, indices)
        if sys.byteorder == "big":
            data.byteswap()
        if max(data) >= vertices:
            raise ValueError(f"Invalid vertex reference in {path}")
        return count, placed


def validate_atlas(path):
    with path.open("rb") as source:
        tag, width, height = struct.unpack("<8sII", source.read(16))
        if (tag != b"MQTYPE01" or not 1 <= width <= 4096 or not 1 <= height <= 4096
                or path.stat().st_size != 16 + 256 * 8 + width * height * 4):
            raise ValueError(f"Invalid atlas in {path}")
        for _ in range(256):
            x, y, w, h = struct.unpack("<4H", source.read(8))
            if x + w > width or y + h > height:
                raise ValueError(f"Invalid glyph bounds in {path}")


def validate_scene(root):
    stats = validate_stage(root / "assets/treetops.mq3")
    validate_atlas(root / "assets/storybook.mqi")
    return stats


if __name__ == "__main__":
    meshes, instances = validate_scene(Path(__file__).resolve().parents[1])
    print(f"Treetops: {meshes} meshes, {instances} instances, 4 areas")
