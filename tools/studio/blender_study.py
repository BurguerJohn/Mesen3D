"""Run with background Blender. Build a non-destructive pose/geometry study."""
import math
from pathlib import Path
import runpy
import sys

import bpy
from mathutils import Vector
import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from sdk.blender.binding import bind, register, set_sources, fingerprint, rest_pose  # noqa: E402
from sdk.blender.formats import Rig, Bundle  # noqa: E402
from sdk.blender.paint import study_material  # noqa: E402


class Workspace:
    # Same unit scale as the house generators. Coordinates passed by pack
    # adapters are in their original game units until geometry is placed.
    scale = .05

    def __init__(self, rig, number, reference=None):
        self.rig = rig
        self.records = {}
        self.images = {}
        self.scene = bpy.context.scene
        self.scene.name = f"Mesen3D · {number}"
        self.scene["frame"] = number
        self.scene["m3d_capture"] = reference.name if reference else ""
        self.scene["m3d_pieces"] = 0
        self.scene.render.resolution_x = 1280
        self.scene.render.resolution_y = 1120
        self.scene.render.resolution_percentage = 100
        self.scene.render.fps = 60
        self.scene.render.engine = "BLENDER_WORKBENCH"
        self.scene.view_settings.view_transform = "Standard"
        self.scene.world = bpy.data.worlds.new("Studio")
        self.scene.world.color = (.12, .16, .23)
        self.shading(self.scene.display.shading)
        self.groups = {}
        self.material = bpy.data.materials.new("Paint")
        self.material.use_nodes = True
        graph = self.material.node_tree
        paint = graph.nodes.new("ShaderNodeVertexColor")
        paint.layer_name = "Paint"
        paint.location = (-460, 210)
        shader = graph.nodes.get("Principled BSDF")
        shader.inputs["Roughness"].default_value = .78
        graph.links.new(paint.outputs["Color"], shader.inputs["Base Color"])
        for suffix in ("snes", "3d") if reference else ():
            image = bpy.data.images.load(str(reference / f"{number}-{suffix}.png"))
            image.name = f"{suffix.upper()} · {number}"
            image.pack()
            image.use_fake_user = True
        notes = bpy.data.texts.new("README")
        notes.write("Edite a geometria livremente. Modificadores são avaliados na exportação.\n"
                    "Duplique uma peça ou vincule uma malha à coleção do ator com m3d_joint.\n"
                    "Use Paint, materiais Principled BSDF ou uma imagem UV. Veja blender/rig.json.\n"
                    "SNES e 3D ficam no Editor de Imagens. Salve uma cópia junto deste arquivo.\n"
                    "No Estúdio use Testar .blend editado ou Salvar modelo no pack.\n")

    @staticmethod
    def shading(shading):
        shading.type = "SOLID"
        shading.color_type = "VERTEX"
        shading.light = "STUDIO"
        shading.show_specular_highlight = False
        shading.show_cavity = True
        shading.cavity_type = "WORLD"
        shading.curvature_ridge_factor = .5

    def link(self, group, name, data):
        if group not in self.groups:
            collection = bpy.data.collections.new(group)
            self.scene.collection.children.link(collection)
            self.groups[group] = collection
        obj = bpy.data.objects.new(name, data)
        self.groups[group].objects.link(obj)
        return obj

    def geometry(self, group, name, xyz, faces, rgba, joint=None):
        if not len(faces):
            return
        if not np.isfinite(xyz).all() or faces.max() >= len(xyz):
            raise ValueError(f"Geometria inválida para {name}")
        xyz = np.asarray(xyz, np.float32) * self.scale
        center = .5 * (xyz.min(axis=0) + xyz.max(axis=0))
        mesh = bpy.data.meshes.new(name)
        mesh.vertices.add(len(xyz))
        mesh.vertices.foreach_set("co", np.ascontiguousarray(xyz - center).ravel())
        mesh.loops.add(faces.size)
        mesh.loops.foreach_set("vertex_index", np.ascontiguousarray(faces, np.int32).ravel())
        mesh.polygons.add(faces.size // 3)
        mesh.polygons.foreach_set("loop_start", np.arange(0, faces.size, 3, dtype=np.int32))
        mesh.polygons.foreach_set("use_smooth", np.ones(faces.size // 3, np.bool_))
        mesh.update(calc_edges=True)
        mesh.materials.append(self.material)
        colors = mesh.color_attributes.new(name="Paint", type="BYTE_COLOR", domain="POINT")
        colors.data.foreach_set("color_srgb", np.ascontiguousarray(rgba, np.float32).ravel())
        obj = self.link(group, name, mesh)
        obj.location = center
        if joint is not None:
            obj["joint"] = int(joint)
        return obj

    def pieces(self, group, name, xyz, faces, colors, joints, binding=None):
        """Split on triangle ownership. A ring shared by two joints keeps its skin."""
        owners = joints[faces[:, 0]]
        order = np.argsort(owners, kind="stable")
        starts = np.flatnonzero(np.diff(owners[order])) + 1
        registered = {}
        for portion in np.split(order, starts):
            if not len(portion):
                continue
            slot = int(owners[portion[0]])
            vertices, local = np.unique(faces[portion].ravel(), return_inverse=True)
            points = xyz[vertices]
            if np.max(np.ptp(points, axis=0)) < .001:
                continue
            model = None
            label = group
            if binding:
                asset, raw, matrices = binding[:3]
                model = next((m for m in self.rig.models.values() if m.asset == asset
                              and (not m.shape or m.shape == name) and slot in m.joints.values()), None)
                if model:
                    if model.name not in registered:
                        registered[model.name] = register(self.records, model, matrices, self.scale)
                    key = registered[model.name]
                    label = f"{group} · {model.name} [{key}]"
            obj = self.geometry(label, f"{name} · {slot:02}", points, local, colors[vertices], slot)
            if binding and len(binding) > 3:
                uv, surfaces, slots = binding[3:]
                self.apply_maps(obj.data, uv[vertices][local.ravel()], surfaces, slots[portion])
            if model:
                bind(obj, model, self.records[key], key, slot, raw[vertices])
                self.scene["m3d_pieces"] += 1

    def apply_maps(self, mesh, coordinates, surfaces, slots):
        indices = np.zeros(len(slots), np.int32)
        for slot in np.unique(slots):
            atlas = surfaces[slot].atlas
            if not atlas:
                continue
            if atlas not in self.images:
                self.images[atlas] = study_material(atlas)
            indices[slots == slot] = len(mesh.materials)
            mesh.materials.append(self.images[atlas])
        if len(mesh.materials) > 1:
            layer = mesh.uv_layers.new(name="UVMap")
            layer.data.foreach_set("uv", np.ascontiguousarray(coordinates, np.float32).ravel())
            mesh.polygons.foreach_set("material_index", indices)
            self.scene.display.shading.color_type = "TEXTURE"
            mesh.update()

    def imported(self, assets, actor, path):
        from sdk.blender.sources import import_mesh
        model = self.rig.model(actor)
        geometry = import_mesh(path, model, Bundle(assets / model.asset))
        self.scene["m3d_actor"] = model.name
        points = np.array([obj.matrix_world @ Vector(p) for obj in geometry
                           for p in obj.bound_box]) / self.scale
        low, high = points.min(axis=0), points.max(axis=0)
        self.camera((low + high)*.5, (0, -1, .08), max(high-low)*1.45)
        for image in bpy.data.images:
            if image.source == "FILE" and not image.packed_file and image.has_data:
                image.pack()

    def neutral(self, assets, actor):
        model = self.rig.model(actor)
        self.scene["m3d_actor"] = model.name
        raw = Bundle(assets / model.asset).extract(model)
        matrices = rest_pose(model)
        vertices = raw.vertices
        joints = vertices["joint"] & 255
        posed = matrices[joints]
        visible = np.abs(np.linalg.det(posed[:, :, :3])) > 1.e-9
        keep = visible[raw.faces].all(axis=1)
        faces = raw.faces[keep]
        if not len(faces):
            raise ValueError(f"{model.name} não tem geometria visível em repouso.")
        xyz = np.einsum("nij,nj->ni", posed[:, :, :3], vertices["p"]) + posed[:, :, 3]
        colors = vertices["color"].astype(np.float32)/255.
        colors[:, 3] = 1
        binding = (model.asset, vertices, matrices)
        if raw.texcoords is not None:
            binding += (raw.texcoords, raw.surfaces, raw.slots[keep])
        self.pieces("Repouso", model.shape or model.asset[:-5], xyz, faces, colors, joints, binding)
        low, high = xyz[visible].min(axis=0), xyz[visible].max(axis=0)
        self.camera((low+high)*.5, (0, -1, .08), max(high-low)*1.45)

    def camera(self, target, direction, width, aspect=1):
        view = bpy.data.cameras.new("Game camera")
        view.type = "ORTHO"
        view.ortho_scale = width * self.scale
        view.clip_start = .01
        view.clip_end = 250
        camera = self.link("Camera and light", view.name, view)
        direction = Vector(direction).normalized()
        camera.location = (Vector(target) + direction * 700) * self.scale
        camera.rotation_euler = (-direction).to_track_quat("-Z", "Y").to_euler()
        self.scene.camera = camera
        self.scene.render.pixel_aspect_x = aspect
        for name, angle, strength in (("Key", (-.46, -.48, .75), 2.4), ("Fill", (.5, -.2, .4), 1.1)):
            lamp = bpy.data.lights.new(name, "SUN")
            lamp.energy = strength
            lamp.angle = math.radians(12)
            sun = self.link("Camera and light", name, lamp)
            sun.rotation_euler = (-Vector(angle)).to_track_quat("-Z", "Y").to_euler()

    def save(self):
        if not self.scene.camera or not bpy.data.meshes:
            raise ValueError("O pack precisa produzir câmera e geometria.")
        for screen in bpy.data.screens:
            for area in screen.areas:
                if area.type == "VIEW_3D":
                    space = area.spaces.active
                    space.overlay.show_overlays = False
                    self.shading(space.shading)
                    if self.images:
                        space.shading.color_type = "TEXTURE"
                    space.region_3d.view_perspective = "CAMERA"
                    space.region_3d.view_camera_zoom = 8
        bpy.context.view_layer.update()
        for obj in self.scene.objects:
            if "m3d_slot" in obj:
                obj["m3d_original"] = fingerprint(obj)
        set_sources(self.scene, self.records)
        bpy.ops.wm.save_as_mainfile(filepath=str(Path.cwd() / "study.blend"), compress=True)


def main():
    if not bpy.app.background:
        raise RuntimeError("Use background Blender")
    pack, assets, reference, frame, room, *actors = sys.argv[sys.argv.index("--")+1:]
    bpy.ops.wm.read_factory_settings(use_empty=True)
    workspace = Workspace(Rig(pack), int(frame), Path(reference))
    if actors:
        if len(actors) == 2:
            workspace.imported(Path(assets), actors[0], Path(actors[1]))
        else:
            workspace.neutral(Path(assets), actors[0])
        workspace.save()
        return
    module = runpy.run_path(str(Path(pack) / "blender/frame_scene.py"))
    module["build"](workspace, Path(assets), Path("scene.bin"), int(room))
    workspace.save()


if __name__ == "__main__":
    main()
