"""Compile evaluated Blender objects to pack space. No original vertex IDs required."""
from collections import defaultdict
from contextlib import contextmanager
import numpy as np

from .binding import read_values, rest_pose, sources, unchanged
from .formats import Bundle, Mesh, limits
from .paint import loop_colors, surface_colors


def field(mesh, name, default, width=1):
    attr = mesh.attributes.get("m3d_" + name)
    if attr is None:
        return np.full((len(mesh.vertices), width), default, np.float32).squeeze(axis=1) if width == 1 else default
    if attr.domain != "POINT":
        raise ValueError(f"{mesh.name} · atributo m3d_{name} precisa estar nos pontos.")
    result = read_values(attr.data, "vector" if width > 1 else "value", width)
    if not np.isfinite(result).all():
        raise ValueError(f"{mesh.name} · atributo m3d_{name} não finito.")
    return result if width > 1 else result.ravel()


def prop(obj, name, default=None):
    # Evaluated objects may not be linked into the original collections.
    obj = obj.original
    if name in obj:
        return obj[name]
    for collection in obj.users_collection:
        if name in collection:
            return collection[name]
    return default


@contextmanager
def evaluated(obj, graph):
    final = obj.evaluated_get(graph)
    mesh = final.to_mesh(preserve_all_data_layers=True, depsgraph=graph)
    try:
        if not mesh or not mesh.polygons:
            raise ValueError(f"{obj.name} · o objeto avaliado está sem faces.")
        mesh.calc_loop_triangles()
        limits(len(mesh.vertices), len(mesh.loop_triangles)*3)
        yield final, mesh
    finally:
        final.to_mesh_clear()


def joint_hint(obj, model, slot=None):
    fallback = prop(obj, "m3d_joint", slot)
    if fallback is not None:
        return fallback
    for name in (obj.name, *(collection.name for collection in obj.original.users_collection)):
        label, _, suffix = name.rpartition(".")
        if name.casefold() in model.joints:
            return name
        if suffix.isdecimal() and label.casefold() in model.joints:
            return label
    return None


def skin(obj, mesh, model, slot):
    """MQ uses the strongest influence. MSH3 supports two normalized influences."""
    fallback = joint_hint(obj, model, slot)
    if fallback is None and not obj.vertex_groups:
        raise ValueError(f"{obj.name} · defina m3d_joint ou use grupos com nomes do rig.json.")
    number = model.joint(fallback) if fallback is not None else min(model.joints.values())
    primary = np.full(len(mesh.vertices), number, np.int32)
    secondary = np.zeros_like(primary)
    weight = np.zeros(len(primary), np.float32)
    if obj.get("m3d_slot") == number:
        primary[:] = np.rint(field(mesh, "primary", number))
        if not model.shape:
            secondary[:] = np.rint(field(mesh, "secondary", 0))
            weight[:] = np.clip(field(mesh, "weight", 0), 0, 1)
    groups = {}
    armature = obj.find_armature()
    for group in obj.vertex_groups:
        if armature and group.name not in armature.data.bones:
            continue
        try:
            groups[group.index] = model.joint(group.name)
        except ValueError:
            # Other groups may be masks for modifiers, not bones.
            if armature or fallback is None:
                raise
    if groups:
        for i, vertex in enumerate(mesh.vertices):
            influences = sorted(((item.weight, groups[item.group]) for item in vertex.groups
                                 if item.group in groups and item.weight > 0), reverse=True)
            if not influences:
                if fallback is None:
                    raise ValueError(f"{obj.name} · vértice {i} sem junta ou peso.")
                continue
            total, primary[i] = influences[0]
            secondary[i], weight[i] = 0, 0
            if len(influences) > 1 and not model.shape:
                other, second = influences[1]
                if second == 0:
                    primary[i], second = second, primary[i]
                    other, total = total, other
                secondary[i] = second
                weight[i] = other/(total+other)
    elif fallback is None:
        raise ValueError(f"{obj.name} · não há grupos correspondentes em rig.json.")
    for index in np.union1d(primary, secondary[secondary != 0]):
        model.joint(index)
    return primary, secondary, weight


class MeshCompiler:
    def __init__(self, model, record=None):
        self.model = model
        self.scale = float(record["scale"]) if record else .05
        self.pose = rest_pose(model)
        self.atlases = {}
        if not record and model.hidden:
            # Hidden is a display hint for the neutral preview. A complete
            # source also authors expression and accessory meshes at rest.
            self.pose[list(model.hidden)] = np.eye(4, dtype=np.float32)[:3]
        if record:
            for number, values in record["pose"].items():
                self.pose[model.joint(number)] = np.asarray(values, np.float32).reshape(3, 4)
        if not np.isfinite(self.pose).all() or not 0 < self.scale < 1.e5:
            raise ValueError(f"{model.name} · transformação de referência inválida.")

    def compile(self, obj, graph):
        with evaluated(obj, graph) as (final, mesh):
            return self.convert(final, mesh)

    def convert(self, obj, mesh):
        model = self.model
        primary, secondary, weight = skin(obj, mesh, model, obj.get("m3d_slot"))
        source = read_values(mesh.vertices, "co", 3)
        world = np.asarray(obj.matrix_world, np.float32)
        if not np.isfinite(world).all() or not np.isfinite(source).all():
            raise ValueError(f"{obj.name} · coordenada não finita.")
        linear = world[:3, :3]
        if abs(np.linalg.det(linear)) < 1.e-14:
            raise ValueError(f"{obj.name} · escala nula. Confira a transformação do objeto.")
        position = (source @ linear.T + world[:3, 3]) / self.scale
        matrices = self.pose[primary]
        blend = secondary != 0
        if blend.any():
            matrices[blend] += (self.pose[secondary[blend]] - matrices[blend])*weight[blend, None, None]
        basis = matrices[:, :, :3]
        if np.any(np.abs(np.linalg.det(basis)) < 1.e-9):
            raise ValueError(f"{obj.name} · junta oculta ou escala nula. Use uma pose com a peça visível.")
        inverse = np.linalg.inv(basis)
        points = np.einsum("nij,nj->ni", inverse, position - matrices[:, :, 3])
        # Keep loop normals and colors until after triangulation, preserving
        # creases and UV seams when two corners share a Blender vertex.
        vertices = read_values(mesh.loops, "vertex_index", dtype=np.int32).ravel()
        faces = read_values(mesh.loop_triangles, "loops", 3, np.int32)
        world_normals = read_values(mesh.corner_normals, "vector", 3) @ np.linalg.inv(linear)
        normals = np.einsum("ni,nij->nj", world_normals, basis[vertices])
        lengths = np.linalg.norm(normals, axis=1)
        normals /= np.maximum(lengths, 1.e-12)[:, None]
        if not np.isfinite(normals).all():
            raise ValueError(f"{obj.name} · normais não finitas.")
        if np.any(lengths < 1.e-10):
            faces = faces[(lengths[faces] >= 1.e-10).all(axis=1)]
            if not len(faces):
                raise ValueError(f"{obj.name} · sem triângulos com normais válidas.")
        if np.linalg.det(linear) < 0:
            faces = faces[:, [0, 2, 1]]
        output = np.zeros(len(vertices), model.dtype)
        output["p"] = points[vertices]
        texcoords, surfaces, slots = None, (), None
        if model.shape:
            output["color"][:, :3] = loop_colors(obj, mesh, vertices)
        else:
            colors, texcoords, surfaces, slots = surface_colors(obj, mesh, vertices, model.role, self.atlases)
            output["color"][:, :3] = colors
        output["joint"] = (primary | (secondary << 8))[vertices]

        def byte(name, default):
            value = obj.get("m3d_" + name)
            data = field(mesh, name, default) if value is None else np.full(len(primary), float(value))
            if not np.isfinite(data).all() or np.any((data < -.5) | (data > 255.5)):
                raise ValueError(f"{obj.name} · m3d_{name} deve estar entre 0 e 255.")
            return np.clip(np.rint(data), 0, 255)[vertices]

        output["color"][:, 3] = byte("ink", 255 if model.shape else 0)
        if model.shape:
            output["normal"][:, :3] = np.rint(normals * 127)
            for name, default in (("wind", 0), ("flex", 0), ("style", 1)):
                output[name] = byte(name, default)
        else:
            output["normal"] = normals
            uv = field(mesh, "uv", points, 3).copy()
            uv[blend, 2] = weight[blend]
            output["uv"] = uv[vertices]
        # Deduplicate only byte-identical corners that belong to the same
        # Blender vertex. Independent surfaces may happen to coincide.
        keys = np.column_stack((vertices.view(np.uint32), output.view("<u4").reshape(len(output), -1)))
        if texcoords is not None:
            keys = np.column_stack((keys, texcoords.view("<u4")))
        keys = np.ascontiguousarray(keys).view((np.void, keys.shape[1]*4)).ravel()
        _, first, mapping = np.unique(keys, return_index=True, return_inverse=True)
        result = Mesh(output[first], mapping.ravel()[faces].astype("<u4"),
                      texcoords[first] if texcoords is not None else None, surfaces,
                      slots[faces[:, 0]] if slots is not None else None)
        result.validate(model)
        return result


class Compiler:
    def __init__(self, rig, assets, selected=None):
        self.rig, self.assets = rig, assets
        self.selected = selected
        self.bundles = {}

    def bundle(self, model):
        if model.asset not in self.bundles:
            self.bundles[model.asset] = Bundle(self.assets / model.asset, self.rig)
        return self.bundles[model.asset]

    def save(self):
        for bundle in self.bundles.values():
            if bundle.replacements:
                bundle.save()

    def collect(self, scene, target=None):
        records = sources(scene)
        groups = defaultdict(list)
        for obj in scene.objects:
            if obj.type != "MESH" or obj.get("m3d_ignore"):
                continue
            key = str(prop(obj, "m3d_instance", ""))
            label = prop(obj, "m3d_model")
            if not label and not records and target:
                label = target.name
            if not label and prop(obj, "m3d_joint") is not None:
                label = target.name if target else scene.get("m3d_actor")
                if not label:
                    hint = str(prop(obj, "m3d_joint")).casefold()
                    choices = {record["model"] for record in records.values()
                               if hint in self.rig.model(record["model"]).joints}
                    if len(choices) != 1:
                        raise ValueError(f"{obj.name} · indique m3d_model ou vincule à coleção de um ator.")
                    label = choices.pop()
            if not label:
                continue
            model = self.rig.model(label)
            if target and target != model:
                continue
            if not key and records:
                matches = [k for k, rec in records.items() if rec["model"] == model.name]
                if len(matches) != 1:
                    raise ValueError(f"{obj.name} · vincule o objeto à coleção do modelo desejado.")
                key = matches[0]
            if key and (key not in records or records[key]["model"] != model.name):
                raise ValueError(f"{obj.name} · a instância não corresponde ao modelo.")
            groups[key if records else model.name].append(obj)
        if not records:
            records = {name: {"model": name, "parts": [], "whole": True} for name in groups}
        return records, groups

    def compile_scene(self, scene, graph, target=None):
        records, groups = self.collect(scene, target)
        edits = {}
        for key, record in records.items():
            model = self.rig.model(record["model"])
            if target and target != model:
                continue
            objects = groups[key]
            if record.get("whole"):
                key = ""
            if not objects and not record["parts"]:
                continue
            slots = defaultdict(list)
            for obj in objects:
                slots[obj.get("m3d_slot")].append(obj)
            changed = {model.joint(index) for index in record.get("replace", [])}
            if record.get("signatures"):
                saved = record["signatures"]
                original = self.bundle(model).extract(model)
                current = original.signatures(record["parts"])
                # A study can be taken from a previous candidate. If the
                # procedural build lacks a prior edit, restore that part from
                # the clean actor instead of silently reverting it.
                changed.update(model.joint(slot) for slot, checksum in saved.items()
                               if current.get(slot) != checksum)
            for slot in record["parts"]:
                items = slots[slot]
                if len(items) != 1 or not unchanged(items[0]):
                    changed.add(model.joint(slot))
            if not changed and not slots[None] and key:
                continue
            if model.name in edits:
                raise ValueError(f"{model.name} · edite uma instância por vez.")
            converter = MeshCompiler(model, record if key else None)
            parts = [converter.compile(item, graph) for item in objects
                     if not key or item.get("m3d_slot") is None or item.get("m3d_slot") in changed]
            if key:
                # A new accessory may share a joint with existing geometry.
                # Include that joint in the replacement so repeated builds
                # never accumulate a second copy of the accessory.
                included = set(changed)
                for part in parts:
                    changed.update(int(slot) for slot in np.unique(part.owners))
                for slot in sorted(changed - included):
                    parts.extend(converter.compile(obj, graph) for obj in slots[slot])
            for destination in self.rig.targets(model):
                if self.selected is not None and destination.asset not in self.selected:
                    continue
                if destination == model:
                    self.bundle(model).replace(model, parts, changed if key else None)
                    continue
                # Shared source, smaller rig (for example, a household cast).
                # Filter on ownership before merging to avoid reusing a slot
                # that belongs to another actor in the destination mesh.
                keep = set(destination.joints.values())
                edits_here = keep & changed if key else keep
                if edits_here:
                    subset = [part.select(np.isin(part.owners, list(keep))) for part in parts]
                    self.bundle(destination).replace(destination, [p for p in subset if len(p.faces)], edits_here)
            edits[model.name] = dict(vertices=sum(len(p.vertices) for p in parts), key=key,
                                     changed=sorted(changed), objects=objects, model=model)
        if not edits:
            raise ValueError("Nenhuma edição encontrada. Edite uma peça ou vincule o novo objeto com m3d_joint.")
        return edits
