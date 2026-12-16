"""Build one offline sprite/render pair for each distinct pose, action and room."""
from collections import Counter
from dataclasses import dataclass, field
import math
import os
from pathlib import Path
import sys
import zlib

from .emulator import Take
from .project import read_json, run, timestamp, write_json
from .recording import Capture, Recording
from .selection import replay, selection
from .sprites import Objects
from .study import Study


@dataclass
class Entry:
    index: int
    pose_id: object
    action_id: object
    room: object
    count: int = 0
    samples: int = 0
    flags: Counter = field(default_factory=Counter)
    scenes: Counter = field(default_factory=Counter)
    sources: dict = field(default_factory=dict)
    choice: dict = field(default_factory=dict)
    score: int = -1

    def summary(self):
        if not self.choice:
            self.flags["no_sample"] = self.count
        return {"pose_id": self.pose_id, "action_id": self.action_id, "room": self.room,
                "occurrences": self.count, "samples": self.samples, "scenes": dict(self.scenes),
                "sources": list(self.sources.values()), "flags": dict(self.flags), **self.choice}


def hero_sprite(recording, row, settings):
    obj = Objects(recording.objects(row))
    if obj.number != row["n"]:
        raise ValueError(f'Sprite e imagem fora de sincronia no quadro {row["n"]}.')
    low, high = settings.get("tiles", (0, 511))
    palette = settings.get("palette")
    hero = row.get("hero")
    chosen = [s for s in obj.visible if low <= s.tile <= high and
              (palette is None or s.palette == palette)]
    if hero:
        def distance(s):
            return math.hypot(s.x+s.width/2-hero["x"], s.y+s.height/2-hero["y"])
        chosen = [s for s in chosen if distance(s) < 64]
        if chosen and not settings.get("tiles"):
            nearby = obj.group(min(chosen, key=distance))
            chosen = [s for s in chosen if s in nearby]
    elif palette is None:
        chosen = []
    if not chosen:
        return None, [], None
    frame = obj.compose(chosen)
    box = frame.getbbox()
    return frame.crop(box) if box else None, [s.slot for s in chosen], box


def render_crop(recording, row, settings, info):
    if row["mode"] != "3d":
        return None, None
    image = recording.image(row)
    if info and "bounds" in info:
        if not info["bounds"]:
            return None, None
        left, top, right, bottom = info["bounds"]
        x, y = (left+right)*.5, (top+bottom)*.5
        span = max(18, (right-left)*1.25, (bottom-top)*1.25)
    elif "hero" in row and not settings.get("projection"):
        dx, dy = settings.get("anchor", (0, -16))
        x, y = row["hero"]["x"]+dx, row["hero"]["y"]+dy
        span = settings.get("span", 64)
    else:
        return None, None
    if not all(math.isfinite(n) for n in (x, y, span)) or span <= 0:
        raise ValueError("Enquadramento inválido para o protagonista.")
    sx, sy = image.width/256, image.height/224
    rectangle = [max(0, round((x-span*.5)*sx)), max(0, round((y-span*.5)*sy)),
                 min(image.width, round((x+span*.5)*sx)), min(image.height, round((y+span*.5)*sy))]
    if rectangle[2] <= rectangle[0] or rectangle[3] <= rectangle[1]:
        return None, None
    return image.crop(rectangle), rectangle


class PoseCatalog:
    def __init__(self, project, progress=print):
        self.project = project
        self.progress = progress
        self.settings = project.settings.get("pose_catalog", {})
        self.entries = {}
        self.sessions = []
        self.folder = None

    def projection(self, recording):
        if not self.settings.get("projection"):
            return {}
        frames = [f for f in recording.frames if f["mode"] == "3d"]
        if not frames:
            return {}
        # This adapter is trusted pack code. The recording only supplies
        # numbered binary frames. It never selects a path to a DLL or script.
        study = Study(self.project, recording)
        source = study._source()
        env = {k: v for k, v in os.environ.items() if not k.startswith(("M3D_", "CT_"))}
        env.update(M3D_ASSET_ROOT=str(source.assets), STUDIO_RENDERER=str(source.renderer))
        with self.project.scratch() as temp:
            folder = Path(temp)
            study._write_sequence(folder, frames[-1]["n"])
            run([sys.executable, self.project.game.pack.root / "tools/catalog.py"], folder, env=env)
            data = read_json(folder / "catalog.json")
            if set(data) != {str(f["n"]) for f in frames}:
                raise ValueError("O adaptador de poses não retornou todos os quadros 3D.")
            return data

    def identify(self, row, info, sprite):
        fields, hero = row.get("fields", {}), row.get("hero", {})
        room = fields.get(self.settings.get("room"), row.get("room"))
        action = fields.get(self.settings.get("action"), hero.get("action"))
        pose = fields.get(self.settings.get("pose"), info.get("pose_id"))
        if pose is None and sprite is not None:
            pose = f"obj-{zlib.crc32(sprite.tobytes()):08x}"
        return pose, action, room

    def scan(self, recording):
        positions = self.projection(recording)
        scene = recording.data.get("state_name") or recording.data["scene"]
        identifier = recording.data["date"]
        self.sessions.append({"scene": scene, "date": identifier, "variant": recording.data["variant"],
                              "source_sha256": recording.data.get("source_sha256"),
                              "frames": len(recording.frames), "samples": len(recording.samples)})
        turns = set(recording.summary.get("brief_turns", []))
        known = self.settings.get("known", [])
        self.progress(f"{scene} · {len(recording.frames)} quadros")
        for row in recording.frames:
            number = row["n"]
            info = positions.get(str(number), {})
            sprite, slots, box = hero_sprite(recording, row, self.settings) if row["saved"] else (None, [], None)
            key = self.identify(row, info, sprite)
            entry = self.entries.get(key)
            if entry is None:
                entry = self.entries[key] = Entry(len(self.entries)+1, *key)
            entry.count += 1
            entry.scenes[scene] += 1
            source = entry.sources.setdefault(identifier, {
                "scene": scene, "date": identifier, "first": number, "count": 0})
            source["count"] += 1
            if row["mode"] != "3d":
                entry.flags["no_3d"] += 1
            if number in turns:
                entry.flags["abrupt_turn"] += 1
            if not isinstance(key[0], int) or not any(low <= key[0] <= high for low, high in known):
                entry.flags["unknown_pose"] += 1
            if not row["saved"]:
                continue
            entry.samples += 1
            if sprite is None:
                entry.flags["invisible"] += 1
            # Only compare samples from the exact same tick. Prefer a bright,
            # fully rendered example and keep counts for all other frames.
            score = int(sprite is not None)*1024 + int(row["mode"] == "3d")*512 + row.get("luma", 0)
            if score <= entry.score and not self.settings.get("projection"):
                continue
            crop, rect = render_crop(recording, row, self.settings, info)
            if row["mode"] == "3d" and crop is None:
                entry.flags["offscreen"] += 1
                score -= 512
            if score <= entry.score:
                continue
            pair = {"scene": scene, "frame": number, "date": identifier,
                    "mode": row["mode"], "slots": slots, "snes_box": box, "render_box": rect,
                    "obj_pose_id": info.get("pose_id"), "input_sha256": row.get("input_sha256")}
            for name, image in (("snes", sprite), ("render", crop)):
                pair[name] = None
                if image is not None:
                    path = f"images/{entry.index:04d}-{name}.png"
                    image.save(self.folder / path)
                    pair[name] = path
            entry.choice, entry.score = pair, score

    def run(self, *, scenes=None, states=None, captures=None, frames=48, inputs="", trial=False):
        from .pose_page import render
        from .reports import quantity
        self.folder = self.project.folder / "poses" / timestamp()
        self.entries, self.sessions = {}, []
        sources = list(selection(self.project, scenes, states, captures))
        (self.folder / "images").mkdir(parents=True)
        runner = Capture(self.project, self.progress)
        for source in sources:
            if isinstance(source, Recording):
                self.scan(source)
            else:
                buttons = "" if replay(self.project, source) else inputs
                take = Take(source, frames, 1, buttons, video=frames > 60)
                with runner.temporary(take, trial) as recording:
                    self.scan(recording)
        result = {"pack": self.project.game.id, "sessions": self.sessions,
                  "frames": sum(e.count for e in self.entries.values()),
                  "poses": [entry.summary() for entry in self.entries.values()]}
        write_json(self.folder / "poses.json", result)
        page = self.folder / "poses.html"
        page.write_text(render(result), encoding="utf-8")
        paired = sum(bool(item.get("snes") and item.get("render")) for item in result["poses"])
        combinations = quantity(len(self.entries), "combinação", "combinações")
        pairs = quantity(paired, "par", "pares")
        self.progress(f"{combinations} · {pairs} SNES × 3D · {quantity(result['frames'], 'quadro')}")
        return page
