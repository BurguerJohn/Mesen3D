"""Use a dummy cartridge and a private build root, never the user's library."""
from contextlib import redirect_stdout
import io
import os
from pathlib import Path
import shutil
import sys
from tempfile import TemporaryDirectory
import unittest

from launcher.app import ROOT, launch, parser as launch_parser
from launcher.catalog import Library, digest
from tools.studio.__main__ import execute, parser
from tools.studio.project import Builder, Project, run
from tools.studio.scaffold import PackGenerator


class NewPackTests(unittest.TestCase):
    def setUp(self):
        temp = TemporaryDirectory(prefix="mesen3d-")
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.rom = self.root / "roms/Test Cartridge.sfc"
        self.rom.parent.mkdir()
        self.rom.write_bytes(bytes(range(256))*128)
        self.generator = PackGenerator(self.root, lambda _: None)

    def test_invalid_ids_and_duplicate_rom(self):
        for key in ("", "..", "studio", "../escape", "demo:1", "bad/id", "TEST"):
            with self.subTest(identifier=key), self.assertRaises(ValueError):
                self.generator.create(self.rom, key)
        folder = self.root / "packs/demo"
        self.generator._write(folder, "demo", "Demo", digest(self.rom))
        with self.assertRaisesRegex(ValueError, "SHA-256"):
            self.generator.create(self.rom, "cloned")
        self.rom.write_bytes(b"another")
        with self.assertRaisesRegex(ValueError, "em uso"):
            self.generator.create(self.rom, "demo")
        self.assertFalse((folder.parent / "cloned").exists())

    @unittest.skipUnless(os.name == "nt", "MSVC e ABI Win64")
    def test_cli_real_dll_validate_library_and_doctor(self):
        for path in ("tools/compiler.cmd", "engine/Core/SNES/PackFrame.h", "launcher/defaults.json"):
            (self.root / path).parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(ROOT / path, self.root / path)
        shutil.copytree(ROOT / "sdk/include", self.root / "sdk/include")
        player = self.root / "player"
        player.mkdir()
        for name in ("Mesen.exe", "MesenCore.dll", "Mesen.dll"):
            (player / name).write_bytes(b"placeholder")
        log = io.StringIO()
        with redirect_stdout(log):
            args = parser().parse_args(["new-pack", "--rom", str(self.rom), "--id", "example-us"])
            self.assertEqual(execute(self.root, args), 0)
            self.assertEqual(launch(self.root, launch_parser().parse_args(["--list"])), 0)
            self.assertEqual(execute(self.root, parser().parse_args(["doctor"])), 0)
        self.assertIn("[example-us]", log.getvalue())
        game = Library(self.root).select(pack_id="example-us")
        self.assertEqual(game.pack.sha256, digest(self.rom))
        self.assertTrue(game.enhanced)
        project = Project(self.root, game)
        project.validate(project.variant())
        self.assertEqual(project.variant().renderer.read_bytes()[:2], b"MZ")
        self.assertFalse(list(game.pack.root.rglob("*.sfc")))
        self.assertIn("OK", run([sys.executable, "tools/validate.py"], game.pack.root))
        trial = Builder(project, lambda _: None).build()
        self.assertTrue(trial.renderer.is_file())
        self.assertIn("OK", run([sys.executable, game.pack.root / "tools/validate.py", trial.renderer],
                                game.pack.root))
