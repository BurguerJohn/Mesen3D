"""A study identifies the actor and the posed coordinate space, independently of topology."""
import hashlib
import json

import numpy as np


def read_values(data, field, count=1, dtype=np.float32):
    values = np.empty((len(data), count), dtype)
    data.foreach_get(field, values.ravel())
    return values


def sources(scene):
    return json.loads(scene.get("m3d_sources", "{}"))


def set_sources(scene, data):
    scene["m3d_sources"] = json.dumps(data, separators=(",", ":"))


def rest_pose(model):
    count = max(model.joints.values()) + 1
    result = np.tile(np.eye(4, dtype=np.float32)[:3], (count, 1, 1))
    if model.rest:
        result[:] = np.array(model.rest, dtype=np.float32).reshape(-1, 3, 4)[:count]
    if model.hidden:
        result[list(model.hidden)] = 0
    return result


def register(records, model, matrices, scale):
    key = str(len(records))
    indices = sorted(set(model.joints.values()))
    poses = {str(i): matrices[i].reshape(-1).tolist() for i in indices}
    records[key] = dict(model=model.name, asset=model.asset, pose=poses, scale=scale, parts=[])
    return key


def vertex_field(mesh, name, data):
    count = 1 if data.ndim == 1 else data.shape[1]
    attr = mesh.attributes.new("m3d_" + name, "FLOAT" if count == 1 else "FLOAT_VECTOR", "POINT")
    attr.data.foreach_set("value" if count == 1 else "vector", np.ascontiguousarray(data, np.float32).ravel())


def bind(obj, model, record, key, slot, vertices):
    """Attributes carry material and original skin data through a bevel or subdivision.
    A clean remesh may discard them all. The object's joint remains sufficient.
    """
    obj["m3d_model"] = model.name
    obj["m3d_instance"] = key
    obj["m3d_joint"] = slot
    obj["m3d_slot"] = slot
    collection = obj.users_collection[0]
    if "m3d_instance" not in collection:
        collection["m3d_instance"] = key
        collection["m3d_model"] = model.name
    obj["m3d_asset"] = model.asset
    if slot not in record["parts"]:
        record["parts"].append(slot)
    if vertices is None:
        return
    mesh = obj.data
    # Voxel remesh can discard every point attribute. Keep a representative
    # sRGB color on the object itself until the artist repaints the part.
    colors = vertices["color"][:, :3]
    obj["m3d_paint_base"] = (np.median(colors, axis=0) / 255.).tolist()
    primary = vertices["joint"] & 255
    if np.any(primary != slot):
        vertex_field(mesh, "primary", primary)
    vertex_field(mesh, "ink", vertices["color"][:, 3])
    if model.shape:
        for field in ("style", "wind", "flex"):
            vertex_field(mesh, field, vertices[field])
    else:
        vertex_field(mesh, "uv", vertices["uv"])
        secondary = vertices["joint"] >> 8
        if secondary.any():
            vertex_field(mesh, "secondary", secondary)
            vertex_field(mesh, "weight", np.where(secondary > 0, vertices["uv"][:, 2], 0))


def fingerprint(obj):
    """Only recompile changed parts. A mismatch is an edit, never an error."""
    mesh = obj.data
    h = hashlib.sha256()
    for data, field, count, dtype in (
            (mesh.vertices, "co", 3, np.float32), (mesh.loops, "vertex_index", 1, np.int32),
            (mesh.polygons, "loop_start", 1, np.int32), (mesh.polygons, "material_index", 1, np.int32),
            (mesh.polygons, "use_smooth", 1, np.bool_)):
        h.update(read_values(data, field, count, dtype).tobytes())
    for layer in mesh.color_attributes:
        h.update(read_values(layer.data, "color", 4).tobytes())
    for attr in mesh.attributes:
        if attr.name.startswith("m3d_"):
            width = 3 if attr.data_type == "FLOAT_VECTOR" else 1
            h.update(read_values(attr.data, "vector" if width == 3 else "value", width).tobytes())
    for slot in obj.material_slots:
        material = slot.material
        if material:
            h.update(material.name.encode())
            h.update(bytes(np.asarray(material.diffuse_color, np.float32)))
            if material.node_tree:
                for node in material.node_tree.nodes:
                    h.update(node.type.encode())
                    if node.type == "BSDF_PRINCIPLED":
                        color = node.inputs["Base Color"]
                        h.update(bytes(np.asarray(color.default_value, np.float32)))
                        h.update(str(color.is_linked).encode())
    h.update(str(obj.get("m3d_joint")).encode())
    h.update(bytes(np.asarray(obj.matrix_world, dtype=np.float32)))
    return h.hexdigest()


def unchanged(obj):
    return (not obj.modifiers and not obj.data.shape_keys and not obj.vertex_groups
            and not any("m3d_" + name in obj for name in ("ink", "style", "wind", "flex"))
            and not any(slot.material and slot.material.node_tree and
                        any(node.type in ("TEX_IMAGE", "RGB") for node in slot.material.node_tree.nodes)
                        for slot in obj.material_slots)
            and obj.get("m3d_original") == fingerprint(obj))
