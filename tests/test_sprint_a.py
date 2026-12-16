"""Chrono Trigger developer instrumentation. No ROM, save or installed DLL required."""
import contextlib
from copy import deepcopy
import io
import json
import os
from pathlib import Path
import runpy
import tempfile
from types import SimpleNamespace
import unittest
from unittest.mock import patch

from launcher.app import ROOT
from launcher.runtime import LaunchOptions
from tools.studio.__main__ import execute, parser
from tools.studio.controller import StudioController
from tools.studio.emulator import Console, DEBUG_VIEWS, Take
from tools.studio.project import read_json, run
from tools.studio.telemetry import METRICS, TelemetryReport
from tools.studio.verify import Result, Verifier, evaluate, page, scenario_take

PACK = ROOT / "packs/chrono-trigger-us"
SESSION = dict(event="session_start", session=4, pack=PACK.name, asset_version="v1", asset_sha256="test")


def perf(count=4, ms=2, **extra):
    row = {key: ms for key in METRICS}
    row.update(event="perf", samples=count, p95_ms=ms + 1)
    row.update(extra)
    return row


class Workspace(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.folder = Path(temp.name)
        self.log = self.folder / "telemetry.jsonl"

    def record(self, *rows):
        lines = [row if isinstance(row, str) else json.dumps(row) for row in rows]
        self.log.write_text("\n".join(lines) + "\n", encoding="utf-8")
        return TelemetryReport.read(self.folder)


class Journal(Workspace):
    def test_weighted_gpu_timing_and_discovery_from_folder_or_file(self):
        first = dict(event="discovery", kind="pose_id", value=0xDEA00123, frame=32, map_id=2)
        report = self.record(SESSION, first, dict(first, frame=34),
                             perf(4, 3, gpu_samples=0, gpu_ms=None), perf(1, 8))
        self.assertEqual(report.frames, 5)
        self.assertEqual(report.means["gpu_ms"], 8)
        self.assertEqual(report.means["pose_ms"], 4)
        self.assertEqual(report.worst_p95, 9)
        self.assertEqual(report.anomalies, [])
        self.assertEqual(len(report.discoveries), 1)
        self.assertIn("obj-dea00123 · #32", report.text())
        self.assertEqual(report.text(), TelemetryReport.read(self.log).text())

    def test_cutscene_outcomes_and_truncated_events(self):
        start = dict(event="cutscene", phase="start", session=4)
        end = dict(start, phase="end", expected_ms=13584, reason="Completed", duration_ms=14500,
                   position_ms=13400)
        self.assertFalse(self.record(SESSION, start, end).anomalies)
        self.assertFalse(self.record(SESSION, start, dict(end, reason="Escape", position_ms=222)).anomalies)
        short = self.record(SESSION, start, dict(end, reason="EarlyStop", duration_ms=5100, position_ms=4800))
        self.assertIn("EarlyStop em 5100 ms", short.text())
        self.assertTrue(self.record(SESSION, start, dict(end, position_ms=250)).anomalies)
        invalid = self.record(SESSION, start, "{", "[]", perf(0), perf(2, gpu_samples=3),
                              dict(end, position_ms="2s"), dict(SESSION, asset_sha256=None),
                              dict(event="fallback_summary", reason="UnknownMap", frames=6))
        self.assertGreaterEqual(len(invalid.anomalies), 8)
        self.assertIn("sem encerramento", invalid.text())
        self.assertIn("Linha 3 inválida", invalid.text())
        self.assertIn("Início da sessão ausente", self.record("").text())
        with self.assertRaisesRegex(ValueError, "ausente"):
            TelemetryReport.read(self.folder / "missing")

    def test_cli_and_production_summarize_without_loading_the_game(self):
        report = self.record(SESSION, perf())
        output = io.StringIO()
        with contextlib.redirect_stdout(output):
            code = execute(self.folder, parser().parse_args(["telemetry", str(self.folder)]))
        self.assertEqual(code, 0)
        self.assertEqual(output.getvalue().strip(), report.text())
        state = StudioController(self.folder)
        for args in [dict(telemetry_file=self.log),
                     dict(scope="capture", recording=SimpleNamespace(folder=self.folder))]:
            job = state.production_job("telemetry", LaunchOptions(), **args)
            self.assertEqual(job(print), report.text())

    def test_debug_commands_are_opt_in_and_require_a_compatible_renderer(self):
        cli = parser()
        self.assertFalse(Take(LaunchOptions()).debug_view)
        self.assertFalse(Take(LaunchOptions()).telemetry)
        for name in DEBUG_VIEWS:
            args = cli.parse_args(["capture", "--debug-view", name, "--telemetry"])
            self.assertEqual(args.debug_view, name)
            self.assertTrue(args.telemetry)
        for options in [dict(debug_view="unrecognized"), dict(debug_view="normals",
                        options=LaunchOptions(original=True)), dict(telemetry=True, options=LaunchOptions(original=True))]:
            with self.assertRaises(ValueError):
                Take(**dict({"options": LaunchOptions()}, **options))
        dll = self.folder / "test.dll"
        dll.write_bytes(b"old")
        console = Console(SimpleNamespace(validate=lambda *_: {}), self.folder)
        with self.assertRaisesRegex(ValueError, "debug visual"):
            console.record(Take(LaunchOptions(), debug_view="anchors"), SimpleNamespace(renderer=dll))

    def test_controller_pins_the_requested_build(self):
        state = StudioController(self.folder)
        with patch.object(Verifier, "run") as check:
            job = state.production_job("verify", LaunchOptions(), trial="candidate")
            job(print)
            check.assert_called_once_with("candidate")

    def test_monitor_settings_are_local_to_the_requested_capture(self):
        dll = self.folder / "target.dll"
        dll.write_bytes("M3D_DEBUG_VIEW".encode("utf-16-le"))
        game = SimpleNamespace(pack=PACK)
        project = SimpleNamespace(game=game, settings={"ab_settle_ms": 400}, validate=lambda *_: {})
        console = Console(project, self.folder)
        variant = SimpleNamespace(renderer=dll, fingerprint=lambda _: "hash")
        envs = []

        def intercept(_, env):
            envs.append(env)
            raise RuntimeError("stop before starting emulator")

        options = LaunchOptions()
        with patch.object(console, "_prepare", side_effect=intercept):
            for take in (Take(options, debug_view="joints", telemetry=True),
                         Take(options, verify=True), Take(options)):
                with self.assertRaisesRegex(RuntimeError, "before starting"):
                    console.record(take, variant)
            project.settings["ab_settle_ms"] = 2001
            with self.assertRaisesRegex(ValueError, "ab_settle_ms"):
                console.record(Take(options, verify=True), variant)
        dev, compared, standard = envs
        self.assertEqual(dev["M3D_TELEMETRY"], "telemetry.jsonl")
        self.assertEqual(dev["M3D_DEBUG_VIEW"], "joints")
        self.assertEqual(dev["M3D_ASSET_SHA256"], "hash")
        self.assertNotIn("M3D_STUDIO_SETTLE_MS", dev)
        self.assertEqual(compared["M3D_STUDIO_SETTLE_MS"], "400")
        for key in ("M3D_TELEMETRY", "M3D_DEBUG_VIEW", "M3D_STUDIO_SETTLE_MS", "M3D_STUDIO_VERIFY"):
            self.assertNotIn(key, standard)


class Regression(Workspace):
    def setUp(self):
        super().setUp()
        self.case = dict(id="stair", title="Sala < escada", scene="test", frames=4, step=1,
                         max_median_ms=4, min_3d_ratio=0.75, max_brief_gaps=0, max_brief_turns=0,
                         allowed_fallbacks={}, inputs="a:1,-:1", repeat=2, min_travel=4,
                         rooms=[1, 2], expect_fields={"HP": [76, 60]})
        self.rec = SimpleNamespace(
            data=dict(pack=PACK.name, assets_sha256="test"),
            summary=dict(counts={"3d": 4, "declined": 0, "native": 0}, median_ms=2,
                         brief_gaps=[], brief_turns=[]),
            frames=[dict(n=i, mode="3d", hero=dict(x=x, y=0), room=room, fields={"HP": hp})
                    for i, (x, room, hp) in enumerate([(1, 1, 76), (3, 1, 76), (90, 2, 76), (92, 2, 60)])])

    def test_measures_movement_room_sequence_combat_and_html(self):
        self.assertEqual(scenario_take(self.case).inputs, "a:1,-:1,a:1,-:1")
        row = evaluate(self.case, self.rec, self.record(SESSION, perf()))
        self.assertEqual(row["distance"], 4)
        self.assertFalse(row["errors"])
        result = Result(self.folder, [dict(row, id="stair", title=self.case["title"])])
        self.assertTrue(result.passed)
        self.assertIn("Sala &lt; escada", page(result, "test"))
        self.assertIn("stair/telemetry.jsonl", page(result, "test"))
        for key, value in (("rooms", [2, 1]), ("min_travel", 5), ("max_median_ms", 1.9),
                           ("expect_fields", {"HP": [60, 76]})):
            with self.subTest(key=key):
                row = evaluate(dict(self.case, **{key: value}), self.rec, self.record(SESSION, perf()))
                self.assertTrue(row["errors"])

    def test_no_silent_declines_or_incomplete_measurements(self):
        rec = self.rec
        rec.summary["counts"] = {"3d": 3, "native": 0, "declined": 1}
        rec.frames[0]["mode"] = "declined"
        case = dict(self.case, min_travel=2, allowed_fallbacks={"ScreenDark": 1})
        allowed = dict(event="fallback", reason="ScreenDark", frame=0)
        self.assertFalse(evaluate(case, rec, self.record(SESSION, allowed, perf(3)))["errors"])
        for rows in [(SESSION, perf()), (SESSION, allowed), (SESSION, allowed, perf(2)),
                     (dict(SESSION, asset_sha256="other"), allowed, perf()),
                     (SESSION, dict(allowed, reason="UnknownFormation"), perf()),
                     (SESSION, allowed, dict(allowed, event="fallback_summary", frames=2), perf())]:
            with self.subTest(rows=rows):
                self.assertTrue(evaluate(case, rec, self.record(*rows))["errors"])
        rec.summary.update(brief_gaps=[2], brief_turns=[3], median_ms=None)
        row = evaluate(dict(case, min_3d_ratio=1), rec, self.record(SESSION, allowed, perf()))
        self.assertEqual(len(row["errors"]), 4)

    def test_scenario_schema_and_real_manifest(self):
        pack = SimpleNamespace(root=PACK)
        project = SimpleNamespace(game=SimpleNamespace(pack=pack), scenes=read_json(PACK / "studio.json")["scenes"])
        cases = list(Verifier(project).suite())
        self.assertEqual({case["scene"] for case, _ in cases}, {"gato", "bedroom", "battle", "living-room", "square"})
        self.assertTrue(all(take.telemetry and take.inputs for _, take in cases))
        for key, value in (("id", "../danger"), ("frames", 0), ("step", 8), ("min_3d_ratio", 1.1),
                           ("max_median_ms", float("nan")), ("allowed_fallbacks", {"Bad": -2}),
                           ("max_brief_turns", -3), ("rooms", [True]), ("expect_fields", {"hp": []}),
                           ("repeat", 0), ("inputs", "not-a-button")):
            with self.subTest(key=key), self.assertRaises(ValueError):
                scenario_take(dict(self.case, **{key: value}))

    def test_verify_cli_pins_build_and_has_regression_exit_status(self):
        cli = parser()
        with patch("tools.studio.__main__.Library"), patch("tools.studio.__main__.Project"), \
                patch.object(Verifier, "run") as run_suite, contextlib.redirect_stdout(io.StringIO()):
            for options, expected, status in [([], True, 0), (["--trial", "candidate"], "candidate", 0),
                                               (["--installed"], False, 2)]:
                run_suite.return_value = Result(self.folder, [dict(errors=["test"] if status else [])])
                args = cli.parse_args(["verify", "--pack", PACK.name] + options)
                self.assertEqual(execute(self.folder, args), status)
                run_suite.assert_called_with(expected)


class NativeRuntime(Workspace):
    def test_registry_noncontiguous_room_and_invalid_references(self):
        generate = runpy.run_path(str(PACK / "tools/registry.py"))["generate"]
        assets = set(read_json(PACK / "pack.json")["assets"])
        source = read_json(PACK / "studio.json")
        config = deepcopy(source)
        config["rooms"][2]["id"] = 104
        config["page"]["rooms"][0] = 104
        self.assertIn('{104, 5, "square"', generate(config, assets))
        for field, value in (("id", 1), ("map", 2), ("hero_slot", 38), ("mesh", "missing"),
                             ("camera", [0]), ("effects", ["unknown"]), ("visitors", None)):
            with self.subTest(field=field), self.assertRaises(ValueError):
                config = deepcopy(source)
                config["rooms"][2][field] = value
                generate(config, assets)
        config = deepcopy(source)
        config["rooms"][0]["signature"] = config["rooms"][1]["signature"]
        with self.assertRaisesRegex(ValueError, "repetida"):
            generate(config, assets)

    @unittest.skipUnless(os.name == "nt", "D3D11 requer o SDK do Windows")
    def test_native_registry_party_structured_buffer_and_diagnostics(self):
        self.assertIn("12288 joints OK", run([PACK / "tests/runtime.cmd"], self.folder))
        journal = self.folder / "runtime.jsonl"
        report = TelemetryReport.read(journal)
        self.assertLess(len(journal.read_text(encoding="utf-8").splitlines()), 10)
        self.assertEqual(report.fallbacks, {"UnknownMap": 1, "AssetError": 1})
        self.assertEqual(report.fallback_frames["UnknownMap"], 240)
        self.assertEqual(report.examples["UnknownMap"]["party"], [0, 1, 128])
        self.assertEqual(list(report.discoveries), [("map_id", 809)])
        self.assertEqual(report.frames, 122)
        self.assertEqual(report.means["triangles"], 500000)
        self.assertIn('bad "mesh"\nnext line', report.text())
        self.assertNotIn("gpu_ms", report.means)
