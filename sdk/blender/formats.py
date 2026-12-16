"""Lossless adapters for MQSTAGE3, MSH3 and textured MSH4 meshes."""
from dataclasses import dataclass
import hashlib
import json
from pathlib import Path
import re
import struct

import numpy as np

from sdk import msh4

MQ_VERTEX = np.dtype([("p", "<3f"), ("normal", "4i1"), ("color", "4u1"), ("style", "u1"),
                      ("joint", "u1"), ("wind", "u1"), ("flex", "u1")])
CT_VERTEX = np.dtype([("p", "<3f"), ("normal", "<3f"), ("uv", "<3f"),
                      ("color", "4u1"), ("joint", "<u4")])
HEADER = struct.Struct("<8s4I")
SHAPE = struct.Struct("<32sII")
STATIC_SIZE = 72
MAX_VERTICES, MAX_INDICES = 4_000_000, 20_000_000
# The vertex field can represent more indices than the packs' pose buffers.
MQ_JOINTS, CT_JOINTS = 73, 256


def limits(vertices, indices, ct=False):
    if not 0 < vertices <= MAX_VERTICES:
        raise ValueError(f"A malha precisa de 1 a {MAX_VERTICES} vértices. Recebidos {vertices}.")
    if not 0 < indices <= MAX_INDICES or indices % 3:
        raise ValueError(f"Índices inválidos ({indices}). Use triângulos, até {MAX_INDICES} índices.")
    if ct and 12 + vertices * 44 + indices * 4 > 300_000_000:
        raise ValueError("Malha acima do limite de 300 MB.")


@dataclass(frozen=True)
class Model:
    name: str
    asset: str
    shape: str
    joints: dict
    rest: tuple = ()
    hidden: tuple = ()
    role: int = 0
    source: str = ""

    @property
    def dtype(self):
        return MQ_VERTEX if self.shape else CT_VERTEX

    def joint(self, value):
        label = str(value).strip()
        number = int(label) if label.isdecimal() else self.joints.get(label.casefold())
        if number not in self.joints.values():
            raise ValueError(f"{self.name} · junta inválida '{label}'. Consulte blender/rig.json.")
        return number

    def owns(self, mesh):
        if self.shape:
            return np.ones(len(mesh.faces), dtype=bool)
        return np.isin(mesh.owners, tuple(self.joints.values()))


class Rig:
    def __init__(self, pack):
        self.pack = Path(pack)
        data = json.loads((self.pack / "blender/rig.json").read_text(encoding="utf-8"))
        self.default = data.get("default")
        poses = {}
        if data.get("bind_pose") == "bind_pose.json":
            poses = json.loads((self.pack / "blender/bind_pose.json").read_text(encoding="utf-8"))
        declared = set(json.loads((self.pack / "pack.json").read_text(encoding="utf-8"))["assets"])
        self.models = {}
        occupied = set()
        for name, spec in data.get("models", {}).items():
            filename = spec["asset"]
            if (filename not in declared or not re.fullmatch(r"[\w-]+\.(mq3|mesh)", filename)
                    or not re.fullmatch(r"[\w -]+", name)):
                raise ValueError(f"Arquivo ou modelo fora do pack: {name}")
            shape = spec.get("shape", name if filename.endswith(".mq3") else "")
            if not isinstance(shape, str) or bool(shape) != filename.endswith(".mq3"):
                raise ValueError(f"Formato de modelo inválido para {name}.")
            joints = spec.get("joints")
            if not isinstance(joints, dict) or not joints:
                raise ValueError(f"{name} · defina as juntas em blender/rig.json.")
            slots = {key.strip().casefold(): value for key, value in joints.items()}
            if "" in slots or len(slots) != len(joints):
                raise ValueError(f"{name} · nome de junta vazio ou repetido.")
            capacity = MQ_JOINTS if shape else CT_JOINTS
            for label, number in slots.items():
                if type(number) is not int or not 0 <= number < capacity:
                    raise ValueError(f"{name} · junta '{label}' inválida. Use um índice de 0 a {capacity - 1}.")
            ids = {(filename, shape, j) for j in set(slots.values())}
            if name.casefold() in self.models or ids & occupied:
                raise ValueError(f"{name} · modelo ou conjunto de juntas duplicado.")
            occupied.update(ids)
            rest = spec.get("rest", poses.get(name, ()))
            if rest and len(rest) <= max(slots.values()):
                raise ValueError(f"{name} · faltam matrizes de repouso.")
            hidden = spec.get("hidden", [])
            if not isinstance(hidden, list) or any(type(j) is not int or j not in slots.values() for j in hidden):
                raise ValueError(f"{name} · junta oculta fora do rig.")
            if rest and (np.asarray(rest).size != len(rest)*12 or not np.isfinite(np.asarray(rest)).all()):
                raise ValueError(f"{name} · matrizes de repouso inválidas.")
            role = spec.get("role", "environment")
            if role not in msh4.ROLES:
                raise ValueError(f"{name} · função de iluminação desconhecida.")
            self.models[name.casefold()] = Model(name, filename, shape, slots, tuple(rest), tuple(hidden),
                                                 msh4.ROLES[role], spec.get("source", ""))
        for model in self.models.values():
            if model.source:
                parent = self.model(model.source)
                if (parent.source or parent.shape or model.shape or parent.asset == model.asset
                        or not model.joints.items() <= parent.joints.items()):
                    raise ValueError(f"{model.name} · juntas incompatíveis com a fonte {parent.name}.")

    def roles(self, asset):
        roles = np.zeros(CT_JOINTS, np.uint8)
        for model in self.models.values():
            if model.asset == asset:
                roles[list(model.joints.values())] = model.role
        return roles

    def targets(self, model):
        """An explicit source on an alias takes precedence over the shared model."""
        yield model
        for other in self.models.values():
            if (other.source.casefold() == model.name.casefold()
                    and not any(p.stem.casefold() == other.name.casefold() and
                                p.suffix.lower() in {".blend", ".glb", ".fbx"}
                                for p in (self.pack / "blender/models_src").glob("*"))):
                yield other

    def model(self, name):
        result = self.models.get(str(name).casefold())
        if not result:
            raise ValueError(f"Modelo '{name}' ausente em blender/rig.json.")
        return result

    def sources(self, assets=None):
        folder = self.pack / "blender/models_src"
        seen = set()
        for path in sorted(folder.glob("*")):
            if not path.is_file() or path.suffix.casefold() not in {".blend", ".glb", ".fbx"}:
                continue
            model = self.model(path.stem)
            if model.name in seen:
                raise ValueError(f"Mantenha apenas uma fonte editável para {model.name}.")
            seen.add(model.name)
            if assets is None or any(item.asset in assets for item in self.targets(model)):
                yield model, path


@dataclass
class Mesh:
    vertices: np.ndarray
    faces: np.ndarray
    texcoords: np.ndarray = None
    surfaces: tuple = ()
    slots: np.ndarray = None

    @property
    def owners(self):
        return self.vertices["joint"][self.faces[:, 0]] & 255

    def select(self, mask):
        ids, local = np.unique(self.faces[mask].ravel(), return_inverse=True)
        return Mesh(self.vertices[ids], local.astype("<u4").reshape(-1, 3),
                    self.texcoords[ids] if self.texcoords is not None else None, self.surfaces,
                    self.slots[mask] if self.slots is not None else None)

    def extension(self):
        """Keep the original triangle order. Adjacent surfaces share a draw call."""
        if self.texcoords is None or self.slots is None:
            return b""
        runs, atlases = [], {}
        starts = np.r_[0, 1 + np.flatnonzero(np.diff(self.slots)), len(self.slots)]
        for start, end in zip(starts, starts[1:]):
            material = self.surfaces[self.slots[start]]
            image = atlases.setdefault(material.atlas, len(atlases)+1) if material.atlas else 0
            runs.append((int(end-start)*3, material.role, image))
        if not atlases:
            return b""
        return msh4.encode(self.texcoords.astype("<f4", copy=False).tobytes(), runs, list(atlases),
                           len(self.vertices), self.faces.size)

    def save_mesh(self, path):
        """Serialize an independent actor or scene, including its used images."""
        self.validate()
        if self.vertices.dtype != CT_VERTEX:
            raise ValueError("Apenas geometria MSH3 ou MSH4 é válida neste arquivo.")
        extension = self.extension()
        with Path(path).open("wb") as stream:
            stream.write(msh4.HEADER.pack(b"MSH4" if extension else b"MSH3", len(self.vertices), self.faces.size))
            self.vertices.tofile(stream)
            self.faces.astype("<u4", copy=False).tofile(stream)
            stream.write(extension)

    def signatures(self, slots):
        """Describe a part independently of the surrounding bundle's indices."""
        owners = self.owners
        result = {}
        images = {}
        for slot in slots:
            faces = self.faces[owners == slot]
            if len(faces):
                ids, local = np.unique(faces.ravel(), return_inverse=True)
                checksum = hashlib.sha256(self.vertices[ids].tobytes())
                checksum.update(local.astype("<u4").tobytes())
                if self.texcoords is not None:
                    checksum.update(self.texcoords[ids].tobytes())
                    # Use local material numbers so edits in another actor
                    # cannot invalidate this one. Include face assignments.
                    assigned = self.slots[owners == slot]
                    ordered, positions, lookup = np.unique(assigned, return_index=True, return_inverse=True)
                    order = positions.argsort()
                    checksum.update(order.argsort()[lookup].astype("<u4").tobytes())
                    for index in ordered[order]:
                        surface = self.surfaces[index]
                        checksum.update(bytes([surface.role, int(surface.atlas is not None)]))
                        if surface.atlas:
                            atlas = surface.atlas
                            if atlas not in images:
                                image = hashlib.sha256(msh4.IMAGE.pack(atlas.width, atlas.height,
                                                                       bool(atlas.mask), atlas.address))
                                image.update(atlas.albedo)
                                image.update(atlas.mask)
                                images[atlas] = image.digest()
                            checksum.update(images[atlas])
                result[str(slot)] = checksum.hexdigest()
        return result

    def validate(self, model=None):
        limits(len(self.vertices), self.faces.size, self.vertices.dtype == CT_VERTEX)
        if self.faces.min() < 0 or self.faces.max() >= len(self.vertices):
            raise ValueError("Um índice aponta para um vértice inexistente.")
        if not np.isfinite(self.vertices["p"]).all():
            raise ValueError("Coordenadas não finitas. Verifique escala e modificadores.")
        if self.texcoords is not None and (self.texcoords.shape != (len(self.vertices), 2)
                                          or not np.isfinite(self.texcoords).all() or self.slots is None):
            raise ValueError("Mapa UV inválido ou não finito.")
        if self.texcoords is not None:
            validate_mapped_vertices(self.vertices)
        if self.slots is not None and (self.slots.shape != (len(self.faces),) or self.slots.min() < 0
                                       or self.slots.max() >= len(self.surfaces)):
            raise ValueError("Material ausente ou inválido em uma face.")
        if model is None:
            return
        raw = self.vertices["joint"].astype(np.uint32)
        primary, secondary = raw & 255, raw >> 8
        valid = tuple(model.joints.values())
        if not np.isin(primary, valid).all() or not np.isin(secondary, (0, *valid)).all():
            raise ValueError(f"{model.name} · junta inválida. Confira o rig.json.")
        normals = self.vertices["normal"][:, :3].astype(np.float32)
        if model.shape:
            normals /= 127
        elif not np.isfinite(self.vertices["uv"]).all():
            raise ValueError(f"{model.name} · peso ou coordenada de textura não finita.")
        length = np.linalg.norm(normals, axis=1)
        if not np.isfinite(length).all() or np.any(np.abs(length - 1) > .025):
            raise ValueError(f"{model.name} · normais inválidas. Remova faces degeneradas ou recalcule as normais.")

    @staticmethod
    def join(parts):
        chunks, triangles, count = [], [], 0
        parts = [part for part in parts if len(part.faces)]
        textured = any(part.texcoords is not None for part in parts)
        mapped = any(part.slots is not None for part in parts)
        surfaces, ids, uv = {}, [], []
        for mesh in parts:
            chunks.append(mesh.vertices)
            triangles.append(mesh.faces + count)
            count += len(mesh.vertices)
            if textured:
                uv.append(mesh.texcoords if mesh.texcoords is not None else np.zeros((len(mesh.vertices), 2), "<f4"))
            if mapped:
                lookup = np.asarray([surfaces.setdefault(x, len(surfaces))
                                     for x in mesh.surfaces or (msh4.Surface(),)], "<u4")
                ids.append(lookup[mesh.slots] if mesh.slots is not None else np.full(len(mesh.faces), lookup[0]))
        if not chunks:
            raise ValueError("O modelo ficou sem faces.")
        return Mesh(np.concatenate(chunks), np.concatenate(triangles).astype("<u4"),
                    np.concatenate(uv) if uv else None, tuple(surfaces), np.concatenate(ids) if ids else None)


def validate_mapped_vertices(vertices):
    """Check the fields shared with the renderer before uploading or persisting UVs."""
    if vertices.dtype != CT_VERTEX:
        raise ValueError("Este formato de vértice não aceita atlas MSH4.")
    if (vertices["color"][:, 3] > 31).any():
        raise ValueError("O material m3d_ink deve estar entre 0 e 31.")
    if not all(np.isfinite(vertices[field]).all() for field in ("p", "normal", "uv")):
        raise ValueError("Coordenada, normal ou peso não finito na malha MSH4.")
    if not vertices["normal"].any(axis=1).all():
        raise ValueError("Normal nula na malha MSH4.")
    joints = vertices["joint"]
    weights = vertices["uv"][joints > 255, 2]
    if (joints >= CT_JOINTS * 256).any() or ((weights < 0) | (weights > 1)).any():
        raise ValueError("Índice ou peso de junta inválido na malha MSH4.")


class Bundle:
    """A shape owns its triangles. Static instance bytes and shape indices remain unchanged."""
    def __init__(self, path, rig=None):
        self.path = Path(path)
        self.shapes = {}
        self.replacements = {}
        self.texcoords, self.surfaces, self.slots = None, (), None
        with self.path.open("rb") as stream:
            if self.path.suffix == ".mq3":
                tag, count, placed, nv, ni = HEADER.unpack(stream.read(HEADER.size))
                if tag != b"MQSTAGE3" or not 1 <= count <= 1024 or not 1 <= placed <= 80000:
                    raise ValueError("Cabeçalho MQSTAGE3 inválido.")
                dtype = MQ_VERTEX
                for _ in range(count):
                    key, start, size = SHAPE.unpack(stream.read(SHAPE.size))
                    name = key.split(b"\0")[0].decode("utf-8")
                    if not name or name in self.shapes or start+size > ni or size % 3 or not size:
                        raise ValueError("Tabela de malhas inválida.")
                    self.shapes[name] = key, start, size
                self.instances = stream.read(placed * STATIC_SIZE)
                if len(self.instances) != placed * STATIC_SIZE:
                    raise ValueError("Tabela de instâncias incompleta.")
            else:
                header = stream.read(msh4.HEADER.size)
                if len(header) != msh4.HEADER.size:
                    raise ValueError("Cabeçalho de malha incompleto.")
                tag, nv, ni = msh4.HEADER.unpack(header)
                if tag not in (b"MSH3", b"MSH4"):
                    raise ValueError("Cabeçalho de malha desconhecido.")
                dtype = CT_VERTEX
                self.shapes[""] = b"", 0, ni
            limits(nv, ni, dtype == CT_VERTEX)
            size = self.path.stat().st_size
            base = stream.tell() + nv * dtype.itemsize + 4 * ni
            valid_size = base < size <= msh4.MAX_BYTES if tag == b"MSH4" else size == base
            if not valid_size:
                raise ValueError(f"Tamanho inválido em {self.path.name}.")
            self.vertices = np.fromfile(stream, dtype, nv)
            self.indices = np.fromfile(stream, "<u4", ni)
            if tag == b"MSH4":
                validate_mapped_vertices(self.vertices)
                uv, runs, atlases = msh4.decode(stream.read(), nv, ni)
                self.texcoords = np.frombuffer(uv, "<f4").reshape(-1, 2).copy()
                materials = {}
                self.slots = np.empty(ni//3, "<u4")
                start = 0
                for length, role, image in runs:
                    surface = msh4.Surface(role, atlases[image-1] if image else None)
                    end = start + length//3
                    self.slots[start:end] = materials.setdefault(surface, len(materials))
                    start = end
                self.surfaces = tuple(materials)
        if self.indices.max() >= nv:
            raise ValueError("Índices fora da malha original.")
        if tag == b"MSH3" and rig:
            self.surfaces = tuple(msh4.Surface(i) for i in range(4))
            self.slots = rig.roles(self.path.name)[self.vertices["joint"][self.indices[::3]] & 255]

    def shape(self, name):
        if name in self.replacements:
            return self.replacements[name]
        if name not in self.shapes:
            raise ValueError(f"Malha '{name}' ausente em {self.path.name}.")
        _, start, count = self.shapes[name]
        ids, local = np.unique(self.indices[start:start+count], return_inverse=True)
        return Mesh(self.vertices[ids], local.astype("<u4").reshape(-1, 3),
                    self.texcoords[ids] if self.texcoords is not None else None,
                    self.surfaces, self.slots if not name else None)

    def extract(self, model):
        full = self.shape(model.shape)
        return full if model.shape else full.select(model.owns(full))

    def replace(self, model, additions, slots=None):
        if model.asset != self.path.name:
            raise ValueError("Modelo associado ao arquivo incorreto.")
        current = self.shape(model.shape)
        discard = model.owns(current)
        if slots is not None:
            discard &= np.isin(current.owners, list(slots))
        for part in additions:
            part.validate(model)
        kept = current.select(~discard)
        result = Mesh.join([kept, *additions])
        if not model.owns(result).any():
            raise ValueError(f"Não há faces para {model.name}.")
        self.replacements[model.shape] = result

    def save(self, dest=None):
        table, parts, start = bytearray(), [], 0
        for name, (key, _, _) in self.shapes.items():
            part = self.shape(name)
            table.extend(SHAPE.pack(key, start, part.faces.size))
            start += part.faces.size
            parts.append(part)
        mesh = Mesh.join(parts)
        mesh.validate()
        nv, ni = len(mesh.vertices), mesh.faces.size
        if self.path.suffix == ".mesh":
            mesh.save_mesh(dest or self.path)
            return
        with Path(dest or self.path).open("wb") as stream:
            stream.write(HEADER.pack(b"MQSTAGE3", len(parts), len(self.instances)//STATIC_SIZE, nv, ni))
            stream.write(table)
            stream.write(self.instances)
            mesh.vertices.tofile(stream)
            mesh.faces.astype("<u4", copy=False).tofile(stream)
