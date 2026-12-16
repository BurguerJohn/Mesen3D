"""Stream the developer's JSONL journal without loading any ROM or DLL."""
from collections import Counter
from dataclasses import dataclass, field
import json
import math
from pathlib import Path

METRICS = ("pose_ms", "scene_ms", "gpu_ms", "readback_ms", "render_ms",
           "active_joints", "draw_calls", "triangles")


def _number(value):
    return type(value) in (int, float) and math.isfinite(value) and value >= 0


@dataclass
class TelemetryReport:
    sessions: list = field(default_factory=list)
    fallbacks: Counter = field(default_factory=Counter)
    fallback_frames: Counter = field(default_factory=Counter)
    examples: dict = field(default_factory=dict)
    discoveries: dict = field(default_factory=dict)
    anomalies: list = field(default_factory=list)
    activities: list = field(default_factory=list)
    frames: int = 0
    totals: Counter = field(default_factory=Counter)
    weights: Counter = field(default_factory=Counter)
    worst_p95: float = 0
    _open: set = field(default_factory=set)

    @classmethod
    def read(cls, source):
        path = Path(source)
        if path.is_dir():
            path /= "telemetry.jsonl"
        if not path.is_file():
            raise ValueError("Telemetria ausente. Use capture --telemetry com uma DLL compatível.")
        report = cls()
        with path.open("rb") as stream:
            for index, line in enumerate(stream, 1):
                if not line.strip():
                    continue
                try:
                    row = json.loads(line)
                    if not isinstance(row, dict) or not isinstance(row.get("event"), str):
                        raise ValueError("evento inválido")
                    report.add(row)
                except (KeyError, ValueError, TypeError, OverflowError) as error:
                    report.anomalies.append(f"Linha {index} inválida • {error}")
        if not report.sessions:
            report.anomalies.append("Início da sessão ausente.")
        for session, event in sorted(report._open):
            report.anomalies.append(f"{event} sem encerramento na sessão {session}.")
        return report

    def add(self, row):
        event = row["event"]
        if event == "session_start":
            if not isinstance(row.get("pack"), str) or not row["pack"]:
                raise ValueError("pack ausente")
            if not isinstance(row.get("asset_sha256", ""), str):
                raise ValueError("identificação de assets inválida")
            if not isinstance(row.get("flags", {}), dict):
                raise ValueError("opções de sessão inválidas")
            self.sessions.append(row)
        elif event in ("fallback", "fallback_summary"):
            reason = row.get("reason")
            if not isinstance(reason, str) or not reason:
                raise ValueError("motivo ausente")
            if event == "fallback":
                self.fallbacks[reason] += 1
                self.fallback_frames[reason] += 1
                self.examples.setdefault(reason, row)
            else:
                # The leading event already contributed the first frame.
                if type(row.get("frames")) is not int or row["frames"] <= 0:
                    raise ValueError("duração inválida")
                if not self.fallbacks[reason]:
                    raise ValueError("resumo de fallback sem evento inicial")
                self.fallback_frames[reason] += row["frames"] - 1
        elif event == "discovery":
            key = (row["kind"], row["value"])
            if not isinstance(key[0], str) or type(key[1]) is not int:
                raise ValueError("identificador inválido")
            self.discoveries.setdefault(key, row)
        elif event == "perf":
            count = row["samples"]
            gpu_count = row.get("gpu_samples", count)
            if (type(count) is not int or not 1 <= count <= 1_000_000 or type(gpu_count) is not int
                    or not 0 <= gpu_count <= count):
                raise ValueError("quantidade de amostras inválida")
            metrics = {}
            for key in METRICS:
                weight = gpu_count if key == "gpu_ms" else count
                if weight:
                    if not _number(row.get(key)):
                        raise ValueError(f"métrica inválida • {key}")
                    metrics[key] = weight
            for key, weight in metrics.items():
                self.totals[key] += row[key] * weight
                self.weights[key] += weight
            self.frames += count
            if _number(row.get("p95_ms")):
                self.worst_p95 = max(self.worst_p95, row["p95_ms"])
        elif event in ("reload", "cutscene"):
            phase = row["phase"]
            if (phase not in ("start", "playing", "end") or not _number(row.get("duration_ms", 0))
                    or any(key in row and not _number(row[key]) for key in ("position_ms", "expected_ms"))):
                raise ValueError("fase ou duração inválida")
            key = (str(row.get("session", "")), event)
            if phase == "start":
                if key in self._open:
                    self.anomalies.append(f"{event} reiniciada antes de terminar.")
                self._open.add(key)
            if phase == "end":
                self._open.discard(key)
                reason = row.get("reason", "")
                duration = row.get("duration_ms", 0)
                expected = row.get("expected_ms")
                elapsed = row.get("position_ms", duration)
                early = (event == "cutscene" and _number(expected)
                         and elapsed < expected - 550 and reason not in ("Escape", "WindowClosed"))
                if early or reason not in ("Applied", "Completed", "Escape", "WindowClosed"):
                    self.anomalies.append(f"{event} • {reason} em {duration:.0f} ms")
            self.activities.append(row)
        else:
            self.anomalies.append(f"Evento desconhecido • {event}")
        if row.get("error"):
            self.anomalies.append(f"{event} • {row['error']}")

    @property
    def means(self):
        return {key: round(self.totals[key] / weight, 4)
                for key, weight in self.weights.items() if weight}

    def text(self):
        lines = [f"Telemetria · {len(self.sessions)} sessão(ões) · {self.frames} quadros 3D"]
        for session in self.sessions:
            fingerprint = session.get("asset_sha256", "")
            lines.append(f"{session['pack']} · {session.get('asset_version', '')} · {fingerprint[:12]}")
            flags = session.get("flags", {})
            if flags:
                lines.append("  " + " · ".join(f"{key}={value}" for key, value in sorted(flags.items())))
        lines.append(f"Fallbacks · {sum(self.fallbacks.values())} ocorrência(s)")
        for reason, count in self.fallbacks.most_common():
            row = self.examples[reason]
            lines.append(f"  {reason} × {count} · {self.fallback_frames[reason]} quadro(s) · "
                         f"primeiro #{row.get('frame')} · sala {row.get('room')} · mapa {row.get('map_id')} · "
                         f"equipe {row.get('party')} · {row.get('policy', 'native')}")
        lines.append(f"Descobertas · {len(self.discoveries)}")
        for (kind, value), item in self.discoveries.items():
            label = f"obj-{value:08x}" if kind == "pose_id" and value > 255 else value
            lines.append(f"  {kind} = {label} · #{item.get('frame')} · mapa {item.get('map_id')}")
        if self.frames:
            m = self.means
            gpu = f"{m['gpu_ms']:.3f} ms" if "gpu_ms" in m else "sem amostra válida"
            lines.append(f"Médias · poses {m['pose_ms']:.3f} ms · cena {m['scene_ms']:.3f} ms · "
                         f"GPU {gpu} · leitura {m['readback_ms']:.3f} ms · render {m['render_ms']:.3f} ms")
            lines.append(f"Por quadro · {m['active_joints']:.1f} juntas · {m['draw_calls']:.1f} chamadas · "
                         f"{m['triangles']:.0f} triângulos · pior P95 de janela {self.worst_p95:.3f} ms")
        for item in self.activities:
            if item["phase"] == "end":
                details = ""
                if "position_ms" in item:
                    details = f" · última posição {item['position_ms']:.0f} ms"
                if "expected_ms" in item:
                    details += f" · duração do arquivo {item['expected_ms']:.0f} ms"
                lines.append(f"{item['event']} · {item.get('reason')} · {item.get('duration_ms', 0):.0f} ms{details}")
        lines.append(f"Anomalias · {len(self.anomalies)}")
        lines.extend("  " + reason for reason in self.anomalies)
        return "\n".join(lines)
