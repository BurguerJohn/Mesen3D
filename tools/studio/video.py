"""Stream RGB frames to a local H.264 encoder without keeping the movie in RAM."""
from contextlib import ExitStack
from importlib.util import find_spec
import os
from pathlib import Path
import shutil
import subprocess

from PIL import Image, ImageDraw

from launcher.runtime import LaunchOptions
from .emulator import Take
from .project import read_json, timestamp, write_json
from .recording import Capture, Recording
from .review import AQUA, BG, GOLD, LABELS, WHITE, Comparison, font, thumbnail

FPS = 60
SIZE = (1920, 900)
HIDDEN = getattr(subprocess, "CREATE_NO_WINDOW", 0)


def ffmpeg_executable():
    candidates = [os.environ.get("FFMPEG_EXE"), shutil.which("ffmpeg")]
    # An optional Python installation may already include an offline encoder.
    spec = find_spec("imageio_ffmpeg")
    if spec and spec.origin:
        binaries = Path(spec.origin).parent / "binaries"
        candidates.extend(sorted(binaries.glob("ffmpeg*")))
    for candidate in candidates:
        if not candidate or not Path(candidate).is_file():
            continue
        try:
            result = subprocess.run([str(candidate), "-version"], stdout=subprocess.PIPE,
                                    stderr=subprocess.STDOUT, timeout=5, creationflags=HIDDEN)
            if result.returncode == 0 and b"ffmpeg version" in result.stdout:
                return Path(candidate).resolve()
        except (OSError, subprocess.TimeoutExpired):
            continue
    raise ValueError("ffmpeg indisponível. Defina FFMPEG_EXE, adicione ffmpeg ao PATH ou instale imageio-ffmpeg.")


def encode(executable, folder, frames, size, count, name, progress=print):
    width, height = size
    output = folder / f"{name}.mp4"
    partial = folder / f"{name}.partial.mp4"
    log = folder / "ffmpeg.log"
    cmd = [str(executable), "-hide_banner", "-loglevel", "error", "-nostdin", "-n",
           "-f", "rawvideo", "-pixel_format", "rgb24", "-video_size", f"{width}x{height}",
           "-framerate", str(FPS), "-i", "pipe:0", "-an", "-c:v", "libx264",
           "-preset", "veryfast", "-threads", "4", "-crf", "16", "-pix_fmt", "yuv420p",
           "-movflags", "+faststart", str(partial)]
    if output.exists() or partial.exists():
        raise ValueError("Já existe um vídeo com esse nome nesta pasta.")
    sent = 0
    with log.open("wb") as errors:
        proc = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.DEVNULL,
                                stderr=errors, creationflags=HIDDEN)
        try:
            with proc.stdin:
                for image in frames:
                    if image.size != size or sent >= count:
                        raise ValueError("Dimensão ou quantidade de quadros inesperada.")
                    proc.stdin.write(image.convert("RGB").tobytes())
                    sent += 1
                    if sent == 1 or sent % FPS == 0 or sent == count:
                        progress(f"ffmpeg · {sent}/{count} quadros")
            proc.wait(timeout=120)
        except BrokenPipeError:
            proc.wait(timeout=10)
        finally:
            if proc.poll() is None:
                proc.kill()
                proc.wait()
    if proc.returncode or sent != count or not partial.is_file() or partial.stat().st_size < 512:
        reason = log.read_text(encoding="utf-8", errors="replace")[-1200:]
        raise RuntimeError(f"Falha no ffmpeg ({sent}/{count} quadros). {reason}")
    partial.rename(output)
    return output


class Layout:
    def __init__(self, after, before=None):
        self.after, self.before = after, before
        if before:
            Comparison(before, after)
        self.bold = font(25, True)
        self.regular = font(21)
        self.template = Image.new("RGB", SIZE, BG)
        text = ImageDraw.Draw(self.template)
        text.text((48, 18), "ANTES" if before else "SNES", fill=GOLD, font=self.bold)
        text.text((976, 18), "DEPOIS" if before else "MESEN 3D", fill=AQUA, font=self.bold)
        text.text((48, 857), f'{after.data["title"]}   /   {after.data["scene"]}', fill=WHITE, font=self.regular)
        text.rectangle((0, 894, SIZE[0], 899), fill="#273448")

    def frames(self):
        # Older captures can have stride > 1. Hold the nearest previous
        # image for its real duration. Never accelerate a sparse recording.
        sample = -1
        layer = self.template.copy()
        total = len(self.after.frames)
        for index, row in enumerate(self.after.frames):
            if sample < 0 or (row["saved"] and row["n"] != self.after.samples[sample]["n"]):
                sample += 1
                right = self.after.samples[sample]
                left = self.before.samples[sample] if self.before else right
                layer = self.template.copy()
                a = (self.before.image(left) if self.before else self.after.image(right, native=True))
                b = self.after.image(right)
                layer.paste(thumbnail(a, (896, 784)), (48, 62))
                layer.paste(thumbnail(b, (896, 784)), (976, 62))
                text = ImageDraw.Draw(layer)
                if self.before:
                    text.text((944, 21), LABELS[left["mode"]], anchor="ra", fill=WHITE, font=self.regular)
                text.text((1872, 21), LABELS[right["mode"]], anchor="ra", fill=WHITE, font=self.regular)
                text.text((1872, 857), f'#{right["n"]}   /   {FPS} fps', anchor="ra", fill=WHITE, font=self.regular)
            frame = layer.copy()
            ImageDraw.Draw(frame).rectangle((0, 894, int(SIZE[0]*(index+1)/total), 899), fill=AQUA)
            yield frame


class VideoExporter:
    def __init__(self, project, progress=print):
        self.project, self.progress = project, progress

    def export(self, after, before=None, *, encoder=None):
        encoder = encoder or ffmpeg_executable()
        if after.data["sha256"] != self.project.game.sha256:
            raise ValueError("O vídeo pertence a outro cartucho.")
        layout = Layout(after, before)
        folder = self.project.folder / "videos" / timestamp()
        folder.mkdir(parents=True)
        count = len(after.frames)
        if len(after.samples) != count:
            self.progress("Captura com intervalo. Cada imagem será mantida até a próxima amostra.")
        output = encode(encoder, folder, layout.frames(), SIZE, count, "comparison", self.progress)
        write_json(folder / "video.json", {
            "fps": FPS, "size": SIZE, "frames": count, "samples": len(after.samples),
            "scene": after.data["scene"], "pack": self.project.game.id, "inputs": after.data["inputs"],
            "first": after.frames[0]["n"], "last": after.frames[-1]["n"],
            "after": after.data["variant"], "before": before.data["variant"] if before else "snes",
            "source_sha256": after.data.get("source_sha256"), "stride": after.data["stride"],
        })
        return output

    def record(self, options: LaunchOptions, frames, inputs="", *, trial=False, ab=False):
        encoder = ffmpeg_executable()
        take = Take(options, frames, 1, inputs, video=True)
        runner = Capture(self.project, self.progress)
        with ExitStack() as stack:
            before = None
            if ab:
                trial = self.project.variant(trial or True).name
                self.progress("A · versão instalada")
                before = stack.enter_context(runner.temporary(take, False))
                self.progress("B · versão de teste")
            after = stack.enter_context(runner.temporary(take, trial))
            return self.export(after, before, encoder=encoder)


def previous(after):
    """Reuse an A/B result only when its sibling name and captures match."""
    meta = read_json(after.folder / "comparison.json")
    name = meta.get("before")
    if (not isinstance(name, str) or not name or Path(name).name != name or name in (".", "..")
            or meta.get("after") != after.folder.name):
        raise ValueError("A pasta não contém uma comparação válida. Indique --before e --after.")
    folder = after.folder.parent / name
    if folder.resolve().parent != after.folder.resolve().parent:
        raise ValueError("A comparação aponta para fora da pasta de capturas.")
    return Recording(folder)
