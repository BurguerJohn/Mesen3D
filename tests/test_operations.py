"""Studio workflows against a disposable game library, never real work files."""
import io
import sys
from contextlib import redirect_stdout
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

from launcher.catalog import Library, digest
from tools.studio.__main__ import execute, parser
from tools.studio.controller import StudioController
from tools.studio.project import Builder, Project, write_json
from tools.studio.release import Installer, find_project, untracked
from tools.studio.storage import Workspace


class LocalProject(unittest.TestCase):
    def setUp(self):
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.rom = self.file("roms/demo.sfc")
        self.file("launcher/defaults.json", b"{}")
        self.file("work/demo/demos/states/start.mss")
        for name in ["Mesen.exe", "MesenCore.dll", "Mesen.dll"]:
            self.file("player/" + name)
        self.dll = self.file("player/renderers/demo/renderer.dll")
        self.asset = self.file("packs/demo/assets/demo.bin")
        self.validator = self.file("packs/demo/tools/validate.py", b"from pathlib import Path\n"
                                   b"assert Path('assets/demo.bin').read_bytes() == b'new'\n")
        write_json(self.root / "packs/demo/pack.json",
                   dict(title="Teste", sha256=digest(self.rom), renderer="plugin", assets=["demo.bin"]))
        self.project = Project(self.root, Library(self.root).select())
        self.install = Installer(self.project, lambda _: None)

    def file(self, name, data=b"old"):
        path = self.root / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)
        return path

    def build(self):
        self.file("stage/renderer.dll", b"candidate")
        self.file("stage/assets/demo.bin", b"new")
        self.file("stage/assets/dev.cso", b"dev")
        return Builder(self.project).accept(self.root / "stage", None, "")


class Promotions(LocalProject):
    def test_old_study_reopens_exact_assets_across_promotion(self):
        from types import SimpleNamespace
        from tools.studio.study import Study
        self.file("packs/demo/blender/frame_scene.py")
        installed = self.project.variant()
        rec = SimpleNamespace(data=dict(variant="installed", sha256=self.project.game.sha256,
                              renderer_sha256=digest(installed.renderer),
                              assets_sha256=installed.fingerprint(self.project.game.pack)))
        study = Study(self.project, rec)
        self.assertEqual(study._source().name, "installed")
        backup = self.install.install(self.build().name)
        self.assertEqual(study._source().assets, backup)
        (backup / "assets/demo.bin").write_bytes(b"broken")
        with self.assertRaisesRegex(ValueError, "nova captura"):
            study._source()

    def test_cli_reversible_promotion_and_undeclared_assets(self):
        trial = self.build()
        with redirect_stdout(io.StringIO()):
            self.assertEqual(execute(self.root, parser().parse_args(["promote", trial.name])), 0)
            self.assertEqual((self.dll.read_bytes(), self.asset.read_bytes()), (b"candidate", b"new"))
            self.assertFalse(self.asset.with_name("dev.cso").exists())
            previous = next(self.install.history())
            self.assertEqual(execute(self.root, parser().parse_args(["rollback", previous])), 0)
        self.assertEqual((self.dll.read_bytes(), self.asset.read_bytes()), (b"old", b"old"))
        self.assertEqual(len(list(self.install.history())), 2)

    def test_invalid_or_tampered_candidates_never_installed(self):
        trial = self.build()
        self.validator.write_text("raise ValueError('stop')", encoding="utf-8")
        with self.assertRaises(RuntimeError):
            self.install.install(trial.name)
        for path in (trial.renderer, trial.assets / "assets/demo.bin"):
            original = path.read_bytes()
            path.write_bytes(b"tampered")
            with self.assertRaises(ValueError):
                self.install.install(trial.name)
            path.write_bytes(original)
        self.assertEqual((self.asset.read_bytes(), self.dll.read_bytes()), (b"old", b"old"))
        self.assertFalse(list(self.install.history()))
        with self.assertRaises(ValueError):
            find_project(self.root, "../outside")

    def test_locked_dll_restores_earlier_file(self):
        trial = self.build()
        replace = self.install._replace

        def fail(path, *args):
            if path == self.dll:
                raise PermissionError("locked")
            replace(path, *args)
        with patch.object(self.install, "_replace", side_effect=fail), self.assertRaises(PermissionError):
            self.install.install(trial.name)
        self.assertEqual(self.asset.read_bytes(), b"old")
        self.assertEqual(self.dll.read_bytes(), b"old")
        self.assertTrue(list(self.install.history()))

    def test_git_diagnostics(self):
        self.assertEqual(untracked(self.project.game.pack, set()), ["pack.json", "assets/demo.bin"])
        self.assertEqual(untracked(self.project.game.pack, {"packs/demo/pack.json"}), ["assets/demo.bin"])

    def test_git_warning_also_covers_packs_without_local_rom(self):
        manifest = self.file("packs/extra/pack.json")
        write_json(manifest, dict(title="Extra", sha256="a" * 64, renderer="plugin",
                                  assets=["untracked.mesh"], victory="film.mp4"))
        self.rom.unlink()
        tracked = {"packs/demo/pack.json", "packs/demo/assets/demo.bin", "packs/extra/pack.json"}
        for cmd, expected in ((["doctor"], True), (["doctor", "--pack", "demo"], False)):
            log = io.StringIO()
            with self.subTest(command=cmd), redirect_stdout(log), \
                    patch("tools.studio.release.tracked_files", return_value=tracked):
                with self.assertRaisesRegex(ValueError, "Nenhum cartucho"):
                    execute(self.root, parser().parse_args(cmd))
                self.assertEqual("extra" in log.getvalue(), expected)
                self.assertEqual("assets/untracked.mesh, videos/film.mp4" in log.getvalue(), expected)


class Cleaning(LocalProject):
    def test_loose_trees_and_phase_sources_stay_protected(self):
        stray = self.file("work/clean/takes/recording")
        self.file("work/clean/engine/debug.dll")
        self.file("work/clean/studio/builds/a/test")
        phase = "work/studio/phase-20261216-1304/"
        log = self.file(phase + "test.log")
        source = self.file(phase + "study/assets/sculpt.blend")
        backup = self.file(phase + "baseline/renderer.dll")
        rows = Workspace(self.root).scan()
        self.assertFalse({"engine", "takes", "studio/builds"} & {r.category for r in rows})
        self.assertEqual([r.path for r in rows if not r.protected], [log])
        self.assertEqual([r.category for r in Workspace(self.root, "demo").scan()], ["demos"])
        Workspace(self.root).clean(["studio/phases", "takes"], apply=True, progress=lambda _: None)
        self.assertFalse(log.exists())
        self.assertTrue(all(p.exists() for p in (source, backup, stray)))

    def test_never_implicitly_removes_and_preserves_study_pair_and_build(self):
        trial = self.build()
        first = self.file("work/demo/studio/captures/first/source.png")
        study = self.file("work/demo/studio/captures/second/nested/model.BLEND")
        write_json(study.parents[1] / "report.json", {"variant": trial.name})
        write_json(study.parents[1] / "comparison.json", {"before": "first"})
        obsolete = self.file("work/demo/studio/captures/old/frame.png")
        take = self.file("work/demo/takes/test.raw")
        workspace = Workspace(self.root)
        with redirect_stdout(io.StringIO()):
            self.assertEqual(execute(self.root, parser().parse_args(["clean"])), 0)
            workspace.clean(["studio/captures"])
            self.assertTrue(obsolete.exists())
            for categories in ([], ["../"], ["studio/backups"], ["demos"]):
                with self.assertRaises(ValueError):
                    workspace.clean(categories, apply=True)
            workspace.clean(["studio/captures", "studio/builds"], apply=True)
        self.assertFalse(obsolete.exists())
        self.assertTrue(all(p.is_file() for p in (first, study, take, trial.renderer)))

    def test_dry_run_cannot_be_combined_with_apply(self):
        with patch("sys.stderr", io.StringIO()), self.assertRaises(SystemExit):
            parser().parse_args(["clean", "--dry-run", "--apply", "--category", "legacy"])


@unittest.skipUnless(sys.platform == "win32", "Geometria do Estúdio no Windows")
class DesktopLayout(LocalProject):
    def test_minimum_window_exposes_install_and_production_controls(self):
        import tkinter as tk
        from tools.studio.desktop import Studio
        from tools.studio.production import ProductionDialog

        trial = self.build()
        (self.root / "work/demo/demos/states/start.mss").unlink()
        self.file("packs/demo/blender/rig.json", b'{"models":{"Cube":{}}}')
        window = tk.Tk()
        self.addCleanup(window.destroy)
        window.withdraw()
        window.attributes("-alpha", 0)
        window.overrideredirect(True)
        ui = Studio(window, self.root)
        width, height = window.minsize()
        window.geometry(f"{width}x{height}+0+0")
        window.deiconify()
        self.assertEqual(ui.install_button.cget("state"), "disabled")
        ui.version.current(1)
        ui.state_buttons()
        ui.status.set("Mensagem de diagnóstico " * 20)
        ui.session_log.pack(side="right", padx=12)
        # Process the Windows configure event before measuring real button sizes.
        window.update()
        self.assertEqual(ui.selected_trial(), trial.name)
        self.assertEqual(ui.install_button.cget("state"), "normal")
        self.assertEqual(ui.play_3d.cget("text"), "Testar 3D")
        for button in (ui.play_3d, ui.install_button, ui.undo_button, ui.session_log, ui.production_button):
            with self.subTest(button=button.cget("text")):
                self.assertGreaterEqual(button.winfo_width(), button.winfo_reqwidth())
                self.assertGreaterEqual(button.winfo_height(), button.winfo_reqheight())
        dialog = ProductionDialog(ui)
        dialog.attributes("-alpha", 0)
        self.assertEqual(dialog.picker.selected(), "Cube")
        self.assertEqual(dialog.ab.cget("state"), "normal")
        self.assertEqual(dialog.verify.cget("state"), "disabled")
        self.assertEqual(dialog.debug.get(), "Normal")
        self.assertEqual(dialog.telemetry.cget("state"), "normal")
        dialog.origin.current(1)
        dialog.update_scope()
        self.assertEqual(dialog.ab.cget("state"), "disabled")
        self.assertEqual(dialog.movie.cget("state"), "disabled")
        self.assertEqual(dialog.telemetry.cget("state"), "disabled")
        dialog.destroy()


class Controller(LocalProject):
    def test_choices_trials_and_capture_settings_are_tk_independent(self):
        trial = self.build()
        state = StudioController(self.root)
        self.assertEqual(state.reload(), 0)
        self.assertEqual(state.scene, "start")
        self.assertEqual(state.source.name, "start.mss")
        self.assertEqual(state.trial(1), trial.name)
        self.assertFalse(state.trial(0))
        with self.assertRaises(ValueError):
            state.choose("unknown")
        with self.assertRaises(ValueError):
            state.options("88")
        with self.assertRaises(ValueError):
            state.capture_job(state.options(), "invalid", "1", "", False)
        self.assertEqual(state.captures()[1], 0)
        self.rom.unlink()
        self.assertIsNone(state.reload())
        self.assertIsNone(state.project)

    def test_serial_jobs_propagate_status_error_and_result(self):
        state = StudioController(self.root)
        self.assertTrue(state.start(lambda status: (status("hello"), 5)[1]))
        self.assertFalse(state.start(lambda _: None))
        state.worker.join(2)
        self.assertEqual(state.event(), ("status", "hello"))
        self.assertEqual(state.event(), ("done", 5))
        self.assertTrue(state.start(lambda _: 1 / 0))
        state.worker.join(2)
        self.assertEqual(state.event()[0], "error")
        self.assertIsNone(state.worker)
