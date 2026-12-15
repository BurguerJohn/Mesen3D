"""Asset validation and launch options specific to the Chrono renderer."""
import os
import struct


def validate_scene(root, edited=False):
    game = root / "game"
    for name in ("quarto", "sala", "atores", "crono", "gato", "praca", "sino", "arena"):
        path = game / (name + ".mesh")
        override = root / "edicao" / path.name
        if edited and (name in ("quarto", "sala", "atores") or override.exists()):
            path = override
        with path.open("rb") as stream:
            tag, vertices, indices = struct.unpack("<4sII", stream.read(12))
        if (tag != b"MSH3" or indices % 3 or not vertices
                or path.stat().st_size != 12 + vertices * 44 + indices * 4):
            raise ValueError(f"Invalid scene mesh {path}")
    for name in ("praca", "sino", "arena"):
        path = game / (name + ".ao3")
        with path.open("rb") as stream:
            tag, x, y, z = struct.unpack("<4sIII", stream.read(16))
        if tag != b"AO31" or min(x, y, z) < 1 or path.stat().st_size != 32 + x * y * z:
            raise ValueError(f"Invalid lighting volume {path}")
    for name, size in (("juntas", 1024), ("palco", 1024)):
        if (game / (name + ".bin")).stat().st_size != size:
            raise ValueError(f"Invalid {name} data")
    if (game / "poses.bin").read_bytes()[:4] != b"POS3":
        raise ValueError("Invalid pose data")
    for room in (3, 4):
        if ((game / f"movimento{room}.bin").stat().st_size not in range(32, 545, 32)
                or (game / f"visitantes{room}.bin").stat().st_size not in range(28, 253, 28)):
            raise ValueError(f"Invalid actor data for room {room}")
    for shader in ("FilmPS", "LightPS", "VeilPS", "ScenePS", "SceneVS", "ScreenVS",
                   "SunVS", "TrailVS", "TrailPS"):
        path = game / (shader + ".cso")
        if path.read_bytes()[:4] != b"DXBC":
            raise ValueError(f"Invalid shader {path}")


def configure(pack, player, args):
    root = pack.root
    if args.pixel or args.sem_cenario:
        env = {}
        for key, name, magic, stride in (("CT_PACK", "sprites", b"CTOBJ2X1", 1152),
                                         ("CT_DECOR", "casa", b"CTDECOR1", 294)):
            if key == "CT_DECOR" and args.sem_cenario:
                continue
            path = root / "pixel" / (name + ".bin")
            data = path.read_bytes()
            if data[:8] != magic or (len(data) - 8) % stride:
                raise ValueError(f"Invalid pixel pack {path}")
            env[key] = os.path.relpath(path, player)
        return env

    validate_scene(root, args.edicao)
    env = dict(CT_DIORAMA="1", CT_ASSET_ROOT=str(root), CT_VIEW=str(args.camera),
               CT_SS="1" if args.leve else "2",
               CT_VICTORY_VIDEO=str(root / "videos" / pack.victory) if pack.victory else "")
    if args.edicao:
        env["CT_CUSTOM_MESH"] = "1"
    if args.sem_desfoque:
        env["CT_DOF"] = "0"
    return env
