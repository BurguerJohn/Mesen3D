"""Studio model review using the selected pack's real, headless renderer."""
from dataclasses import replace
import math
import os
from pathlib import Path
import shutil
import struct
import sys

import numpy as np
from PIL import Image

from launcher.catalog import digest
from sdk.blender.binding import rest_pose
from sdk.blender.formats import Bundle, Rig
from .poses import hero_sprite
from .project import Builder, HERE, run, timestamp, write_json
from .recording import Recording

VIEWS = (("front", 0), ("left", -36), ("right", 36), ("profile", 90), ("back", 180))
SIDE = 960


def preview_model(rig, model, assemblies):
    """Show all pieces of a visitor without changing ownership of editable parts."""
    seen = set()
    selected = None
    for group in assemblies:
        parts = [rig.model(name) for name in group["parts"]]
        if len(parts) < 2:
            raise ValueError("preview.assemblies exige ao menos duas partes por conjunto.")
        for part in parts:
            if (part.name in seen or part.shape or part.asset != parts[0].asset
                    or part.role != parts[0].role):
                raise ValueError(f"{part.name} · parte duplicada ou incompatível em preview.assemblies.")
            seen.add(part.name)
        if model in parts:
            selected = parts, group.get("head")
    if selected is None:
        return model, [model.name]

    parts, head = selected
    indices = sorted({j for part in parts for j in part.joints.values()})
    if head is not None and head not in indices:
        raise ValueError(f"{model.name} · cabeça fora das juntas do conjunto.")
    joints = {"head" if j == head else f"joint.{j}": j for j in indices}
    combined = replace(model, joints=joints, rest=(), hidden=())
    pose = rest_pose(combined)
    for part in parts:
        slots = list(part.joints.values())
        pose[slots] = rest_pose(part)[slots]
    matrices = tuple(map(tuple, pose.reshape(len(pose), 12)))
    return replace(combined, rest=matrices), [p.name for p in parts]


def project_extents(points, yaw, pitch):
    angle, tilt = math.radians(yaw), math.radians(pitch)
    side = np.array([math.cos(angle), math.sin(angle), 0])
    up = np.array([-math.sin(angle)*math.sin(tilt), math.cos(angle)*math.sin(tilt), math.cos(tilt)])
    axes = np.stack((side, up))
    plane = points @ axes.T
    low, high = plane.min(axis=0), plane.max(axis=0)
    return (low+high)*.5 @ axes, float(max(high-low))


class Subject:
    """A complete actor and its visible rest pose, independent of adjacent actors."""
    def __init__(self, model, folder, faces, details=None):
        self.model = model
        source = folder / model.asset
        mesh = Bundle(source).extract(model)
        matrices = rest_pose(model)
        skin = mesh.vertices["joint"]
        primary, secondary = skin & 255, skin >> 8
        if not len(mesh.faces) or max(primary.max(), secondary.max()) >= len(matrices):
            raise ValueError(f"{model.name} · malha vazia ou índice incompatível com o rig.")
        visible = np.abs(np.linalg.det(matrices[:, :, :3])) > 1.e-9
        keep = visible[primary] & ((secondary == 0) | visible[secondary])
        self.mesh = mesh.select(keep[mesh.faces].all(axis=1))
        if not len(self.mesh.faces):
            raise ValueError(f"{model.name} · nenhuma face visível em repouso.")
        verts = self.mesh.vertices
        skin = verts["joint"]
        pose = matrices[skin & 255].copy()
        mixed = skin > 255
        if mixed.any():
            other = matrices[skin[mixed] >> 8]
            pose[mixed] += (other - pose[mixed])*verts["uv"][mixed, 2, None, None]
        points = np.einsum("nij,nj->ni", pose[:, :, :3], verts["p"]) + pose[:, :, 3]
        low, high = points.min(0), points.max(0)
        extent = high-low
        if not np.isfinite(points).all() or max(extent) < .0001:
            raise ValueError(f"{model.name} · dimensões inválidas.")
        # Large environments must also fit in the game's fixed depth interval.
        scale = min(1., 190./max(extent))
        origin = (low+high)*.5
        self.pose = np.zeros((256, 3, 4), "<f4")
        self.pose[:len(matrices)] = matrices
        self.pose[:, :, 3] -= origin
        self.pose *= scale
        self.points = (points-origin)*scale
        center = origin.copy()
        span = max(extent)
        self.detail = "detail"
        if model.name in faces:
            *center, span = faces[model.name]
            self.detail = "face"
        elif details and model.name in details:
            *center, span = details[model.name]
        elif model.role and "head" in model.joints:
            head = points[(skin & 255) == model.joints["head"]]
            if len(head):
                center = (head.min(0)+head.max(0))*.5
                span = max(np.ptp(head, axis=0))*1.18
                self.detail = "face"
        else:
            # Frame the densest visible region for objects without a head.
            center = points[np.argmin(np.linalg.norm(points-origin, axis=1))]
            span *= .58
        self.face = ((np.asarray(center)-origin)*scale, span*scale)
        with source.open("rb") as stream:
            version = stream.read(4).decode("ascii")
        atlases = {mesh.surfaces[i].atlas for i in np.unique(mesh.slots)
                   if mesh.surfaces[i].atlas} if mesh.slots is not None else set()
        self.info = dict(name=model.name, asset=model.asset, mesh_sha256=digest(source), format=version,
                         triangles=len(mesh.faces), visible_triangles=len(self.mesh.faces),
                         vertices=len(mesh.vertices), dimensions=extent.tolist(), height=float(extent[2]),
                         atlases=sorted([[atlas.width, atlas.height, bool(atlas.mask)] for atlas in atlases]))

    def views(self, index):
        rotations = VIEWS if index == 0 else VIEWS[:1]
        pitch = 5.
        frames = [project_extents(self.points, yaw, pitch) for name, yaw in rotations]
        common = max(size for _, size in frames) * 1.1
        cameras = [(name if index == 0 else "reference", yaw, pitch, center, common)
                   for (name, yaw), (center, _) in zip(rotations, frames)]
        if index == 0:
            cameras.append(("face", 0., 1., *self.face))
        for name, yaw, tilt, center, width in cameras:
            packed = struct.pack("<II6f", index, self.model.role, yaw, tilt, width, *center)
            yield dict(id=name, yaw=yaw, pitch=tilt, center=center.tolist(), span=float(width),
                       file=name+".png"), packed+self.pose.tobytes()


class ActorPreview:
    def __init__(self, project, progress=print):
        self.project, self.progress = project, progress
        self.settings = project.settings.get("preview", {})

    def sprite(self, model, capture):
        settings = (self.project.settings.get("pose_catalog", {}) if model.role == 3
                    else self.settings.get("sprites", {}).get(model.name))
        if not settings:
            return None, None
        folders = [Path(capture)] if capture else []
        scenes = settings.get("scenes", ("bedroom", "square", "battle"))
        if not capture:
            for scene in scenes:
                folders.extend(sorted(self.project.captures.glob("*-"+scene), reverse=True)[:4])
        for folder in folders:
            try:
                recording = Recording(folder)
                if recording.data.get("sha256") != self.project.game.sha256:
                    raise ValueError("A captura é de outro cartucho.")
                if model.role != 3 and recording.data.get("scene") not in scenes:
                    continue
                for row in recording.samples[:30]:
                    if row["mode"] != "3d":
                        continue
                    source = row if model.role == 3 else dict(row, hero=None)
                    sprite, slots, box = hero_sprite(recording, source, settings)
                    if sprite and sprite.height >= (17 if model.role == 3 else 6):
                        return sprite, dict(capture=folder.name, frame=row["n"], slots=slots,
                                            bounds=box, file="snes.png")
            except (ValueError, KeyError, OSError, struct.error):
                if capture:
                    raise
        return None, None

    def render(self, actor, *, trial=True, capture=None):
        from .preview_sheet import compose
        if self.settings.get("backend") != "d3d11-msh4" or not self.project.game.pack:
            raise ValueError("O pack não oferece a prévia de atores D3D11.")
        rig = Rig(self.project.game.pack.root)
        model, parts = preview_model(rig, rig.model(actor), self.settings.get("assemblies", []))
        if trial is True and not next(self.project.trials(), None):
            variant = Builder(self.project, self.progress).build()
        else:
            variant = self.project.variant(trial)
        self.progress(f"Prévia D3D11 · {model.name} · {variant.name}")
        assets = variant.assets / "assets"
        subjects = [Subject(model, assets, self.settings.get("faces", {}), self.settings.get("details"))]
        subjects[0].info["parts"] = parts
        reference = rig.model(self.settings["reference"])
        if model != reference:
            subjects.append(Subject(reference, assets, {}))
        sprite, original = self.sprite(model, capture)
        with self.project.scratch() as temp:
            stage = Path(temp)
            folder = stage / "assets"
            folder.mkdir()
            shaders = {}
            for shader in sorted(assets.glob("*.cso")):
                shutil.copyfile(shader, folder / shader.name)
                shaders[shader.name] = digest(shader)
            descriptions, requests = [], []
            for index, subject in enumerate(subjects):
                subject.mesh.save_mesh(folder / ("reference.mesh" if index else "actor.mesh"))
                for description, request in subject.views(index):
                    descriptions.append(description)
                    requests.append(request)
            (stage/"views.bin").write_bytes(b"".join(requests))
            env = {k: v for k, v in os.environ.items() if not k.startswith("M3D_")}
            env.update(M3D_ASSET_ROOT=str(stage), PYTHONUTF8="1", M3D_WARP="1")
            adapter = run([sys.executable, HERE/"preview_worker.py", variant.renderer, SIDE],
                          stage, env=env, timeout=120).strip()
            output = stage / "review"
            output.mkdir()
            images = {}
            for index, view in enumerate(descriptions):
                path = output / view["file"]
                (stage/f"{index}.png").rename(path)
                with Image.open(path) as rgba:
                    images[view["id"]] = rgba.copy()
                    view["bounds"] = rgba.getbbox()
                view["sha256"] = digest(path)
            if sprite:
                sprite.save(output / "snes.png")
            report = dict(format=1, pack=self.project.game.id, variant=variant.name,
                          renderer_sha256=digest(variant.renderer), shaders=shaders, device=adapter,
                          backend="D3D11", supersampling=2, side=SIDE, actor=subjects[0].info,
                          reference=subjects[-1].info, views=descriptions, detail=subjects[0].detail,
                          sprite=original)
            compose(report, images, sprite).save(output/"preview.png")
            write_json(output/"preview.json", report)
            destination = self.project.folder / "previews" / (timestamp()+"-"+model.name)
            destination.parent.mkdir(parents=True, exist_ok=True)
            output.rename(destination)
        return destination / "preview.png"
