"""Upgrade a pre-SDK study in memory and retain the legacy array-edit API."""
import hashlib
from collections import defaultdict

import numpy as np

from sdk.blender.binding import bind, fingerprint, read_values, register, set_sources


def colors(mesh):
    attr = mesh.color_attributes.get("Paint")
    if attr is None or attr.domain != "POINT":
        raise ValueError(f"{mesh.name}: preserve a camada de cor Paint nos vértices.")
    return np.rint(read_values(attr.data, "color_srgb", 4)[:, :3] * 255)


def attribute(mesh, name, values=None):
    scalar = name == "index"
    field = "value" if scalar else "vector"
    dtype = np.int32 if scalar else np.float32
    key = ".m3d_" + name
    if values is not None:
        attr = mesh.attributes.new(key, "INT" if scalar else "FLOAT_VECTOR", "POINT")
        attr.data.foreach_set(field, np.ascontiguousarray(values, dtype).ravel())
    attr = mesh.attributes.get(key)
    if attr is None or attr.domain != "POINT":
        raise ValueError(f"{mesh.name}: mapeamento dos vértices ausente.")
    result = read_values(attr.data, field, 1 if scalar else 3, dtype)
    return result.ravel() if scalar else result


def signature(mesh):
    h = hashlib.sha256()
    h.update(read_values(mesh.loops, "vertex_index", 1, np.int32).tobytes())
    h.update(read_values(mesh.polygons, "loop_start", 1, np.int32).tobytes())
    for name in ("index", "base", "paint", "x", "y", "z"):
        h.update(attribute(mesh, name).tobytes())
    return h.hexdigest()


class LegacyStudy:
    """Recover joint matrices from the original timeline. Old per-vertex IDs
    are hints only. No topology or modifier restrictions are inherited.
    """
    scale = .05

    def __init__(self, scene, rig):
        self.scene = scene
        self.rig = rig
        self.records = {}
        self.parts = defaultdict(list)

    def camera(self, *args):
        pass

    def geometry(self, *args):
        pass

    def pieces(self, group, name, xyz, faces, colors, joints, binding=None):
        if not binding or not len(faces):
            return
        asset, raw, poses = binding[:3]
        owners = joints[faces[:, 0]]
        keys = {}
        for slot in np.unique(owners).tolist():
            model = next((m for m in self.rig.models.values() if m.asset == asset
                          and (not m.shape or m.shape == name) and slot in m.joints.values()), None)
            if not model:
                continue
            ids = np.unique(faces[owners == slot].ravel())
            if np.max(np.ptp(xyz[ids], axis=0)) < .001:
                continue
            if model.name not in keys:
                keys[model.name] = register(self.records, model, poses, self.scale)
            key = keys[model.name]
            center = xyz[ids].mean(axis=0) * self.scale
            self.parts[asset, name, slot].append((key, model, center, raw[ids]))

    @staticmethod
    def untouched(obj):
        mesh = obj.data
        if obj.modifiers or mesh.shape_keys or obj.vertex_groups:
            return False
        if not all(mesh.attributes.get(".m3d_"+key) for key in ("index", "base", "paint", "x", "y", "z")):
            return False
        if signature(mesh) != obj.get("m3d_layout") or not mesh.color_attributes.get("Paint"):
            return False
        local = read_values(mesh.vertices, "co", 3)
        transform = np.array(obj.matrix_world, dtype=np.float32)
        world = local @ transform[:3, :3].T + transform[:3, 3]
        return (np.allclose(world, attribute(mesh, "base"), atol=1.5e-5, rtol=0)
                and np.array_equal(colors(mesh), attribute(mesh, "paint"))
                and all(not s.material or s.material.name == "Paint" for s in obj.material_slots))

    def upgrade(self):
        for obj in self.scene.objects:
            if "m3d_asset" not in obj or obj.type != "MESH":
                continue
            asset, slot = obj["m3d_asset"], int(obj["joint"])
            shape = obj.name.partition(" · ")[0]
            matches = self.parts.get((asset, shape, slot), [])
            if not matches:
                matches = [part for (file, name, index), parts in self.parts.items()
                           if file == asset and index == slot for part in parts]
                if len(matches) != 1:
                    raise ValueError(f"{obj.name} · não foi possível recuperar a junta do estudo antigo.")
            # Use the original center to distinguish copies of an enemy.
            if len(matches) > 1 and obj.data.attributes.get(".m3d_base") and obj.data.vertices:
                center = attribute(obj.data, "base").mean(axis=0)
            else:
                center = np.asarray(obj.matrix_world.translation)
            key, model, _, raw = min(matches, key=lambda part: np.linalg.norm(part[2]-center))
            untouched = self.untouched(obj)
            vertices = raw if len(raw) == len(obj.data.vertices) else None
            record = self.records[key]
            bind(obj, model, record, key, slot, vertices)
            if untouched:
                obj["m3d_original"] = fingerprint(obj)
        # Some collections (e.g. scenery) were reference-only in pre-SDK
        # exports. Never interpret an unbound part as a deleted mesh.
        set_sources(self.scene, {key: r for key, r in self.records.items() if r["parts"]})


def normalized(vectors):
    return vectors / np.maximum(1.e-10, np.linalg.norm(vectors, axis=1, keepdims=True))


def adjust_normals(vertices, faces, indices, movement):
    """Update the normals near edits. Preserve existing split normals and winding."""
    touched = np.zeros(len(vertices), bool)
    touched[indices] = True
    adjacent = faces[touched[faces].any(axis=1)]
    nearby = np.unique(adjacent)
    touched[nearby] = True
    fan = faces[touched[faces].any(axis=1)]
    points = vertices["p"]

    def surface():
        triangles = points[fan]
        raw = np.cross(triangles[:, 1]-triangles[:, 0], triangles[:, 2]-triangles[:, 0])
        total = np.zeros_like(points)
        for column in fan.T:
            np.add.at(total, column, raw)
        return normalized(total[nearby])

    before = surface()
    points[indices] += movement
    after = surface()
    change = np.linalg.norm(before-after, axis=1) > .0001
    active = nearby[change]
    normal = vertices["normal"]
    factor = 127 if normal.dtype == np.int8 else 1
    original = normal[active, :3].astype(np.float32) / factor
    sign = np.where(np.sum(original * before[change], axis=1, keepdims=True) < 0, -1, 1)
    revised = normalized(original + sign*(after[change]-before[change]))
    normal[active, :3] = np.rint(revised*factor) if factor != 1 else revised


def apply_changes(vertices, faces, edits):
    indices, movement, paint = (np.concatenate(values) for values in zip(*edits))
    if (indices.min() < 0 or indices.max() >= len(vertices) or not np.isfinite(movement).all()):
        raise ValueError("Referência de vértice inválida.")
    unique, first, reverse = np.unique(indices, return_index=True, return_inverse=True)
    # The same character model can be instanced more than once. Do not let
    # the last object in Blender silently win when two edits conflict.
    if not np.allclose(movement[first][reverse], movement, atol=.0001) or not np.array_equal(
            paint[first][reverse], paint):
        raise ValueError("Edições conflitantes no mesmo modelo. Altere só uma instância.")
    moved = np.any(movement[first] != 0, axis=1)
    if moved.any():
        adjust_normals(vertices, faces, unique[moved], movement[first][moved])
    rgb = vertices["color"]
    rgb[unique, :3] = np.clip(rgb[unique, :3] + paint[first], 0, 255)
    return len(unique)
