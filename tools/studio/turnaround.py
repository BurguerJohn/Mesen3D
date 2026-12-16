"""Render an orbit using the same rest pose, mesh and colours as the editable study."""
from pathlib import Path

from PIL import Image, ImageDraw

from .asset_compiler import AssetCompiler
from .project import HERE, blender_executable, run, timestamp, write_json
from .review import AQUA, BG, WHITE, font
from .video import encode, ffmpeg_executable, FPS


def images(folder, count):
    for i in range(count):
        with Image.open(folder / f"{i:04d}.png") as image:
            yield image.convert("RGB")


def sheet(source, folder, actor, pack, frames):
    output = Image.new("RGB", (1720, 1020), BG)
    draw = ImageDraw.Draw(output)
    draw.text((34, 24), actor, fill=WHITE, font=font(34, True))
    draw.text((1686, 36), f"{pack}   /   360°", fill=AQUA, font=font(22), anchor="ra")
    for i in range(8):
        index = round(i*frames/8)
        x, y = 34+i%4*416, 96+i//4*452
        with Image.open(source / f"{index:04d}.png") as view:
            output.paste(view.resize((400, 400), Image.Resampling.LANCZOS), (x, y))
        draw.text((x+200, y+406), f"{index*360/frames:.0f}°", font=font(18, True), fill=AQUA, anchor="ma")
    output.save(folder / "sheet.png")


class Turnaround:
    def __init__(self, project, progress=print):
        self.project, self.progress = project, progress

    def render(self, actor, *, frames=180, size=720, trial=False):
        if not (8 <= frames <= 1200 and 128 <= size <= 2048 and size % 2 == 0):
            raise ValueError("Use de 8 a 1200 quadros e resolução par de 128 a 2048.")
        model = AssetCompiler(self.project).actor(actor)
        if not model:
            raise ValueError("Escolha um modelo do rig.json.")
        encoder = ffmpeg_executable()
        blender = blender_executable()
        variant = self.project.variant(trial)
        pack = self.project.game.pack
        folder = self.project.folder / "turnarounds" / timestamp()
        folder.mkdir(parents=True)
        self.progress(f"Blender · {model} · renderizando {frames} vistas a {size} px…")
        with self.project.scratch() as temp:
            command = [blender, "--background", "--factory-startup", "--offline-mode", "--disable-autoexec",
                       "--python-exit-code", "1", "--python", HERE / "blender_turnaround.py", "--",
                       pack.root, variant.assets / "assets", model, str(frames), str(size)]
            run(command, temp, timeout=max(600, frames*12), report=folder / "blender.log")
            sheet(Path(temp), folder, model, pack.id, frames)
            output = encode(encoder, folder, images(Path(temp), frames), (size, size), frames,
                            "turnaround", self.progress)
        write_json(folder / "turnaround.json", {
            "actor": model, "pack": pack.id, "frames": frames, "size": size,
            "fps": FPS, "variant": variant.name, "assets_sha256": variant.fingerprint(pack),
        })
        self.progress(str(folder / "sheet.png"))
        return output
