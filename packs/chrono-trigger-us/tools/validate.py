"""Asset validation and launch options specific to the Chrono renderer."""
from array import array
import json
import math
from pathlib import Path
import struct
import sys

VERTEX = struct.Struct("<9f3xBI")
JOINT_COUNT = 256


def validate_mesh(path):
    with path.open("rb") as stream:
        header = stream.read(12)
        if len(header) != 12:
            raise ValueError(f"Cabeçalho de malha incompleto em {path.name}.")
        tag, vertices, indices = struct.unpack("<4sII", header)
        size = 12 + vertices * VERTEX.size + indices * 4
        actual = path.stat().st_size
        if (tag not in (b"MSH3", b"MSH4") or indices % 3 or not 0 < vertices <= 4_000_000
                or not 0 < indices <= 20_000_000 or not size <= actual <= 300_000_000
                or (tag == b"MSH3" and actual != size)):
            raise ValueError(f"Malha inválida em {path.name}.")
        for offset in range(0, vertices, 16384):
            length = min(16384, vertices - offset) * VERTEX.size
            data = stream.read(length)
            if len(data) != length:
                raise ValueError(f"Dados de vértice incompletos em {path.name}.")
            for vertex in VERTEX.iter_unpack(data):
                if not all(map(math.isfinite, vertex[:9])):
                    raise ValueError(f"Coordenada não finita em {path.name}.")
                if not any(vertex[3:6]):
                    raise ValueError(f"Normal nula em {path.name}.")
                material, joints = vertex[9:]
                if (joints & 255) >= JOINT_COUNT or (joints >> 8) >= JOINT_COUNT:
                    raise ValueError(f"Índice de junta inválido em {path.name}.")
                if tag == b"MSH4" and material > 31:
                    raise ValueError(f"Material fora de 0 a 31 em {path.name}.")
                if tag == b"MSH4" and joints > 255 and not 0 <= vertex[8] <= 1:
                    raise ValueError(f"Peso de junta inválido em {path.name}.")
        for offset in range(0, indices, 65536):
            data = array("I")
            data.fromfile(stream, min(65536, indices - offset))
            if sys.byteorder == "big":
                data.byteswap()
            if max(data) >= vertices:
                raise ValueError(f"Índice de vértice inválido em {path.name}.")
        if tag == b"MSH4":
            sys.path.insert(0, str(Path(__file__).resolve().parents[3]))
            from sdk.msh4 import decode
            try:
                decode(stream.read(), vertices, indices)
            except ValueError as error:
                raise ValueError(f"{path.name} · {error}") from error


def validate_shader(path):
    data = path.read_bytes()
    if len(data) < 32 or data[:4] != b"DXBC":
        raise ValueError(f"Shader ausente ou incompleto em {path.name}.")
    size, count = struct.unpack_from("<II", data, 24)
    table_end = 32 + count * 4
    if size != len(data) or not count or table_end > size:
        raise ValueError(f"Tamanho do shader inválido em {path.name}.")
    for offset in range(32, table_end, 4):
        start, = struct.unpack_from("<I", data, offset)
        if (not table_end <= start <= size - 8
                or struct.unpack_from("<I", data, start + 4)[0] > size - start - 8):
            raise ValueError(f"Bloco de shader incompleto em {path.name}.")


def validate_scene(root, edited=False):
    game = root / "assets"
    # Studio checks the manifest before staging the runtime-only input.
    # Validate every declared room, including additions with non-contiguous IDs.
    manifest = root / "pack.json"
    names = (json.loads(manifest.read_text(encoding="utf-8"))["assets"] if manifest.is_file()
             else [item.name for item in game.iterdir() if item.is_file()])
    if not any(name.endswith(".mesh") for name in names):
        raise ValueError("Nenhuma malha declarada pelo pack.")
    if any(Path(file).name != file for file in names):
        raise ValueError("Caminho de asset inválido no pack.")
    for file in sorted(names):
        if not file.endswith(".mesh"):
            continue
        path = game / file
        name = path.stem
        override = root / "overrides" / path.name
        if edited and (name in ("bedroom", "living-room", "actors") or override.exists()):
            path = override
        validate_mesh(path)
    for file in sorted(names):
        if not file.endswith(".ao3"):
            continue
        path = game / file
        with path.open("rb") as stream:
            tag, x, y, z, *origin, cell = struct.unpack("<4sIII4f", stream.read(32))
        if (tag != b"AO31" or min(x, y, z) < 1 or max(x, y) > 1024 or z > 256
                or not all(map(math.isfinite, origin)) or not .1 <= cell <= 64
                or path.stat().st_size != 32 + x * y * z):
            raise ValueError(f"Invalid lighting volume {path}")
    for name, size in (("joints", 1024), ("stage", 1024)):
        if (game / (name + ".bin")).stat().st_size != size:
            raise ValueError(f"Invalid {name} data")
    if (game / "poses.bin").read_bytes()[:4] != b"POS3":
        raise ValueError("Invalid pose data")
    for file in names:
        if file.endswith(".bin") and file.startswith(("motion", "visitors")):
            stride, max_records = (32, 17) if file.startswith("motion") else (28, 9)
            size = (game / file).stat().st_size
            if size % stride or not 1 <= size // stride <= max_records:
                raise ValueError(f"Tabela de atores inválida em {file}.")
    for shader in ("FilmPS", "LightPS", "VeilPS", "ScenePS", "SceneVS", "ScreenVS",
                   "SunVS", "TrailVS", "TrailPS"):
        validate_shader(game / (shader + ".cso"))


if __name__ == "__main__":
    import argparse
    parser = argparse.ArgumentParser()
    parser.add_argument("--root", type=Path, default=Path(__file__).resolve().parents[1],
                        help="Raiz do pack ou de um candidato isolado.")
    validate_scene(parser.parse_args().root)
