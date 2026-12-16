"""Portable, little-endian texture extension. No Blender or NumPy needed for validation.

MSH4 retains the MSH3 header, vertex and index layout. A separate float2 UV
stream keeps the procedural coordinates and skin weight intact. A single
revision contains all maps, so a live swap cannot mix atlas generations.
"""
from dataclasses import dataclass
from itertools import chain
import math
import struct
import zlib

HEADER = struct.Struct("<4sII")
EXTENSION = struct.Struct("<4sIII")
RUN = struct.Struct("<III")
IMAGE = struct.Struct("<IIII")
UV = struct.Struct("<ff")
MAX_BYTES = 300_000_000
MAX_EDGE = 4096
MAX_ATLASES = 128
MAX_RUNS = 65_536
ROLES = {"environment": 0, "living": 1, "hero": 3}
ADDRESS = ("EXTEND", "REPEAT", "MIRROR")


@dataclass(frozen=True)
class Atlas:
    width: int
    height: int
    albedo: bytes
    mask: bytes = b""
    address: int = 0

    def validate(self):
        if not (0 < self.width <= MAX_EDGE and 0 < self.height <= MAX_EDGE):
            raise ValueError(f"Atlas fora do limite de 1 a {MAX_EDGE} pixels por eixo.")
        size = self.width * self.height * 4
        if len(self.albedo) != size or (self.mask and len(self.mask) != size):
            raise ValueError("Albedo ou máscara RGBA8 incompleta.")
        if self.address not in range(len(ADDRESS)):
            raise ValueError("Endereçamento UV desconhecido.")
        if self.mask and max(self.mask[::4]) > 31:
            raise ValueError("O canal R da máscara deve usar materiais de 0 a 31.")


@dataclass(frozen=True)
class Surface:
    role: int = 0
    atlas: Atlas = None


def check_runs(runs, indices, textures):
    if not 0 < len(runs) <= MAX_RUNS or not 0 < textures <= MAX_ATLASES:
        raise ValueError("Quantidade inválida de lotes ou atlas MSH4.")
    used = set()
    total = 0
    for count, role, slot in runs:
        if count <= 0 or count % 3 or role not in ROLES.values() or not 0 <= slot <= textures:
            raise ValueError("Lote MSH4 com índices, flags ou textura inválidos.")
        total += count
        if slot:
            used.add(slot)
    if total != indices or len(used) != textures:
        raise ValueError("Os lotes MSH4 devem cobrir todos os índices e usar todos os atlas.")


def encode(uv, runs, atlases, nv, ni):
    """Atlas indices are one-based. Slot zero retains the vertex color path."""
    check_runs(runs, ni, len(atlases))
    if len(uv) != nv * UV.size:
        raise ValueError("Quantidade de UVs incompatível com a malha.")
    if not all(map(math.isfinite, chain.from_iterable(UV.iter_unpack(uv)))):
        raise ValueError("Coordenada UV não finita.")
    size = HEADER.size + 44 * nv + 4 * ni + EXTENSION.size + len(uv) + RUN.size * len(runs)
    size += sum(IMAGE.size + len(a.albedo) + len(a.mask) for a in atlases)
    if size > MAX_BYTES:
        raise ValueError("Malha com texturas acima do limite de 300 MB.")
    body = bytearray(uv)
    for run in runs:
        body.extend(RUN.pack(*run))
    for atlas in atlases:
        atlas.validate()
        body.extend(IMAGE.pack(atlas.width, atlas.height, int(bool(atlas.mask)), atlas.address))
        body.extend(atlas.albedo)
        body.extend(atlas.mask)
    return EXTENSION.pack(b"UV04", len(runs), len(atlases), zlib.crc32(body)) + body


def decode(extension, nv, ni):
    data = memoryview(extension)
    offset = 0

    def take(size):
        nonlocal offset
        if size > len(data) - offset:
            raise ValueError("Dados MSH4 incompletos.")
        offset += size
        return data[offset-size:offset]

    if 12 + 44 * nv + 4 * ni + len(data) > MAX_BYTES:
        raise ValueError("Malha com texturas acima do limite de 300 MB.")
    magic, count, textures, crc = EXTENSION.unpack(take(EXTENSION.size))
    if magic != b"UV04" or zlib.crc32(data[offset:]) != crc:
        raise ValueError("Extensão UV ou checksum MSH4 inválido.")
    if count > MAX_RUNS:
        raise ValueError("Quantidade excessiva de lotes MSH4.")
    uv = take(nv * UV.size)
    if not all(map(math.isfinite, chain.from_iterable(UV.iter_unpack(uv)))):
        raise ValueError("Coordenada UV não finita.")
    runs = list(RUN.iter_unpack(take(count * RUN.size)))
    check_runs(runs, ni, textures)
    atlases = []
    for _ in range(textures):
        width, height, masked, address = IMAGE.unpack(take(IMAGE.size))
        if masked not in (0, 1):
            raise ValueError("Flag de máscara MSH4 inválida.")
        size = 4 * width * height
        atlas = Atlas(width, height, bytes(take(size)), bytes(take(size * masked)), address)
        atlas.validate()
        atlases.append(atlas)
    if offset != len(data):
        raise ValueError("Bytes inesperados após os atlas MSH4.")
    return uv, runs, atlases


def check_package(mesh):
    """Validate the embedded maps in the actual runtime ZIP, even without SDK assets."""
    header = mesh.read(HEADER.size)
    if len(header) != HEADER.size or header[:4] != b"MSH4":
        return
    _, nv, ni = HEADER.unpack(header)
    if not 0 < nv <= 4_000_000 or not 0 < ni <= 20_000_000 or ni % 3:
        raise ValueError("Contagem MSH4 inválida no pacote.")
    offset = HEADER.size + nv * 44 + ni * 4
    mesh.seek(offset)
    decode(mesh.read(MAX_BYTES - offset + 1), nv, ni)
