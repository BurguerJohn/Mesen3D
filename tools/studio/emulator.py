"""Bounded test runs using Mesen's own Lua input driver and installed video pipeline."""
import os
import re
import shutil
import subprocess
from dataclasses import dataclass
from pathlib import Path

from launcher.runtime import LaunchOptions
from .project import Project, run

BUTTONS = frozenset("a b x y l r start select up down left right".split())
MAX_FRAMES = 1200
MAX_SAMPLES = 60
DEBUG_VIEWS = ("anchors", "joints", "normals", "depth", "wireframe")


def controls(sequence, frames):
    """Parse 'right:30,right+b:12,-:5,left'. Only button names enter Lua."""
    if not sequence.strip():
        return []
    steps = []
    end = 0
    for block in sequence.lower().split(","):
        keys, colon, length = block.strip().partition(":")
        pressed = [] if keys == "-" else [part.strip() for part in keys.split("+")]
        if not set(pressed) <= BUTTONS:
            raise ValueError(f"Botões inválidos em '{block}'. Exemplo: right:30,right+b:12,-:5")
        if colon and not re.fullmatch("[1-9][0-9]{0,3}", length.strip()):
            raise ValueError(f"Duração inválida em '{block}'. Use a quantidade de quadros.")
        end += int(length) if colon else frames - end
        if end > frames or (steps and end <= steps[-1][0]):
            raise ValueError("A sequência excede o número de quadros.")
        steps.append((end, sorted(set(pressed))))
    return steps


@dataclass(frozen=True)
class Take:
    options: LaunchOptions
    frames: int = 90
    stride: int = 6
    inputs: str = ""
    wram: bool = False
    video: bool = False
    verify: bool = False
    debug_view: str = ""
    telemetry: bool = False

    def __post_init__(self):
        if self.debug_view and self.debug_view not in DEBUG_VIEWS:
            raise ValueError("Modo de depuração inválido.")
        if self.options.original and (self.debug_view or self.telemetry):
            raise ValueError("A depuração e a telemetria exigem uma versão 3D.")
        if not 1 <= self.frames <= MAX_FRAMES or not 1 <= self.stride <= self.frames:
            raise ValueError(f"Use 1 a {MAX_FRAMES} quadros e um intervalo entre 1 e o total.")
        if self.video and self.stride != 1:
            raise ValueError("Gravação de vídeo exige intervalo 1.")
        if not self.video and self.frames > self.stride * MAX_SAMPLES:
            minimum = (self.frames + MAX_SAMPLES - 1) // MAX_SAMPLES
            raise ValueError(f"Use intervalo de pelo menos {minimum} para salvar até {MAX_SAMPLES} imagens.")
        controls(self.inputs, self.frames)

    def script(self, replay=False):
        if replay and self.inputs:
            raise ValueError("O replay já contém os comandos do controle.")
        lines = ["local n = 0", "emu.addEventCallback(function()", "  n = n + 1",
                 f"  if n > {self.frames} then emu.stop(0) return end"]
        if not replay:
            lines.append("  local buttons = {}")
            for index, (end, keys) in enumerate(controls(self.inputs, self.frames)):
                keyword = "elseif" if index else "if"
                buttons = ", ".join(k + "=true" for k in keys)
                lines.append(f"  {keyword} n <= {end} then buttons = {{{buttons}}}")
            if self.inputs.strip():
                lines.append("  end")
            lines.append("  emu.setInput(buttons, 0)")
        lines.append("end, emu.eventType.inputPolled)")
        return "\n".join(lines) + "\n"


class Console:
    """Temporary player copy. User saves, custom scripts and settings stay outside."""

    def __init__(self, project: Project, folder: Path, progress=print):
        self.project = project
        self.folder = folder
        self.progress = progress

    def _prepare(self, variant, env):
        self.folder.mkdir(parents=True, exist_ok=True)
        player = self.project.player.folder
        for name in ("Mesen.exe", "Mesen.deps.json", "Mesen.runtimeconfig.json", "*.dll"):
            for source in player.glob(name):
                # The runtime only reads its binaries. Hard links spare a
                # 150 MB copy per take. All mutable files are created below.
                try:
                    os.link(source, self.folder / source.name)
                except OSError:
                    shutil.copyfile(source, self.folder / source.name)
        shutil.copyfile(self.project.root / "launcher/defaults.json", self.folder / "settings.json")
        data = self.folder / "data"
        for name in ("Saves", "SaveStates"):
            (data / name).mkdir(parents=True)
        env["M3D_DATA"] = str(data)
        if variant:
            hooks = self.folder / "renderers" / "studio"
            hooks.mkdir(parents=True)
            shutil.copyfile(self.project.monitor(self.progress), hooks / "renderer.dll")
            shutil.copyfile(variant.renderer, hooks / "target.dll")
            env["M3D_RENDERER"] = "studio"

    def record(self, take, variant):
        if take.options.original:
            variant = None
        env = self.project.validate(variant, take.options)
        if "M3D_START_STATE" in env:
            # A failed state load can otherwise look like a normal ROM boot.
            with Path(env["M3D_START_STATE"]).open("rb") as state:
                if state.read(3) != b"MSS":
                    raise ValueError("Estado sem assinatura MSS. Confira o arquivo do Mesen.")
        script = take.script("M3D_MOVIE" in env)
        # Use relative ASCII paths for the PPU's narrow file streams. Lua and
        # all Windows paths for Mesen and the pack use the Unicode APIs.
        env.update(DOTNET_DISABLE_GUI_ERRORS="1", M3D_TRACE="objects.bin", M3D_FRAMES="native.bin", M3D_END="2147483647",
                   M3D_STEP="1", M3D_STUDIO_STRIDE=str(take.stride))
        if take.debug_view:
            if not variant or "M3D_DEBUG_VIEW".encode("utf-16-le") not in variant.renderer.read_bytes():
                raise ValueError("Esta DLL não oferece debug visual. Selecione um build compatível com --trial.")
            env["M3D_DEBUG_VIEW"] = take.debug_view
        if take.telemetry:
            if not variant:
                raise ValueError("A telemetria requer um pack 3D.")
            env.update(M3D_TELEMETRY="telemetry.jsonl", M3D_ASSET_SHA256=variant.fingerprint(self.project.game.pack))
        if take.wram:
            env["M3D_WRAM_TRACE"] = "wram.bin"
        if take.verify and take.stride > 1:
            env["M3D_STUDIO_VERIFY"] = "1"
        if take.verify:
            delay = self.project.settings.get("ab_settle_ms", 0)
            if type(delay) is not int or not 0 <= delay <= 2000:
                raise ValueError("ab_settle_ms deve estar entre 0 e 2000 ms.")
            if delay:
                env["M3D_STUDIO_SETTLE_MS"] = str(delay)
        for key in self.project.settings.get("clear_environment", []):
            if re.fullmatch("[A-Z]+_(AA|SCALE)", key):
                env.pop(key, None)
        self._prepare(variant, env)
        lua = self.folder / "input.lua"
        lua.write_text(script, encoding="ascii")
        self.progress(f"Mesen · {take.frames} quadros · {take.options.scene or 'ROM'}")
        run([self.folder / "Mesen.exe", "--testRunner", "--timeout=120", lua, self.project.game.path],
            self.folder, env=env, timeout=140, report=self.folder / "console.log")
        if variant and not (self.folder / "monitor.bin").exists():
            raise ValueError("O monitor não iniciou. Confira a DLL e as cinco funções do renderizador.")
        for name in ("objects.bin", "native.bin"):
            trace = self.folder / name
            if not trace.is_file() or not trace.stat().st_size:
                raise ValueError(f"Mesen não gravou {name}. Use o player Mesen3D compilado neste projeto.")

    def trial_environment(self, options, variant):
        env = self.project.validate(variant, options)
        # Forward only explicit developer switches in an isolated test session.
        if os.environ.get("M3D_TELEMETRY"):
            env.update(M3D_TELEMETRY=str(Path(os.environ["M3D_TELEMETRY"]).resolve()),
                       M3D_ASSET_SHA256=variant.fingerprint(self.project.game.pack))
        if os.environ.get("M3D_DEBUG_VIEW") in DEBUG_VIEWS:
            env["M3D_DEBUG_VIEW"] = os.environ["M3D_DEBUG_VIEW"]
        self._prepare(None, env)
        folder = self.folder / "renderers" / self.project.game.id
        folder.mkdir(parents=True)
        shutil.copyfile(variant.renderer, folder / "renderer.dll")
        env["M3D_DATA"] = str(self.project.folder / "test-saves")
        for sub in ("Saves", "SaveStates"):
            (Path(env["M3D_DATA"]) / sub).mkdir(parents=True, exist_ok=True)
        self.progress("Sessão de teste · saves separados em studio/test-saves.")
        return env

    def play_trial(self, options, trial=True):
        """Test interactively with the candidate DLL, including its film callbacks."""
        env = self.trial_environment(options, self.project.variant(trial or True))
        subprocess.run([self.folder / "Mesen.exe", self.project.game.path],
                       cwd=self.folder, env=env, check=True, timeout=40 if options.verify_video else None)
