"""Blender integration fixture. Exercises image packing across .blend saves."""
from pathlib import Path
import sys
import bpy
import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from sdk.blender.paint import study_material
from sdk.blender.formats import Model
from sdk.blender.compiler import MeshCompiler
from sdk.msh4 import Atlas

bpy.ops.wm.read_factory_settings(use_empty=True)
model = Model("Actor", "actor.mesh", "", {"head": 1}, role=3)
colors = bytes([89, 120, 70, 255, 221, 50, 30, 255, 24, 19, 71, 255, 59, 39, 160, 0])
control = bytes([10, 16, 190, 255, 4, 33, 15, 255, 11, 175, 100, 255, 15, 120, 250, 255])
atlas = Atlas(2, 2, colors, control, 1)
bpy.ops.mesh.primitive_cube_add(size=1)
cube = bpy.context.object
cube["m3d_joint"] = "head"
cube.data.materials.append(study_material(atlas))
plain = bpy.data.materials.new("Cloth")
plain.diffuse_color = (1., 0., 0., 1.)
if plain.node_tree:
    plain.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (1., 0., 0., 1.)
cube.data.materials.append(plain)
cube.data.polygons[0].material_index = 1
cube.data.uv_layers.active.data[5].uv = (1.25, -.25)
path = str(Path.cwd()/"fixture.blend")
bpy.ops.wm.save_as_mainfile(filepath=path)
bpy.ops.wm.open_mainfile(filepath=path, load_ui=False, use_scripts=False)
cube = bpy.context.scene.objects["Cube"]


def compile_cube():
    bpy.context.view_layer.update()
    return MeshCompiler(model).compile(cube, bpy.context.evaluated_depsgraph_get())


part = compile_cube()
stored = next(s.atlas for s in part.surfaces if s.atlas)
assert stored == atlas, (stored, atlas)
assert len(set(part.slots)) == 2
assert (part.texcoords == [1.25, -.25]).all(axis=1).any()
assert (part.vertices["color"][:, :3] == [255, 0, 0]).all(axis=1).any()
modifier = cube.modifiers.new("Topology", "SUBSURF")
modifier.levels = 1
detailed = compile_cube()
assert len(detailed.faces) > len(part.faces)
assert len(detailed.texcoords) == len(detailed.vertices)
assert detailed.extension()
cube.modifiers.remove(modifier)
cube.data.materials[0]["m3d_resolution"] = 1
small = next(s.atlas for s in compile_cube().surfaces if s.atlas)
assert small.width == small.height == 1, (small.width, small.height)
cube.data.uv_layers.remove(cube.data.uv_layers.active)
cube.data.update()
cube.update_tag(refresh={"DATA"})
try:
    compile_cube()
except ValueError as error:
    assert "UV" in str(error)
else:
    raise AssertionError("Missing UV accepted")
print("MSH4 Blender OK")
