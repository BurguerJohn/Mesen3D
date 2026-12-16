"""Build RoomRegistry from the same descriptors used by Blender and the pose catalog."""
import json
import math
from pathlib import Path
import re
import sys

PACK = Path(__file__).resolve().parents[1]
EFFECTS = {"outdoor", "wide_window", "festival", "fountain", "spotlight"}


def number(value):
    if type(value) not in (float, int) or not math.isfinite(value) or abs(value) > 1_000_000:
        raise ValueError(f"Coordenada ou potência inválida em {value!r}.")
    return repr(float(value)) + "f"


def vector(values, size):
    if not isinstance(values, list) or len(values) != size:
        raise ValueError(f"Esperados {size} componentes em {values!r}.")
    return "{" + ", ".join(map(number, values)) + "}"


def generate(config, assets):
    def asset(name, suffix=""):
        if name is None:
            return "nullptr"
        if not re.fullmatch(r"[a-z0-9_-]+(?:\.bin)?", name) or name + suffix not in assets:
            raise ValueError(f"Arquivo de sala ausente do pack.json ou inválido • {name}{suffix}")
        return json.dumps(name)

    ids, maps, exterior = set(), set(), set()
    declarations, rows, signatures = [], [], set()
    for room in config["rooms"]:
        key, map_id, hero = room["id"], room["map"], room["hero_slot"]
        if type(key) is not int or not 1 <= key <= 65535 or key in ids:
            raise ValueError(f"Identificador de sala inválido ou repetido • {key}")
        if type(map_id) is not int or not 0 <= map_id <= 65535 or map_id in maps:
            raise ValueError(f"Mapa inválido ou repetido • {map_id}")
        ids.add(key)
        maps.add(map_id)
        if type(hero) is not int or not 0 <= hero <= 37:
            raise ValueError(f"Slots da equipe fora de field[40] na sala {key}.")
        effects = room["effects"]
        if not isinstance(effects, list) or not set(effects) <= EFFECTS:
            raise ValueError(f"Efeito desconhecido na sala {key}.")
        terrain = room.get("terrain", "Flat")
        inside = room.get("interior", "None")
        encounter = room.get("encounter", "None")
        if (terrain not in ("Flat", "Plaza", "Bell") or inside not in ("None", "Bedroom", "Kitchen")
                or encounter not in ("None", "Gato")):
            raise ValueError(f"Comportamento desconhecido na sala {key}.")
        signature = "nullptr"
        if "outdoor" in effects:
            exterior.add(key)
            if not room.get("ao") or inside != "None":
                raise ValueError(f"Exterior sem AO ou com interior na sala {key}.")
        else:
            cells = room["signature"]
            if len(cells) != 8 or any(not re.fullmatch(r"[0-9a-fA-F]{4}", cell) for cell in cells):
                raise ValueError(f"Assinatura de fundo inválida na sala {key}.")
            values = tuple(int(cell, 16) for cell in cells)
            if values in signatures:
                raise ValueError(f"Assinatura de fundo repetida na sala {key}.")
            signatures.add(values)
            signature = f"tiles{key}"
            words = ", ".join("0x" + cell for cell in cells)
            declarations.append(f"static constexpr uint16_t {signature}[] = {{{words}}};")
        lamps = room.get("lamps", [])
        if (len(lamps) > 4 or not room["mesh"] or bool(room.get("visitors")) != bool(room.get("motion"))):
            raise ValueError(f"Luzes, malha ou visitantes inconsistentes na sala {key}.")
        fields = [str(key), str(map_id), asset(room["mesh"], ".mesh"), asset(room.get("ao"), ".ao3"),
                  " | ".join("CT_" + flag.upper() for flag in effects) or "0", str(hero),
                  "Terrain::" + terrain, "Interior::" + inside, "Encounter::" + encounter,
                  vector(room["camera"], 6), vector(room["sun"], 3),
                  "{" + ", ".join(vector(lamp, 4) for lamp in lamps) + "}",
                  vector(room.get("clock", [0, 0, 0]), 3), signature, asset(room.get("visitors")),
                  asset(room.get("motion"))]
        if room["camera"][4] <= 0 or not any(room["sun"][:2]):
            raise ValueError(f"Câmera ou direção de luz inválida na sala {key}.")
        rows.append("    {" + ", ".join(fields) + "}")
    if not rows or set(config["page"]["rooms"]) != exterior:
        raise ValueError("A página FIR1 deve cobrir todos os exteriores de rooms.")
    bands = []
    for first, last in config["pose_catalog"]["known"]:
        if type(first) is not int or type(last) is not int or not 0 <= first <= last <= 255:
            raise ValueError("Intervalo de poses inválido.")
        bands.append(f"(id >= {first} && id <= {last})")
    condition = " || ".join(bands) or "false"
    return "\n".join([*declarations, "static constexpr Room all[] = {",
                      ",\n".join(rows), "};", "static constexpr bool knownPose(int id) {",
                      f"    return {condition};", "}", ""])


if __name__ == "__main__":
    try:
        studio = json.loads((PACK / "studio.json").read_text(encoding="utf-8"))
        manifest = json.loads((PACK / "pack.json").read_text(encoding="utf-8"))
        Path(sys.argv[1]).write_text(generate(studio, set(manifest["assets"])), encoding="utf-8")
    except (ValueError, KeyError, TypeError, OSError, OverflowError) as error:
        sys.exit(f"RoomRegistry • {error}")
