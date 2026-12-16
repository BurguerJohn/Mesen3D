"""Lossless adapters for the MQSTAGE3 bundle and MSH3 skeletal meshes."""
from dataclasses import dataclass
import hashlib
import json
from pathlib import Path
import re
import struct

import numpy as np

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
            self.models[name.casefold()] = Model(name, filename, shape, slots, tuple(rest), tuple(hidden))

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
            if assets is None or model.asset in assets:
                yield model, path


@dataclass
class Mesh:
    vertices: np.ndarray
    faces: np.ndarray

    @property
    def owners(self):
        return self.vertices["joint"][self.faces[:, 0]] & 255

    def select(self, mask):
        ids, local = np.unique(self.faces[mask].ravel(), return_inverse=True)
        return Mesh(self.vertices[ids], local.astype("<u4").reshape(-1, 3))

    def signatures(self, slots):
        """Describe a part independently of the surrounding bundle's indices."""
        owners = self.owners
        result = {}
        for slot in slots:
            faces = self.faces[owners == slot]
            if len(faces):
                ids, local = np.unique(faces.ravel(), return_inverse=True)
                checksum = hashlib.sha256(self.vertices[ids].tobytes())
                checksum.update(local.astype("<u4").tobytes())
                result[str(slot)] = checksum.hexdigest()
        return result

    def validate(self, model=None):
        limits(len(self.vertices), self.faces.size, self.vertices.dtype == CT_VERTEX)
        if self.faces.min() < 0 or self.faces.max() >= len(self.vertices):
            raise ValueError("Um índice aponta para um vértice inexistente.")
        if not np.isfinite(self.vertices["p"]).all():
            raise ValueError("Coordenadas não finitas. Verifique escala e modificadores.")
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
        for mesh in parts:
            if len(mesh.faces):
                chunks.append(mesh.vertices)
                triangles.append(mesh.faces + count)
                count += len(mesh.vertices)
        if not chunks:
            raise ValueError("O modelo ficou sem faces.")
        return Mesh(np.concatenate(chunks), np.concatenate(triangles).astype("<u4"))


class Bundle:
    """A shape owns its triangles. Static instance bytes and shape indices remain unchanged."""
    def __init__(self, path):
        self.path = Path(path)
        self.shapes = {}
        self.replacements = {}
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
                tag, nv, ni = struct.unpack("<4sII", stream.read(12))
                if tag != b"MSH3":
                    raise ValueError("Cabeçalho MSH3 inválido.")
                dtype = CT_VERTEX
                self.shapes[""] = b"", 0, ni
            limits(nv, ni, dtype == CT_VERTEX)
            if stream.tell() + nv * dtype.itemsize + 4 * ni != self.path.stat().st_size:
                raise ValueError(f"Tamanho inválido em {self.path.name}.")
            self.vertices = np.fromfile(stream, dtype, nv)
            self.indices = np.fromfile(stream, "<u4", ni)
        if self.indices.max() >= nv:
            raise ValueError("Índices fora da malha original.")

    def shape(self, name):
        if name in self.replacements:
            return self.replacements[name]
        if name not in self.shapes:
            raise ValueError(f"Malha '{name}' ausente em {self.path.name}.")
        _, start, count = self.shapes[name]
        ids, local = np.unique(self.indices[start:start+count], return_inverse=True)
        return Mesh(self.vertices[ids], local.astype("<u4").reshape(-1, 3))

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
        with Path(dest or self.path).open("wb") as stream:
            if self.path.suffix == ".mq3":
                stream.write(HEADER.pack(b"MQSTAGE3", len(parts), len(self.instances)//STATIC_SIZE, nv, ni))
                stream.write(table)
                stream.write(self.instances)
            else:
                stream.write(struct.pack("<4sII", b"MSH3", nv, ni))
            mesh.vertices.tofile(stream)
            mesh.faces.astype("<u4", copy=False).tofile(stream)
