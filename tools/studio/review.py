"""Pair captures on actual PPU content before measuring render changes."""
from pathlib import Path

from PIL import Image, ImageChops, ImageDraw, ImageFont, ImageStat

from .project import write_json
BG = "#101720"
WHITE = "#f1f6ff"
AQUA = "#56e0cb"
GOLD = "#ffbc70"
LABELS = {"3d": "3D", "native": "SNES", "declined": "Retorno ao SNES"}


def font(size, bold=False):
    try:
        return ImageFont.truetype("segoeuib.ttf" if bold else "segoeui.ttf", size)
    except OSError:
        return ImageFont.load_default()


def thumbnail(image, size):
    return image.resize(size, Image.Resampling.NEAREST if image.width <= 512 else Image.Resampling.LANCZOS)


def representative(rows, limit):
    if len(rows) <= limit:
        return rows
    return [rows[round(i * (len(rows) - 1) / (limit - 1))] for i in range(limit)]


def comparison_summary(stats):
    if "changed_frames" not in stats:
        return f"{stats['changed_samples']} imagens alteradas"
    count = len(stats["changed_frames"])
    return (f"{count}/{stats['checked_frames']} imagens diferentes · "
            f"{len(stats['mode_changes'])} mudanças de modo")


def contact_sheet(recording):
    rows = representative(recording.samples, 4)
    sheet = Image.new("RGB", (1120, 126 + len(rows) * 414), BG)
    draw = ImageDraw.Draw(sheet)
    draw.text((32, 18), f"{recording.data['title']}   /   {recording.data['scene']}", WHITE, font=font(23, True))
    draw.text((32, 56), recording.description, AQUA, font=font(18))
    draw.text((32, 100), "SNES", GOLD, font=font(14, True))
    draw.text((484, 100), "SAÍDA DO EMULADOR", AQUA, font=font(14, True))
    for i, row in enumerate(rows):
        y = 126 + i * 414
        sheet.paste(thumbnail(recording.image(row, True), (432, 378)), (32, y))
        sheet.paste(thumbnail(recording.image(row), (432, 378)), (484, y))
        draw.text((940, y + 4), f"#{row['n']}", WHITE, font=font(22, True))
        draw.text((940, y + 40), LABELS[row["mode"]], AQUA, font=font(16))
        for j, (key, value) in enumerate(row.get("fields", {}).items()):
            draw.text((940, y + 86 + j * 28), f"{key}   {value}", WHITE, font=font(15))
    sheet.save(recording.folder / "overview.png", compress_level=3)


class Comparison:
    def __init__(self, before, after):
        self.before = before
        self.after = after
        if (before.data["sha256"] != after.data["sha256"]
                or before.data["source_sha256"] != after.data["source_sha256"]):
            raise ValueError("Use o mesmo cartucho e o mesmo estado de partida nas duas capturas.")
        if len(before.frames) != len(after.frames) or before.data["stride"] != after.data["stride"]:
            raise ValueError("As capturas devem usar a mesma duração e intervalo.")
        self.mode_changes = []
        for a, b in zip(before.frames, after.frames):
            if a["n"] != b["n"] or a["input_sha256"] != b["input_sha256"]:
                raise ValueError(f"O SNES ou os sprites divergiram no quadro {a['n']}. Comparação interrompida.")
            if a["mode"] != b["mode"]:
                self.mode_changes.append(b["n"])
        if [r["n"] for r in before.samples] != [r["n"] for r in after.samples]:
            raise ValueError("Amostras fora de sincronia.")

    @staticmethod
    def difference(a, b):
        # A size change is recorded independently and never called a pixel match.
        if a.size != b.size:
            a = thumbnail(a, b.size)
        return ImageChops.difference(a, b)

    def images(self, index):
        a = self.before.image(self.before.samples[index])
        b = self.after.image(self.after.samples[index])
        return a, b, self.difference(a, b)

    def measure(self):
        rows = []
        for i, sample in enumerate(self.after.samples):
            a, b, diff = self.images(i)
            channels = diff.split()
            maximum = ImageChops.lighter(ImageChops.lighter(*channels[:2]), channels[2])
            changed = diff.width * diff.height - maximum.histogram()[0]
            rows.append({"n": sample["n"], "changed_pixels": changed, "size_changed": a.size != b.size,
                         "mean_absolute_error": round(sum(ImageStat.Stat(diff).mean) / 3, 6),
                         "bounds": diff.getbbox()})
        changed_samples = [s["n"] for s in rows if s["changed_pixels"] or s["size_changed"]]
        changed = list(changed_samples)
        checked = len(rows)
        for a, b in zip(self.before.frames, self.after.frames):
            if b["saved"]:
                continue
            if a["mode"] != "3d" and b["mode"] != "3d":
                # Native output is already covered by the synchronized PPU hash.
                checked += 1
            elif a.get("rgb_sha256") and b.get("rgb_sha256"):
                checked += 1
                if a["size"] != b["size"] or a["rgb_sha256"] != b["rgb_sha256"]:
                    changed.append(b["n"])
        return {"before": self.before.folder.name, "after": self.after.folder.name,
                "mode_changes": self.mode_changes, "samples": rows,
                "changed_samples": len(changed_samples), "checked_frames": checked,
                "changed_frames": sorted(changed)}

    def save(self, folder=None):
        folder = Path(folder or self.after.folder)
        stats = self.measure()
        write_json(folder / "comparison.json", stats)
        # Prioritize the most visible differences while keeping time order.
        scores = stats["samples"]
        best = sorted(range(len(scores)), key=lambda i: -scores[i]["mean_absolute_error"])[:4]
        if not stats["changed_samples"]:
            best = representative(list(range(len(scores))), 4)
        card = Image.new("RGB", (1248, 126 + len(best) * 374), BG)
        draw = ImageDraw.Draw(card)
        title = f"{self.after.data['title']}   /   {self.after.data['scene']}"
        draw.text((24, 14), title, WHITE, font=font(23, True))
        note = f"{len(self.after.frames)} quadros sincronizados · " + comparison_summary(stats)
        missing = sorted(set(stats["changed_frames"]) - {row["n"] for row in scores})
        if missing:
            note += " · Diferenças entre amostras em " + ", ".join(map(str, missing[:5]))
        draw.text((24, 50), note, AQUA, font=font(18))
        for i, label in enumerate(("A    " + self.before.data["variant"], "B    " + self.after.data["variant"],
                                   "DIFERENÇA    4×")):
            draw.text((24 + i * 406, 92), label, GOLD if i == 2 else WHITE, font=font(15, True))
        for j, i in enumerate(sorted(best)):
            a, b, diff = self.images(i)
            y = 124 + j * 374
            for x, image in enumerate((a, b, diff.point(lambda v: min(255, 4 * v)))):
                card.paste(thumbnail(image, (384, 336)), (24 + x * 406, y))
            draw.text((24, y + 338), f"#{scores[i]['n']}    ·    {scores[i]['changed_pixels']} pixels alterados",
                      WHITE, font=font(14))
        card.save(folder / "comparison.png", compress_level=3)
        return stats
