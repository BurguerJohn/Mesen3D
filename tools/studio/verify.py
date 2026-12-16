"""Repeatable, input-driven checks against a single immutable Studio selection."""
from dataclasses import dataclass
from html import escape
from itertools import groupby
import math
from pathlib import Path
import re
import shutil
import struct
import subprocess

from launcher.catalog import digest
from launcher.runtime import LaunchOptions
from .emulator import Take
from .project import read_json, timestamp, write_json
from .recording import Capture, write_timeline
from .review import contact_sheet
from .telemetry import TelemetryReport


@dataclass(frozen=True)
class Result:
    folder: Path
    rows: list

    @property
    def passed(self):
        return bool(self.rows) and not any(row["errors"] for row in self.rows)

    @property
    def description(self):
        ok = sum(not row["errors"] for row in self.rows)
        return f"{ok}/{len(self.rows)} cenários aprovados" + ("" if self.passed else " · regressão")


def _sequence(values, expected):
    """Each checkpoint must occur in order, after the previous checkpoint."""
    remaining = iter(values)
    return all(any(value == target for value in remaining) for target in expected)


def _travel(frames):
    previous, distance = None, 0
    for frame in frames:
        hero = frame.get("hero")
        if hero and previous and frame["mode"] == "3d" and previous["room"] == frame.get("room"):
            dx = hero["x"] - previous["x"]
            dy = hero["y"] - previous["y"]
            step = math.hypot(dx, dy)
            if step <= 8:  # Never count a teleport or a room change as walking.
                distance += step
        previous = dict(hero, room=frame.get("room")) if hero and frame["mode"] == "3d" else None
    return round(distance, 2)


def evaluate(case, rec, report):
    summary = rec.summary
    frames = rec.frames
    if not frames:
        raise ValueError("A captura de regressão está vazia.")
    count = summary["counts"]["3d"]
    median = summary["median_ms"]
    ratio = count / len(frames)
    gaps, turns = len(summary["brief_gaps"]), len(summary["brief_turns"])
    rooms = [room for room, _ in groupby(row.get("room") for row in frames if row["mode"] == "3d")]
    distance = _travel(frames)
    errors = []
    if len(frames) != case["frames"]:
        errors.append("Duração divergente.")
    if ratio < case["min_3d_ratio"]:
        errors.append(f"3D em {ratio:.2%}, mínimo de {case['min_3d_ratio']:.2%}.")
    if gaps > case["max_brief_gaps"]:
        errors.append(f"Interrupções breves nos quadros {summary['brief_gaps']}.")
    if turns > case["max_brief_turns"]:
        errors.append(f"Inversões breves nos quadros {summary['brief_turns']}.")
    if median is None or not math.isfinite(median) or median < 0 or median > case["max_median_ms"]:
        errors.append(f"Mediana de {median} ms, limite de {case['max_median_ms']} ms.")
    if "rooms" in case and rooms != case["rooms"]:
        errors.append(f"Percurso observado {rooms}, esperado {case['rooms']}.")
    if distance < case.get("min_travel", 0):
        errors.append(f"Deslocamento insuficiente de {distance} px.")
    for key, expected in case.get("expect_fields", {}).items():
        values = (row.get("fields", {}).get(key) for row in frames if row["mode"] == "3d")
        if not _sequence(values, expected):
            errors.append(f"Sequência ausente em {key} • {expected}.")
    errors.extend(report.anomalies)
    if len(report.sessions) != 1 or not report.frames or report.frames < count:
        errors.append("Telemetria incompleta para a janela de captura.")
    elif (report.sessions[0].get("pack") != rec.data["pack"]
          or report.sessions[0].get("asset_sha256") != rec.data.get("assets_sha256")):
        errors.append("A telemetria pertence a outra versão do pack.")
    for reason, length in report.fallback_frames.items():
        limit = case["allowed_fallbacks"].get(reason, 0)
        if length > limit:
            errors.append(f"{reason} em {length} quadro(s), limite de {limit}.")
    if summary["counts"]["declined"] > sum(report.fallback_frames.values()):
        errors.append("Quadro recusado sem motivo na telemetria.")
    return dict(errors=errors, frames=len(frames), counts=summary["counts"], ratio=ratio,
                rooms=rooms, distance=distance, gaps=gaps, turns=turns, median_ms=median,
                first=frames[0]["n"], last=frames[-1]["n"], metrics=report.means,
                fallbacks=dict(report.fallback_frames), discoveries=list(report.discoveries.values()),
                source_sha256=rec.data.get("source_sha256"))


def scenario_take(case):
    name = case.get("id")
    if not isinstance(name, str) or not re.fullmatch(r"[a-z0-9][a-z0-9-]{0,47}", name):
        raise ValueError("ID de cenário inválido.")
    for key in ("title", "scene"):
        if not isinstance(case.get(key), str) or not case[key]:
            raise ValueError(f"Cenário {name} sem {key}.")
    for key in ("frames", "step", "max_brief_gaps", "max_brief_turns"):
        if type(case.get(key)) is not int or case[key] < 0:
            raise ValueError(f"Limite inválido em {name} • {key}.")
    for key in ("min_3d_ratio", "max_median_ms", "min_travel"):
        value = case.get(key, 0 if key == "min_travel" else None)
        if type(value) not in (int, float) or not math.isfinite(value) or value < 0:
            raise ValueError(f"Valor inválido em {name} • {key}.")
    if case["min_3d_ratio"] > 1:
        raise ValueError("A proporção 3D deve ficar entre zero e um.")
    allowed = case.get("allowed_fallbacks")
    if not isinstance(allowed, dict) or any(type(n) is not int or n < 0 for n in allowed.values()):
        raise ValueError(f"Defina limites explícitos de fallback para {name}.")
    fields = case.get("expect_fields", {})
    if not isinstance(fields, dict) or not all(isinstance(seq, list) and seq for seq in fields.values()):
        raise ValueError(f"Sequência de eventos inválida em {name}.")
    if "rooms" in case and (not isinstance(case["rooms"], list) or not case["rooms"]
                            or not all(type(room) is int and room > 0 for room in case["rooms"])):
        raise ValueError(f"Salas inválidas em {name}.")
    repeat, inputs = case.get("repeat", 1), case.get("inputs", "")
    if type(repeat) is not int or not 1 <= repeat <= 1200 or not isinstance(inputs, str):
        raise ValueError(f"Sequência de controle inválida em {name}.")
    return Take(LaunchOptions(scene=case["scene"]), case["frames"], case["step"],
                ",".join([inputs] * repeat), telemetry=True)


class Verifier:
    def __init__(self, project, progress=print):
        self.project = project
        self.progress = progress

    def suite(self):
        pack = self.project.game.pack
        if not pack or not (pack.root / "tests/scenarios.json").is_file():
            raise ValueError("O pack não tem testes em tests/scenarios.json.")
        config = read_json(pack.root / "tests/scenarios.json")
        cases = config.get("scenarios") if isinstance(config, dict) else None
        if not isinstance(cases, list) or not cases or config.get("format") != 1:
            raise ValueError("Arquivo de cenários inválido ou vazio.")
        seen = set()
        for case in cases:
            if not isinstance(case, dict):
                raise ValueError("Cenário inválido.")
            take = scenario_take(case)
            if case["id"] in seen or case["scene"] not in self.project.scenes:
                raise ValueError(f"Cena inexistente ou ID repetido em {case['id']}.")
            seen.add(case["id"])
            yield case, take

    def run(self, trial=True):
        suite = list(self.suite())
        candidate = self.project.variant(trial)
        version = candidate.name
        self.progress(f"Regressão · {self.project.game.id} · {version}")
        folder = self.project.audits / f"{timestamp()}-verify"
        folder.mkdir(parents=True)
        results = []
        runner = Capture(self.project, self.progress)
        fingerprint = candidate.fingerprint(self.project.game.pack)
        binary = digest(candidate.renderer)
        for case, take in suite:
            self.progress(case["title"])
            dest = folder / case["id"]
            dest.mkdir()
            row = dict(id=case["id"], title=case["title"], scene=case["scene"], limits=case, errors=[])
            try:
                with runner.temporary(take, version if trial else False) as rec:
                    if rec.data["assets_sha256"] != fingerprint or rec.data["renderer_sha256"] != binary:
                        raise ValueError("A versão mudou durante os testes.")
                    report = TelemetryReport.read(rec.folder)
                    row.update(evaluate(case, rec, report))
                    contact_sheet(rec)
                    for name in ("telemetry.jsonl", "overview.png"):
                        shutil.copyfile(rec.folder / name, dest / name)
                    write_timeline(dest / "timeline.csv", rec.frames)
                    (dest / "telemetry.txt").write_text(report.text() + "\n", encoding="utf-8")
                    for log in rec.folder.glob("*.log"):
                        if log.stat().st_size:
                            shutil.copyfile(log, dest / log.name)
                            row["errors"].append(f"Diagnóstico do renderizador em {log.name}.")
            except (ValueError, OSError, RuntimeError, struct.error, subprocess.TimeoutExpired) as error:
                row["errors"].append(str(error))
            results.append(row)
            self.progress(("Falha · " + " ".join(row["errors"])) if row["errors"] else
                          f"OK · {row['ratio']:.2%} em 3D · {row['median_ms']} ms")
        result = Result(folder, results)
        write_json(folder / "verify.json", dict(format=1, pack=self.project.game.id, variant=version,
                                                renderer_sha256=binary, assets_sha256=fingerprint,
                                                passed=result.passed, scenarios=results))
        (folder / "index.html").write_text(page(result, version), encoding="utf-8")
        return result


def page(result, version):
    cards = []
    for row in result.rows:
        key = row["id"]
        ok = not row["errors"]
        body = "".join(f"<p>{escape(message)}</p>" for message in row["errors"])
        if "ratio" in row:
            body += (f"<p>{row['ratio']:.2%} em 3D · {row['median_ms']} ms de mediana · "
                     f"{row['gaps']} interrupções · {row['turns']} inversões</p>"
                     f"<p>Salas {' → '.join(map(str, row['rooms']))} · {row['frames']} quadros · "
                     f"{escape(str(row['fallbacks'])) if row['fallbacks'] else 'sem fallback'}</p>"
                     f'<a href="{key}/overview.png">Amostras</a> <a href="{key}/timeline.csv">Linha do tempo</a> '
                     f'<a href="{key}/telemetry.txt">Resumo</a> <a href="{key}/telemetry.jsonl">JSONL</a>')
        cards.append(f'<section class="{"ok" if ok else "error"}"><h2>{"OK" if ok else "Falha"} · '
                     f'{escape(row["title"])}</h2>{body}</section>')
    return f"""<!doctype html><html lang="pt-BR"><meta charset="utf-8">
<title>Regressão · Mesen3D</title><style>
body{{background:#101721;color:#ecf3fb;max-width:880px;margin:4rem auto;padding:0 4%;font:17px/1.5 system-ui}}
section{{background:#1a2534;border-left:4px solid #7fdfc3;padding:1rem 1.5rem;margin:1rem 0}}
h2{{font-size:1.15rem;margin:0}}a{{color:#8edaff;margin-right:1em}}.error{{border-color:#ff7d84}}
</style><h1>{result.description}</h1>Versão {escape(version)} ·
<a href="verify.json">Metas e resultados</a>{''.join(cards)}</html>"""
