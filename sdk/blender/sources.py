"""Persist one actor per Blender source and compile it from any pack generator."""
from contextlib import contextmanager
from pathlib import Path

import bpy
from mathutils import Matrix, Vector
import numpy as np

from .binding import rest_pose, set_sources, sources
from .compiler import Compiler
from .formats import Rig


def import_mesh(path, model, bundle):
    """Blender's file importers handle glTF Y-up and FBX axis metadata.
    Fit the result uniformly to the actor's posed box without changing the rig.
    """
    previous = set(bpy.context.scene.objects)
    if path.suffix.lower() == ".glb":
        bpy.ops.import_scene.gltf(filepath=str(path))
    elif path.suffix.lower() == ".fbx":
        if hasattr(bpy.ops.wm, "fbx_import"):
            bpy.ops.wm.fbx_import(filepath=str(path))
        else:
            bpy.ops.import_scene.fbx(filepath=str(path), use_anim=False)
    else:
        raise ValueError("Use um arquivo .glb ou .fbx.")
    objects = [obj for obj in bpy.context.scene.objects if obj not in previous]
    geometry = [obj for obj in objects if obj.type == "MESH"]
    if not geometry:
        raise ValueError("O arquivo importado não contém malhas.")
    bpy.context.view_layer.update()
    corners = np.array([obj.matrix_world @ Vector(point) for obj in geometry for point in obj.bound_box])
    raw = bundle.extract(model).vertices
    poses = rest_pose(model)[raw["joint"] & 255]
    visible = np.abs(np.linalg.det(poses[:, :, :3])) > 1.e-9
    points = (np.einsum("nij,nj->ni", poses[:, :, :3], raw["p"])+poses[:, :, 3])[visible]*.05
    if not len(points) or not np.isfinite(corners).all() or np.ptp(corners, axis=0).max() < .000001:
        raise ValueError("A escala do arquivo ou do modelo de referência é inválida.")
    ratio = np.ptp(points, axis=0).max()/np.ptp(corners, axis=0).max()
    center = (points.min(axis=0)+points.max(axis=0))*.5
    origin = (corners.min(axis=0)+corners.max(axis=0))*.5
    adjust = Matrix.Translation(Vector(center)) @ Matrix.Scale(float(ratio), 4) @ Matrix.Translation(-Vector(origin))
    for obj in objects:
        if obj.parent not in objects:
            obj.matrix_world = adjust @ obj.matrix_world
    for obj in geometry:
        obj["m3d_model"] = model.name
        if "m3d_joint" not in obj and not obj.find_armature():
            obj["m3d_joint"] = model.joints.get(obj.name.casefold(), min(model.joints.values()))
    bpy.context.view_layer.update()
    return geometry


def save_actor(scene, name, edit, path, bundle):
    """Write only this model, its materials, modifier inputs and rig. Keep the editable stack."""
    clean = bpy.data.scenes.new(name)
    clean["m3d_actor"] = name
    clean["m3d_format"] = 1
    clean.view_settings.view_transform = "Standard"
    clean.display.shading.color_type = "VERTEX"
    key = edit["key"]
    if key:
        source = sources(scene)[key]
        source["replace"] = edit["changed"]
        source["signatures"] = bundle.extract(edit["model"]).signatures(source["parts"])
        set_sources(clean, {key: source})
    from .compiler import joint_hint
    for obj in edit["objects"]:
        if key:
            obj["m3d_instance"] = key
        obj["m3d_model"] = name
        joint = joint_hint(obj, edit["model"])
        if joint is not None:
            obj["m3d_joint"] = joint
        for linked in (obj, obj.find_armature(), *(getattr(mod, "object", None) for mod in obj.modifiers)):
            while linked is not None and linked.name not in clean.objects:
                clean.collection.objects.link(linked)
                linked = linked.parent
        for slot in obj.material_slots:
            material = slot.material
            if not material or not material.node_tree:
                continue
            for node in material.node_tree.nodes:
                if node.type == "TEX_IMAGE" and node.image:
                    clean.display.shading.color_type = "TEXTURE"
                    if node.image.is_dirty or not node.image.packed_file:
                        node.image.pack()
    # Run only in a disposable background process. Saving the whole isolated
    # scene avoids partial-write crashes in Blender's view-layer copy.
    if not bpy.app.background or path.exists():
        raise ValueError("O modelo limpo exige uma nova saída temporária.")
    bpy.context.window.scene = clean
    bpy.context.view_layer.update()
    for other in list(bpy.data.scenes):
        if other != clean:
            bpy.data.scenes.remove(other)
    for image in bpy.data.images:
        image.use_fake_user = False
    for text in list(bpy.data.texts):
        bpy.data.texts.remove(text)
    bpy.data.orphans_purge(do_recursive=True)
    for screen in bpy.data.screens:
        for area in screen.areas:
            if area.type == "VIEW_3D":
                space = area.spaces.active
                space.shading.color_type = clean.display.shading.color_type
                space.region_3d.view_perspective = "ORTHO"
                meshes = [obj for obj in clean.objects if obj.type == "MESH"]
                points = np.array([obj.matrix_world @ Vector(p) for obj in meshes for p in obj.bound_box])
                space.region_3d.view_location = Vector(.5*(points.min(axis=0)+points.max(axis=0)))
                space.region_3d.view_distance = max(.05, np.ptp(points, axis=0).max()*1.6)
    bpy.ops.wm.save_as_mainfile(filepath=str(path), compress=True, copy=True)


@contextmanager
def load_source(path, model, bundle):
    """Load data without running scripts or replacing the generator's current scene."""
    window = bpy.context.window
    old = window.scene
    if path.suffix.lower() == ".blend":
        with bpy.data.libraries.load(str(path), link=False) as (available, loaded):
            if not available.scenes:
                raise ValueError(f"{path.name} não tem uma cena.")
            loaded.scenes = [model.name] if model.name in available.scenes else [available.scenes[0]]
        scene = loaded.scenes[0]
    else:
        scene = bpy.data.scenes.new(model.name)
    try:
        window.scene = scene
        if path.suffix.lower() != ".blend":
            import_mesh(path, model, bundle)
        bpy.context.view_layer.update()
        yield scene, bpy.context.evaluated_depsgraph_get()
    finally:
        window.scene = old
        bpy.data.scenes.remove(scene)


def apply_overrides(pack, assets=None, output=None):
    """Called after the procedural pass, before packaging or AO baking."""
    pack = Path(pack)
    if not (pack / "blender/models_src").is_dir():
        return {}
    compiler = Compiler(Rig(pack), Path(output) if output else pack / "assets", assets)
    counts = {}
    for model, path in compiler.rig.sources(assets):
        with load_source(path, model, compiler.bundle(model)) as (scene, graph):
            edits = compiler.compile_scene(scene, graph, target=model)
            counts[model.name] = edits[model.name]["vertices"]
            print("Mesen3D", path.name, counts[model.name], "vértices")
    compiler.save()
    return counts
