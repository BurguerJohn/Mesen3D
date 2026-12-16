"""Run in a clean Blender process. Render the evaluated model, not a rotated still."""
from math import cos, radians, sin, tau
from pathlib import Path
import sys

import bpy
from mathutils import Vector
import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from sdk.blender.formats import Rig  # noqa: E402
from tools.studio.blender_study import Workspace  # noqa: E402


def render(pack, assets, actor, frames, size):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    workspace = Workspace(Rig(pack), 0)
    workspace.neutral(Path(assets), actor)
    scene = workspace.scene
    bpy.context.view_layer.update()
    points = np.array([obj.matrix_world @ Vector(p) for obj in scene.objects if obj.type == "MESH"
                       for p in obj.bound_box])
    center = (points.max(axis=0)+points.min(axis=0))*.5
    relative = points - center
    radius = np.linalg.norm(relative[:, :2], axis=1).max()
    height = np.max(np.abs(relative[:, 2]))
    pitch = radians(7)
    half = max(radius, height*cos(pitch)+radius*sin(pitch))
    if not np.isfinite(half) or half < .0001:
        raise ValueError("O modelo não tem volume visível em repouso.")
    scene.render.resolution_x = scene.render.resolution_y = int(size)
    scene.render.image_settings.file_format = "PNG"
    scene.render.image_settings.color_mode = "RGB"
    scene.render.image_settings.compression = 12
    scene.render.film_transparent = False
    scene.world.color = (.018, .031, .054)
    shading = scene.display.shading
    shading.background_type = "WORLD"
    shading.show_object_outline = False
    shading.show_cavity = True
    shading.cavity_type = "BOTH"
    shading.cavity_valley_factor = .7
    shading.cavity_ridge_factor = .35
    shading.curvature_ridge_factor = .35
    shading.curvature_valley_factor = .65
    scene.display.render_aa = "16"
    camera = scene.camera
    camera.data.ortho_scale = float(half*2.22)
    camera.data.clip_start = max(.0001, half*.01)
    camera.data.clip_end = half*16
    center = Vector(center)
    for i in range(int(frames)):
        angle = tau*i/int(frames)
        direction = Vector((sin(angle)*cos(pitch), -cos(angle)*cos(pitch), sin(pitch)))
        camera.location = center + direction*float(half*6)
        camera.rotation_euler = (-direction).to_track_quat("-Z", "Y").to_euler()
        scene.render.filepath = str(Path.cwd() / f"{i:04d}.png")
        bpy.ops.render.render(write_still=True)


if __name__ == "__main__":
    if not bpy.app.background:
        raise ValueError("Use o Blender em segundo plano.")
    render(*sys.argv[sys.argv.index("--")+1:])
