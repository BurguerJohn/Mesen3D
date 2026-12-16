"""Executed by Blender in a temporary directory. No cartridge assets required."""
from pathlib import Path
import sys

import bpy
import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from sdk.blender.compiler import MeshCompiler  # noqa: E402
from sdk.blender.binding import bind, fingerprint, unchanged  # noqa: E402
from sdk.blender.formats import Mesh, Model, MQ_VERTEX  # noqa: E402
from sdk.blender.sources import import_mesh  # noqa: E402


def compile_object(obj, model):
    bpy.context.view_layer.update()
    return MeshCompiler(model).compile(obj, bpy.context.evaluated_depsgraph_get())


def test_geometry():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.mesh.primitive_cube_add(size=2)
    obj = bpy.context.object
    model = Model("Cube", "fixture.mq3", "Cube", {"head": 1, "base": 2})
    collection = obj.users_collection[0]
    collection["m3d_joint"] = "head"
    base = compile_object(obj, model)
    assert len(base.faces) == 12 and set(base.vertices["joint"]) == {1}
    obj["m3d_joint"] = "base"
    obj.modifiers.new("Smooth", "SUBSURF").levels = 1
    changed = compile_object(obj, model)
    assert len(changed.faces) == 48 and len(changed.vertices) != len(base.vertices)
    assert set(changed.vertices["joint"]) == {2}
    obj.modifiers.clear()
    obj["m3d_joint"] = "not-a-bone"
    try:
        compile_object(obj, model)
    except ValueError as failure:
        assert "junta" in str(failure)
    else:
        raise AssertionError("Unknown joint accepted")
    del obj["m3d_joint"]
    del collection["m3d_joint"]
    obj.vertex_groups.new(name="head").add(list(range(8)), .25, "REPLACE")
    obj.vertex_groups.new(name="base").add(list(range(8)), .75, "REPLACE")
    bpy.ops.object.armature_add()
    rig = bpy.context.object
    rig.data.bones[0].name = "head"
    bpy.ops.object.mode_set(mode="EDIT")
    bone = rig.data.edit_bones.new("base")
    bone.head, bone.tail = (0, 0, 0), (0, 1, 0)
    bpy.ops.object.mode_set(mode="OBJECT")
    obj.modifiers.new("Bones", "ARMATURE").object = rig
    weighted = compile_object(obj, Model("Cube", "a.mesh", "", model.joints))
    assert set(weighted.vertices["joint"]) == {2 | (1 << 8)}
    np.testing.assert_allclose(weighted.vertices["uv"][:, 2], .25)
    assert set(compile_object(obj, model).vertices["joint"]) == {2}
    obj.modifiers.clear()
    obj.vertex_groups.clear()
    obj["m3d_joint"] = "head"
    color = obj.data.color_attributes.new("Paint", "BYTE_COLOR", "CORNER")
    for index, item in enumerate(color.data):
        item.color_srgb = (1, 0, 0, 1) if index < 4 else (0, 0, 1, 1)
    painted = compile_object(obj, model)
    assert len(np.unique(painted.vertices["color"], axis=0)) == 2
    material = bpy.data.materials.new("Image")
    material.use_nodes = True
    graph = material.node_tree
    node = graph.nodes.new("ShaderNodeTexImage")
    node.image = bpy.data.images.new("Texture", width=2, height=2)
    node.image.pixels.foreach_set(np.tile([0., 1., 0., 1.], 4).astype(np.float32))
    graph.links.new(node.outputs["Color"], graph.nodes["Principled BSDF"].inputs["Base Color"])
    obj.data.materials.append(material)
    textured = compile_object(obj, model)
    assert np.all(textured.vertices["color"][:, 1] == 255)
    assert np.all(textured.vertices["color"][:, 0] == 0)


def test_remesh():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.mesh.primitive_cube_add()
    obj = bpy.context.object
    model = Model("Cube", "fixture.mq3", "Cube", {"head": 1})
    original = np.zeros(8, MQ_VERTEX)
    original["joint"] = 1
    original["color"] = (235, 174, 60, 255)
    bind(obj, model, {"parts": []}, "0", 1, original)
    material = bpy.data.materials.new("Paint")
    material.use_nodes = True
    graph = material.node_tree
    node = graph.nodes.new("ShaderNodeVertexColor")
    node.layer_name = "Paint"
    graph.links.new(node.outputs["Color"], graph.nodes["Principled BSDF"].inputs["Base Color"])
    obj.data.materials.append(material)
    obj["m3d_original"] = fingerprint(obj)
    assert unchanged(obj)
    obj["m3d_wind"] = 23
    assert not unchanged(obj)
    del obj["m3d_wind"]
    obj.data.remesh_voxel_size = .22
    bpy.ops.object.voxel_remesh()
    assert not unchanged(obj)
    mesh = compile_object(obj, model)
    assert len(mesh.faces) > 12
    assert set(mesh.vertices["joint"]) == {1}
    assert np.all(mesh.vertices["color"][:, :3] == [235, 174, 60])


class Reference:
    def extract(self, model):
        v = np.zeros(3, MQ_VERTEX)
        v["p"] = [(0, 0, 0), (40, 0, 0), (0, 15, 40)]
        return Mesh(v, np.array([[0, 1, 2]]))


def test_import():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.mesh.primitive_cube_add(size=20)
    bpy.context.object.location = (200, 0, 10)
    glb, fbx = Path.cwd() / "box.glb", Path.cwd() / "box.fbx"
    bpy.ops.export_scene.gltf(filepath=str(glb), export_format="GLB")
    bpy.ops.export_scene.fbx(filepath=str(fbx), bake_anim=False)
    model = Model("Box", "a.mq3", "Box", {"root": 0})
    for path in (glb, fbx):
        bpy.ops.wm.read_factory_settings(use_empty=True)
        obj, = import_mesh(path, model, Reference())
        result = compile_object(obj, model)
        np.testing.assert_allclose(np.ptp(result.vertices["p"], axis=0), [40, 40, 40], atol=.001)


test_geometry()
test_remesh()
test_import()
print("M3D geometry OK")
