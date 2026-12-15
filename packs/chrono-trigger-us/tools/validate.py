"""Asset validation and launch options specific to the Chrono renderer."""
from pathlib import Path
import struct


def validate_scene(root, edited=False):
    game = root / "assets"
    for name in ("bedroom", "living-room", "actors", "crono", "gato", "square", "bell", "arena"):
        path = game / (name + ".mesh")
        override = root / "overrides" / path.name
        if edited and (name in ("bedroom", "living-room", "actors") or override.exists()):
            path = override
        with path.open("rb") as stream:
            tag, vertices, indices = struct.unpack("<4sII", stream.read(12))
        if (tag != b"MSH3" or indices % 3 or not vertices
                or path.stat().st_size != 12 + vertices * 44 + indices * 4):
            raise ValueError(f"Invalid scene mesh {path}")
    for name in ("square", "bell", "arena"):
        path = game / (name + ".ao3")
        with path.open("rb") as stream:
            tag, x, y, z = struct.unpack("<4sIII", stream.read(16))
        if tag != b"AO31" or min(x, y, z) < 1 or path.stat().st_size != 32 + x * y * z:
            raise ValueError(f"Invalid lighting volume {path}")
    for name, size in (("joints", 1024), ("stage", 1024)):
        if (game / (name + ".bin")).stat().st_size != size:
            raise ValueError(f"Invalid {name} data")
    if (game / "poses.bin").read_bytes()[:4] != b"POS3":
        raise ValueError("Invalid pose data")
    for room in (3, 4):
        if ((game / f"motion{room}.bin").stat().st_size not in range(32, 545, 32)
                or (game / f"visitors{room}.bin").stat().st_size not in range(28, 253, 28)):
            raise ValueError(f"Invalid actor data for room {room}")
    for shader in ("FilmPS", "LightPS", "VeilPS", "ScenePS", "SceneVS", "ScreenVS",
                   "SunVS", "TrailVS", "TrailPS"):
        path = game / (shader + ".cso")
        if path.read_bytes()[:4] != b"DXBC":
            raise ValueError(f"Invalid shader {path}")


if __name__ == "__main__":
    validate_scene(Path(__file__).resolve().parents[1])
