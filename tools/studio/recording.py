"""Turn one isolated emulator run into a small, reviewable set of artifacts."""
import csv
import gzip
import hashlib
import re
import shutil
from collections import Counter, defaultdict
from contextlib import ExitStack, contextmanager
from dataclasses import replace
from itertools import groupby
from pathlib import Path
from statistics import median

from PIL import Image

from launcher.catalog import digest
from .emulator import Console, Take
from .project import Project, read_json, timestamp, write_json
from .review import Comparison, contact_sheet, LABELS
from .traces import draws, field_values, ppu_frames, ppu_image

DIRECTIONS = ("↑", "↓", "←", "→")


def write_timeline(path, frames):
    fields = dict.fromkeys(key for f in frames for key in f.get("fields", {}))
    with path.open("w", newline="", encoding="utf-8-sig") as file:
        writer = csv.writer(file)
        writer.writerow(["quadro", "modo", "imagem", "sala", "câmera", "render_us",
                         "herói_x", "herói_y", "direção", "ação_herói", *fields])
        for row in frames:
            hero = row.get("hero", {})
            writer.writerow([row["n"], row["mode"], int(row["saved"]), row.get("room"), row.get("view"),
                             row.get("us"), hero.get("x"), hero.get("y"), hero.get("direction"),
                             hero.get("action"), *(row.get("fields", {}).get(k) for k in fields)])


def summarize(frames):
    totals = Counter(f["mode"] for f in frames)
    times = [f["us"] for f in frames if f["mode"] == "3d"]
    ranges = []
    for mode, group in groupby(frames, key=lambda f: f["mode"]):
        run = list(group)
        ranges.append({"mode": mode, "first": run[0]["n"], "last": run[-1]["n"], "length": len(run)})
    # A brief interruption can contain both a missed selection and a rejected draw.
    def short_runs(key, surrounded):
        runs = [(value, list(items)) for value, items in groupby(frames, key=key)]
        return [items[0]["n"] for i, (value, items) in enumerate(runs[1:-1], 1)
                if len(items) <= 3 and surrounded(runs[i-1][0], value, runs[i+1][0])]

    gaps = short_runs(lambda f: f["mode"] == "3d", lambda a, b, c: a and not b and c)
    turns = short_runs(lambda f: f.get("hero", {}).get("direction") if f["mode"] == "3d" else None,
                       lambda a, b, c: a == c and {a, b} == {2, 3})
    return {"counts": {mode: totals[mode] for mode in LABELS}, "ranges": ranges, "brief_gaps": gaps,
            "brief_turns": turns, "median_ms": round(median(times) / 1000, 3) if times else None}


class Recording:
    def __init__(self, folder):
        self.folder = Path(folder)
        self.data = read_json(self.folder / "report.json")
        if not isinstance(self.data, dict) or self.data.get("format") != 1:
            raise ValueError("Versão de captura incompatível.")
        self.frames = self.data.get("frames")
        if (not isinstance(self.frames, list) or any(
                not isinstance(row, dict) or type(row.get("n")) is not int
                or row.get("mode") not in ("native", "3d", "declined") for row in self.frames)):
            raise ValueError("Registro de quadro inválido.")
        self.samples = [row for row in self.frames if row.get("saved")]
        if not self.samples:
            raise ValueError("Captura sem amostras válidas.")

    def available(self):
        """Ignore partial copies in the picker without altering the original folder."""
        if not all(field in self.data for field in ("stride", "camera", "inputs", "light", "no_blur", "summary")):
            return False
        files = {path.name for path in self.folder.iterdir()}
        for sample in self.samples:
            number = sample["n"]
            if f"{number}-snes.png" not in files or f"{number}.objbin" not in files:
                return False
            if sample["mode"] == "3d" and f"{number}-3d.png" not in files:
                return False
        return True

    @property
    def summary(self):
        return self.data["summary"]

    @property
    def preview_index(self):
        """Skip an opening fade, including fades in scenes that are naturally dark."""
        rendered = [(i, row) for i, row in enumerate(self.samples) if row["mode"] == "3d"]
        if not rendered:
            return 0
        if any("luma" not in row for _, row in rendered):
            return next((i for i, row in rendered if row.get("visible", True)), rendered[0][0])
        first = next((i for i, (_, row) in enumerate(rendered) if row["luma"] > 0), 0)
        early = rendered[first:first+12]
        levels = sorted(row["luma"] for _, row in early)
        # Ignore an isolated flash when we have enough samples.
        threshold = .9 * levels[round(.85 * (len(levels) - 1))]
        return next(i for i, row in early if row["luma"] >= threshold)

    @property
    def description(self):
        counts = self.summary["counts"]
        return (f"{counts['3d']}/{len(self.frames)} em 3D   ·   {counts['native']} SNES   ·   "
                f"{counts['declined']} retornos ao SNES   ·   {len(self.samples)} amostras")

    def image(self, row, native=False):
        suffix = "snes" if native or row["mode"] != "3d" else "3d"
        with Image.open(self.folder / f"{row['n']}-{suffix}.png") as image:
            return image.convert("RGB")

    def objects(self, row):
        return (self.folder / f"{row['n']}.objbin").read_bytes()


class CaptureHistory:
    """Group reports without decoding other scenes or ever trusting a saved source path."""

    def __init__(self, project):
        self.sha = project.game.sha256
        self.folders = defaultdict(list)
        for report in sorted(project.captures.glob("*/report.json"), reverse=True):
            match = re.fullmatch(r"\d{8}-\d{6}-\d{6}-(.+)", report.parent.name)
            if match:
                self.folders[match[1]].append(report.parent)

    def matches(self, name, source):
        if not self.folders.get(name) or (source and not source.is_file()):
            return
        sha = digest(source) if source else None
        for folder in self.folders[name]:
            try:
                recording = Recording(folder)
                data = recording.data
                if (data["scene"] == name and data["sha256"] == self.sha and data["source_sha256"] == sha
                        and isinstance(data.get("date"), str) and isinstance(data.get("variant"), str)
                        and recording.available()):
                    yield recording
            except (OSError, ValueError, TypeError, KeyError, AttributeError):
                continue


class Capture:
    def __init__(self, project: Project, progress=print):
        self.project = project
        self.progress = progress

    def _extract(self, take, raw, output, monitor):
        rows = []
        schema = self.project.settings.get("page")
        with ExitStack() as stack:
            obj = stack.enter_context((raw / "objects.bin").open("rb"))
            native = stack.enter_context((raw / "native.bin").open("rb"))
            if monitor:
                stream = stack.enter_context((raw / "monitor.bin").open("rb"))
                index = draws(stream, take.stride, take.verify)
                history = stack.enter_context(gzip.open(output / "poses.gz", "wb", compresslevel=1))
            else:
                index = {}
            # TestRunner may submit extra frames while closing. The requested
            # window starts at the first PPU frame and has exactly N records.
            for n, oam, width, pixels in ppu_frames(obj, native, take.frames):
                draw = index.get(n)
                saved = n % take.stride == 0
                mode = "3d" if draw and draw.rendered else "declined" if draw else "native"
                signature = hashlib.sha256(pixels)
                signature.update(oam)
                row = {"n": n, "mode": mode, "saved": saved, "input_sha256": signature.hexdigest()}
                if mode != "3d":
                    row["black"] = ppu_image(width, pixels).getbbox() is None
                if draw:
                    if draw.view != take.options.camera:
                        raise ValueError(f"Câmera incorreta no quadro {n}. Mesen usou {draw.view}.")
                    row.update(room=draw.room, view=draw.view, us=draw.micros,
                               size=[draw.width, draw.height])
                    pose = draw.pose(stream)
                    row["fields"] = field_values(pose, schema)
                    if draw.rgb_hash:
                        row["rgb_sha256"] = draw.rgb_hash
                    if draw.rendered:
                        history.write(pose)
                    if draw.motion & 128:
                        row.update(hero={"x": draw.x, "y": draw.y, "direction": draw.motion & 3,
                                         "action": (draw.motion >> 2) & 31})
                rows.append(row)
                if not saved:
                    continue
                if draw:
                    frame, snes, result = draw.sample(stream)
                    (output / f"{n}.frame").write_bytes(frame)
                    if result is not None:
                        row["luma"] = result.convert("L").resize((1, 1)).getpixel((0, 0))
                        result.save(output / f"{n}-3d.png", compress_level=2)
                else:
                    snes = ppu_image(width, pixels)
                snes.save(output / f"{n}-snes.png", compress_level=2)
                (output / f"{n}.objbin").write_bytes(oam)
        return rows

    @contextmanager
    def temporary(self, take: Take, trial=False):
        """Provide a synchronized recording only for the duration of a review."""
        if trial and take.options.original:
            raise ValueError("Selecione o renderizador de teste ou a imagem SNES.")
        variant = None if take.options.original else self.project.variant(trial)
        with self.project.scratch() as tmp:
            raw = Path(tmp) / "player"
            stage = Path(tmp) / "results"
            stage.mkdir()
            # Raw images are transient. Leave room for the player copy and PNG output.
            samples = (take.frames + take.stride - 1) // take.stride
            needed = 250_000_000 + 510_000 * take.frames + samples * (14_000_000 if variant else 1_000_000)
            if shutil.disk_usage(tmp).free < needed:
                raise ValueError("Pouco espaço livre para a captura. Diminua os quadros ou aumente o intervalo.")
            Console(self.project, raw, self.progress).record(take, variant)
            self.progress("Sincronizando imagens, poses e sprites…")
            frames = self._extract(take, raw, stage, variant is not None)
            if take.telemetry:
                log = raw / "telemetry.jsonl"
                if not log.is_file() or not log.stat().st_size:
                    raise ValueError("A DLL não gravou telemetria. Selecione um build compatível com --trial.")
                shutil.copyfile(log, stage / log.name)
            if take.wram:
                from .wram import save_trace
                save_trace(raw, stage, frames)
            game = self.project.game
            source = take.options.state
            if take.options.scene:
                source = game.pack.scene_path(take.options.scene)
            scene = take.options.scene or ("state" if source else "boot")
            stamp = timestamp()
            data = {
                "format": 1, "title": game.title, "sha256": game.sha256, "pack": game.id,
                "date": stamp, "scene": scene, "source_sha256": digest(source) if source else None,
                "state_name": source.name if take.options.state and source else None,
                "variant": variant.name if variant else "native",
                "renderer_sha256": digest(variant.renderer) if variant else None,
                "assets_sha256": variant.fingerprint(game.pack) if variant else None,
                "camera": take.options.camera, "light": take.options.light,
                "no_blur": take.options.no_blur, "stride": take.stride, "inputs": take.inputs,
                "wram": take.wram, "video": take.video,
                "debug_view": take.debug_view, "telemetry": take.telemetry,
                "frames": frames, "summary": summarize(frames),
            }
            for file in raw.glob("*.log"):
                if file.stat().st_size and file.name != "console.log":
                    shutil.copyfile(file, stage / file.name)
            write_json(stage / "report.json", data)
            yield Recording(stage)

    def record(self, take: Take, trial=False):
        with self.temporary(take, trial) as rec:
            write_timeline(rec.folder / "timeline.csv", rec.frames)
            contact_sheet(rec)
            destination = self.project.captures / f"{rec.data['date']}-{rec.data['scene']}"
            destination.parent.mkdir(parents=True, exist_ok=True)
            rec.folder.rename(destination)
            return Recording(destination)

    def compare(self, take, trial=True):
        candidate = self.project.variant(trial or True)
        take = replace(take, verify=True)
        self.progress("A · versão instalada")
        before = self.record(take)
        self.progress("B · versão de teste")
        after = self.record(take, candidate.name)
        self.progress("Conferindo sincronia e diferenças…")
        return before, after, Comparison(before, after).save()
