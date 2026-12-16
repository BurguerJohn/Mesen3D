"""Reconstruct one Treetops draw list from the renderer's joint and instance buffers."""
import math
import struct

import numpy as np

VERTEX = np.dtype([("p", "<3f"), ("normal", "4i1"), ("color", "4u1"), ("style", "u1"),
                   ("joint", "u1"), ("wind", "u1"), ("flex", "u1")])
GROUPS = ("Scenery", "Player", "Creatures", "Treasure", "Leaves", "Mist", "Effects", "Interior")


class Stage:
    def __init__(self, path):
        with path.open("rb") as stream:
            tag, ns, nparts, nv, ni = struct.unpack("<8s4I", stream.read(24))
            if tag != b"MQSTAGE3" or path.stat().st_size != 24+40*ns+72*nparts+24*nv+4*ni:
                raise ValueError("Invalid Treetops geometry")
            self.shapes = [struct.unpack("<32sII", stream.read(40)) for _ in range(ns)]
            stream.seek(72*nparts, 1)
            self.vertices = np.fromfile(stream, VERTEX, nv)
            self.indices = np.fromfile(stream, "<u4", ni)
        self.cache = {}

    def shape(self, index):
        if index not in self.cache:
            label, start, count = self.shapes[index]
            ids, local = np.unique(self.indices[start:start+count], return_inverse=True)
            self.cache[index] = (label.split(b"\0")[0].decode(), self.vertices[ids], local.reshape(-1, 3), ids)
        return self.cache[index]


def sway(points, vertices, clock):
    wind = vertices["wind"].astype(np.float32) / 255
    x, y, z = points.T
    phase = clock * 1.6 + x * .048 + z * .039 + y * .042
    x += wind * (1.03*np.sin(phase)+.42*np.sin(phase*2.6))
    y += wind * .39*np.cos(phase)
    z += wind * .64*np.sin(phase*1.74+.6)
    water = vertices["style"] == 13
    z[water] += (.74*np.sin(x[water]*.185+clock*3.27+y[water]*.112)
                 + .46*np.sin(x[water]*.071-clock*2.63-y[water]*.351))


def build(workspace, assets, scene, room):
    with scene.open("rb") as stream:
        n, count, x, z, dip, frame = struct.unpack("<II4f", stream.read(24))
        joints = np.fromfile(stream, "<f4", 16*n).reshape(n, 4, 4)
        instances = np.fromfile(stream, "<u4", 2*count).reshape(count, 2)
    stage = Stage(assets / "treetops.mq3")
    # The shader shears the vertical coordinate by depth. Compensate for
    # the pitch's cosine with pixel aspect to preserve the exact projection.
    workspace.camera((x, 0, z-1), (0, -1, dip), 256, math.sqrt(1+dip*dip))
    for shape, offset in instances:
        name, vertices, faces, ids = stage.shape(shape)
        group = GROUPS[int(joints[offset, 3, 3])]
        bones = vertices["joint"].astype(np.uint32)
        matrices = joints[offset + bones]
        xyz = np.einsum("ni,nij->nj", vertices["p"], matrices[:, :3, :3]) + matrices[:, 3, :3]
        sway(xyz, vertices, frame/60)
        colors = vertices["color"].astype(np.float32) / 255
        colors[:, :3] *= matrices[:, :3, 3] * (.58+.42*colors[:, 3:4])
        colors[:, 3] = 1
        np.clip(colors, 0, 1, out=colors)
        if group in ("Player", "Creatures", "Treasure", "Interior"):
            poses = joints[offset:offset+int(bones.max())+1, :, :3].transpose(0, 2, 1)
            binding = ("treetops.mq3", vertices, poses)
            colors = vertices["color"].astype(np.float32)/255
            colors[:, 3] = 1
            workspace.pieces(group + " · " + name, name, xyz, faces, colors, bones, binding)
        else:
            workspace.geometry(group, name, xyz, faces, colors)


def buffers(name, raw):
    tag, ns, nparts, nv, ni = struct.unpack_from("<8s4I", raw)
    if name != "treetops.mq3" or tag != b"MQSTAGE3":
        raise ValueError(f"Invalid stage: {name}")
    offset = 24 + 40*ns + 72*nparts
    return (np.frombuffer(raw, VERTEX, nv, offset),
            np.frombuffer(raw, "<u4", ni, offset + 24*nv).reshape(-1, 3))
