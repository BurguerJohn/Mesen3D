"""Pose the renderer's MSH3 geometry for a single Blender study."""
import json
from pathlib import Path
from math import cos, radians, sin
import struct

import numpy as np

STUDIO = json.loads((Path(__file__).parents[1] / "studio.json").read_text(encoding="utf-8"))
ROOMS = {room["id"]: room for room in STUDIO["rooms"]}
VERTEX = np.dtype([("p", "<3f"), ("normal", "<3f"), ("uv", "<3f"),
                   ("color", "4u1"), ("joint", "<u4")])


def transform(xyz, matrices, index):
    rows = matrices[index]
    return np.einsum("nij,nj->ni", rows[:, :, :3], xyz) + rows[:, :, 3]


def smooth(a, b, x):
    t = np.clip((x-a)/(b-a), 0, 1)
    return t*t*(3-2*t)


class FairMotion:
    """Vertex offsets from shape() in scene.hlsl, evaluated once at the captured time."""
    def __init__(self, center, direction, span, room, age):
        self.center, self.eye, self.span = center, direction, span
        self.effects, self.age = room["effects"], age

    def apply(self, xyz, vertices):
        age = self.age
        kind = vertices["color"][:, 3]
        static = vertices["joint"] == 0
        uv = vertices["uv"]
        tree = static & ((kind == 17) | (kind == 22))
        distance = max(42., self.span * .32)
        front = (uv[tree] - self.center) @ self.eye
        xyz[tree, 2] -= 124 * smooth(distance, distance + 22, front)
        xyz[tree, :2] += .34 * np.sin(xyz[tree, 2:3]*.16 + age*2 + xyz[tree, :2]*.12)
        leaves = tree & (kind == 22)
        xyz[leaves, 0] += .19 * np.sin(age*3.1 + xyz[leaves, 0]*.46 + xyz[leaves, 2]*.4)
        grass = static & (kind == 8)
        breeze = np.sin(xyz[grass, :2] @ (.43, .23) + age*3.7)
        xyz[grass, 0] += smooth(.064, 1.59, xyz[grass, 2]) * breeze * .17
        if "fountain" in self.effects:
            water = static & (kind == 19)
            d = xyz[water, :2] - (0, 128/.65)
            spout = smooth(39, 46, xyz[water, 2])
            xyz[water, :2] += spout[:, None] * (.41*sin(age*4.2), .32*cos(age*3.72))
            xyz[water, 2] += spout * (.86*sin(age*5.3)+.32*np.sin(age*8.1+d[:, 0]))
            z = xyz[water, 2]
            spray = smooth(4.2, 5.4, z) * (1-smooth(6.7, 10., z))
            xyz[water, :2] += spray[:, None] * .32 * np.sin(age*7.6+d*2.16)
        flags = static & (kind == 20)
        cloth = flags & ("festival" in self.effects) & (uv[:, 2] == 1)
        d = np.abs(xyz[cloth, 0] - uv[cloth, 0])
        wave = age*6.2 - .47*d + .024*uv[cloth, 1] + .17*uv[cloth, 0]
        flutter = np.minimum(d/16., 1) * (1+.28*np.sin(2.4*age+xyz[cloth, 1]*.036))
        xyz[cloth, 1] += flutter * (2.97*np.sin(wave)+.64*np.sin(1.91*wave+xyz[cloth, 2]*.12))
        xyz[cloth, 0] += flutter * .59*np.cos(wave)
        xyz[cloth, 2] += flutter * (1.44*np.cos(wave)+.62*np.sin(wave*1.73))
        flags &= ~cloth
        xyz[flags, 0] += .53*np.sin(age*3.7+xyz[flags, 2]*.07+xyz[flags, 0]*.33)
        xyz[flags, 1] += .94*np.sin(age*4+xyz[flags, 0]*.44+xyz[flags, 2]*.071)
        balloons = static & (kind == 21)
        if "festival" in self.effects:
            wave = age*2.27 + uv[balloons, 0]*.04 + uv[balloons, 1]*.033
            tether = smooth(0, 31, xyz[balloons, 2] - uv[balloons, 2])
            xyz[balloons, 0] += tether * (2.48*np.sin(wave)+1.18*np.cos(wave*1.62))
            xyz[balloons, 1] += tether * .81*np.sin(wave*1.47)
            xyz[balloons, 2] += tether * (.92*np.cos(wave+.08*xyz[balloons, 0])+.42*np.sin(wave*2.49))
        else:
            xyz[balloons, 0] += .78*np.sin(age*2.4+.013*xyz[balloons, 1])
            xyz[balloons, 2] += .65*np.cos(age*2.3+.021*xyz[balloons, 0])


def load(workspace, path, matrices, room, group, motion=None):
    with path.open("rb") as stream:
        tag, nv, ni = struct.unpack("<4sII", stream.read(12))
        if tag != b"MSH3" or not nv or not ni or ni % 3 or path.stat().st_size != 12 + 44*nv + 4*ni:
            raise ValueError(f"Invalid mesh {path}")
        vertices = np.fromfile(stream, VERTEX, nv)
        faces = np.fromfile(stream, "<u4", ni).reshape(-1, 3)
    primary = vertices["joint"] & 255
    secondary = vertices["joint"] >> 8
    points = vertices["p"]
    xyz = transform(points, matrices, primary)
    blend = secondary > 0
    if blend.any():
        other = transform(points[blend], matrices, secondary[blend])
        xyz[blend] += (other - xyz[blend]) * vertices["uv"][blend, 2:3]
    if motion:
        motion.apply(xyz, vertices)
    if "outdoor" not in room["effects"]:
        quilt = primary == 51
        xy = points[quilt, :2]
        d = (xy - (40, -8.1)) / (10.4, 19.)
        t = np.clip((np.abs(xy[:, 0]-40)-12)/4, 0, 1)
        xyz[quilt] = points[quilt]
        xyz[quilt, 2] += (matrices[51, 0, 3] * 6.92 * np.exp(-np.sum(d*d, axis=1))
                          * (1-t*t*(3-2*t)))
    # The game parks inactive joints at z=-900 with effectively zero scale.
    faces = faces[np.all(xyz[faces, 2] > -700, axis=1)]
    color = vertices["color"].astype(np.float32) / 255
    color[:, 3] = 1
    binding = (path.name, vertices, matrices)
    workspace.pieces(group, path.stem, xyz, faces, color, primary, binding)


def buffers(name, raw):
    tag, nv, ni = struct.unpack_from("<4sII", raw)
    if name not in ("actors.mesh", "crono.mesh", "gato.mesh") or tag != b"MSH3":
        raise ValueError(f"Not a character mesh: {name}")
    return (np.frombuffer(raw, VERTEX, nv, 12),
            np.frombuffer(raw, "<u4", ni, 12 + 44*nv).reshape(-1, 3))


def build(workspace, assets, scene, room):
    room = ROOMS[room]
    outdoor = "outdoor" in room["effects"]
    data = np.fromfile(scene, "<f4")
    matrices = data[:-8].reshape(-1, 3, 4)
    x, y, z, yaw, pitch, span, day, age = data[-8:]
    a, p = radians(yaw), radians(pitch)
    direction = (sin(a)*cos(p), -cos(a)*cos(p), sin(p))
    workspace.camera((x, y, z), direction, float(span))
    workspace.scene["daylight"] = float(day)
    workspace.scene["time"] = float(age)
    motion = FairMotion((x, y, z), direction, span, room, age) if outdoor else None
    load(workspace, assets / (room["mesh"] + ".mesh"), matrices, room, "Environment", motion)
    if not outdoor:
        load(workspace, assets / "actors.mesh", matrices, room, "Household")
    else:
        load(workspace, assets / "crono.mesh", matrices, room, "Crono")
        if room.get("encounter") == "Gato":
            load(workspace, assets / "gato.mesh", matrices, room, "Gato")
