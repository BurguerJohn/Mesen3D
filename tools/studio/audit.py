"""Screen multiple scenes with the real emulator without filling the capture history."""
import csv
from collections import Counter
from dataclasses import dataclass
from pathlib import Path
import struct
import subprocess
import zipfile

from PIL import Image

from launcher.catalog import SCENE_ID, digest
from launcher.runtime import LaunchOptions
from .audit_page import render
from .emulator import Take
from .project import read_json, timestamp, write_json
from .recording import Capture
from .review import thumbnail

KINDS = {"continuous": "3D contínuo", "start": "1º quadro em SNES", "transition": "Transição", "native": "Só SNES",
         "inspect": "Revisar", "error": "Erro"}


def classify(counts, gaps, turns, ranges=()):
    if gaps or turns:
        return "inspect"
    if not counts["3d"]:
        return "native"
    if len(ranges) == 2 and ranges[0]["length"] == 1 and ranges[1]["mode"] == "3d":
        return "start"
    return "transition" if counts["native"] or counts["declined"] else "continuous"


@dataclass
class AuditReport:
    folder: Path
    data: dict

    @property
    def rows(self):
        return self.data["results"]

    @property
    def totals(self):
        return Counter(row["kind"] for row in self.rows)

    @property
    def description(self):
        counts = self.totals
        return "   ·   ".join(f"{label} ({counts[key]})" for key, label in KINDS.items() if counts[key])

    def save(self):
        write_json(self.folder / "audit.json", self.data)
        (self.folder / "index.html").write_text(render(self, KINDS), encoding="utf-8")
        with (self.folder / "audit.csv").open("w", newline="", encoding="utf-8-sig") as file:
            writer = csv.writer(file)
            writer.writerow(["cena", "resultado", "quadros", "intervalo", "3D", "SNES", "retornos",
                             "telas_pretas_snes", "interrupções",
                             "inversões", "mediana_ms", "quadro", "erro"])
            for row in self.rows:
                counts = row.get("counts", {})
                key = row["scene"]
                writer.writerow(["'" + key if key.startswith("-") else key, KINDS[row["kind"]],
                                 row.get("frames", self.data["frames"]), row.get("stride", self.data["stride"]),
                                 counts.get("3d"), counts.get("native"), counts.get("declined"),
                                 row.get("black_native"),
                                 " ".join(map(str, row.get("brief_gaps", []))),
                                 " ".join(map(str, row.get("brief_turns", []))),
                                 row.get("median_ms"), row.get("preview"), row.get("error")])

    @classmethod
    def recent(cls, project):
        for path in sorted(project.audits.glob("*/audit.json"), reverse=True):
            try:
                data = read_json(path)
                if (data["format"] == 1 and data["sha256"] == project.game.sha256
                        and isinstance(data.get("variant"), str) and isinstance(data.get("results"), list)
                        and all(isinstance(r, dict) for r in data["results"])):
                    yield cls(path.parent, data)
            except (OSError, ValueError, TypeError, KeyError):
                continue

    @classmethod
    def latest(cls, project):
        return next(cls.recent(project), None)


@dataclass(frozen=True)
class AuditPreview:
    path: Path
    frame: int
    duration: int
    stride: int

    @property
    def label(self):
        return f"Prévia 3D  ·  #{self.frame}"

    def image(self):
        with Image.open(self.path) as image:
            if image.size != (256, 224):
                raise ValueError("Tamanho inválido na prévia da verificação.")
            return image.convert("RGB")


class AuditIndex:
    """Keep previews of other scenes available after running a filtered subset."""
    def __init__(self, project):
        self.latest = None
        self.previews = {}
        for report in AuditReport.recent(project):
            page = report.folder / "index.html"
            if self.latest is None and page.is_file():
                self.latest = page
            if report.data["variant"] != "installed":
                continue
            for row in report.rows:
                scene, sha = row.get("scene"), row.get("source_sha256")
                if (row.get("mode") != "3d" or not isinstance(scene, str) or not SCENE_ID.fullmatch(scene)
                        or not isinstance(sha, str) or (scene, sha) in self.previews):
                    continue
                path = report.folder / f"preview-{scene}.png"
                duration = row.get("frames", report.data.get("frames"))
                step = row.get("stride", report.data.get("stride"))
                if path.is_file() and all(type(n) is int for n in (row.get("preview"), duration, step)):
                    self.previews[scene, sha] = AuditPreview(path, row["preview"], duration, step)

    def preview(self, scene, source):
        if scene and source and source.is_file() and self.previews:
            return self.previews.get((scene, digest(source)))


class Audit:
    def __init__(self, project, progress=print):
        self.project, self.progress = project, progress

    def sample(self, take, data):
        runner = Capture(self.project, lambda _: None)
        trial = False if data["variant"] == "installed" else data["variant"]
        with runner.temporary(take, trial) as rec:
            if any(rec.data[k] != data[k] for k in ("variant", "renderer_sha256", "assets_sha256")):
                raise ValueError("A versão mudou durante a verificação.")
            sample = rec.samples[rec.preview_index]
            preview = thumbnail(rec.image(sample), (256, 224))
            info = rec.summary
            kind = classify(info["counts"], info["brief_gaps"], info["brief_turns"], info["ranges"])
            row = {"scene": take.options.scene, "source_sha256": rec.data["source_sha256"], "kind": kind,
                   "frames": take.frames, "stride": take.stride, "preview": sample["n"], "mode": sample["mode"],
                   "black_native": sum(bool(f.get("black")) for f in rec.frames), **info}
            return row, preview

    def extend(self, take, data, row, preview):
        if take.frames < 180 and preview.convert("L").resize((1, 1)).getpixel((0, 0)) < 20:
            self.progress(f"Prévia escura  ·  {take.options.scene}  ·  Conferindo 180 quadros…")
            longer = Take(take.options, 180, max(3, min(6, take.stride)), take.inputs)
            result, image = self.sample(longer, data)
            if row["source_sha256"] != result["source_sha256"]:
                raise ValueError("O estado mudou entre as duas verificações.")
            result["initial_counts"] = row["counts"]
            return result, image
        return row, preview

    def run(self, scenes=None, trial=False, frames=24, stride=6, cancelled=None, extend_dark=False):
        project = self.project
        keys = list(dict.fromkeys(project.highlights if scenes is None else scenes))
        if not keys or not set(keys) <= set(project.scenes):
            raise ValueError("Escolha cenas disponíveis para este cartucho.")
        version = project.variant(trial)
        if not version:
            raise ValueError("A verificação de cenas requer um pack 3D.")
        project.validate(version)
        takes = [Take(LaunchOptions(scene=key), frames, stride) for key in keys]
        stamp = timestamp()
        game = project.game
        data = {"format": 1, "date": stamp, "title": game.title, "sha256": game.sha256,
                "pack": game.id, "variant": version.name, "renderer_sha256": digest(version.renderer),
                "assets_sha256": version.fingerprint(game.pack), "frames": frames,
                "stride": stride, "results": []}
        with project.scratch() as tmp:
            output = Path(tmp) / "audit"
            output.mkdir()
            report = AuditReport(output, data)
            for i, take in enumerate(takes, 1):
                if cancelled and cancelled():
                    return None
                scene = take.options.scene
                self.progress(f"Verificando {i}/{len(keys)}   ·   {scene}")
                try:
                    row, preview = self.sample(take, data)
                    if extend_dark and not (cancelled and cancelled()):
                        row, preview = self.extend(take, data, row, preview)
                    preview.save(output / f"preview-{scene}.png")
                except (OSError, ValueError, RuntimeError, struct.error, subprocess.TimeoutExpired,
                        zipfile.BadZipFile) as exc:
                    row = {"scene": scene, "kind": "error", "error": str(exc)[:500]}
                report.rows.append(row)
            if cancelled and cancelled():
                return None
            report.save()
            destination = project.audits / stamp
            destination.parent.mkdir(parents=True, exist_ok=True)
            output.rename(destination)
            return AuditReport(destination, data)
