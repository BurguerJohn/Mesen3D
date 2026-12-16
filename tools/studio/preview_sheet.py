"""Lay out unmodified shader views and a common-scale silhouette key."""
from PIL import Image, ImageDraw

from .review import font

PAPER = "#f5f1e8"
INK = "#192734"
QUIET = "#566570"
RULE = "#cecbbf"
ACCENT = "#a13c28"
LIGHT = "#ebe7dc"


def num(n):
    return f"{n:,}".replace(",", ".")


def fit(canvas, image, rect, *, ground=False, pixel=False):
    x, y, width, height = rect
    obj = image.crop(image.getbbox())
    scale = min(width/obj.width, height/obj.height)
    if pixel and scale >= 1:
        scale = int(scale)
    obj = obj.resize((max(1, round(scale*obj.width)), max(1, round(scale*obj.height))),
                     Image.Resampling.NEAREST if pixel else Image.Resampling.LANCZOS)
    left = x + (width-obj.width)//2
    top = y + (height-obj.height if ground else (height-obj.height)//2)
    canvas.paste(obj, (left, top), obj)


def compose(report, images, sprite):
    sheet = Image.new("RGB", (2400, 1560), PAPER)
    pen = ImageDraw.Draw(sheet)
    actor, reference = report["actor"], report["reference"]

    def text(x, y, value, size, color=INK, *, bold=False, right=False):
        pen.text((x, y), value, font=font(size, bold), fill=color, anchor="ra" if right else "la")

    def label(x, y, index, title):
        text(x, y, index, 23, ACCENT, bold=True)
        text(x+53, y, title, 23, INK, bold=True)

    pen.rectangle((0, 0, 2400, 10), fill=ACCENT)
    text(66, 42, "MESEN3D     /     " + report["pack"].upper() + "     /     REVISÃO DE MODELO", 23, ACCENT, bold=True)
    text(62, 75, actor["name"], 77, bold=True)
    maps = actor["atlases"]
    surface = "Cores de vértice"
    if maps:
        width, height, mask = maps[0]
        surface = f"{width} × {height}" + (" + máscara" if mask else " · sRGB")
        if len(maps) > 1:
            surface = f"{len(maps)} atlas UV"
    for x, title, value in ((1390, "TRIÂNGULOS", num(actor["triangles"])),
                            (1740, "ALTURA DA MALHA", f'{actor["height"]:.2f} u'.replace(".", ",")),
                            (2334, actor["format"] + "    /    SUPERFÍCIE", surface)):
        text(x, 63, title, 21, QUIET, bold=True, right=True)
        text(x, 99, value, 38, right=True, bold=True)
    pen.line((66, 185, 2334, 185), RULE, 2)
    label(66, 215, "01", "TRÊS QUARTOS  /  ESQUERDA")
    fit(sheet, images["left"], (65, 270, 765, 1136))
    pen.line((855, 212, 855, 1421), RULE, 2)
    label(892, 215, "02", "ROSTO" if report["detail"] == "face" else "DETALHE")
    pen.rectangle((892, 275, 1590, 973), LIGHT)
    face = images["face"].resize((698, 698), Image.Resampling.LANCZOS)
    sheet.paste(face, (892, 275), face)
    pen.line((892, 1016, 1590, 1016), RULE, 2)
    text(892, 1041, "ESCALA E SILHUETA", 22, QUIET, bold=True)
    text(1590, 1041, "SNES" if sprite else "REFERÊNCIA", 22, QUIET, bold=True, right=True)
    left = images["front"]
    right = images.get("reference", left)
    entries = [(left, actor, 1010, ACCENT), (right, reference, 1242, INK)]
    factor = 240 / max(.001, actor["height"], reference["height"])
    # The scale is shared even when a short, wide creature sets the width limit.
    for im, spec, _, _ in entries:
        obj = im.crop(im.getbbox())
        factor = min(factor, 210*obj.height/max(.001, spec["height"]*obj.width))
    for index, (im, spec, x, color) in enumerate(entries):
        cut = im.crop(im.getbbox())
        height = max(1, round(factor*spec["height"]))
        size = max(1, round(cut.width*height/cut.height)), height
        silhouette = Image.new("RGBA", cut.size, color)
        silhouette.putalpha(cut.getchannel("A"))
        picture = cut if index == 0 else silhouette
        picture = picture.resize(size, Image.Resampling.LANCZOS)
        sheet.paste(picture, (x-size[0]//2, 1347-height), picture)
        caption = spec["name"] if index == 0 or actor["name"] != spec["name"] else "Silhueta"
        pen.text((x, 1374), caption, font=font(21, True), fill=color, anchor="ma")
    pen.line((892, 1352, 1362, 1352), RULE, 2)
    if sprite:
        fit(sheet, sprite, (1400, 1095, 190, 246), ground=True, pixel=True)
        text(1590, 1374, f'Q. {report["sprite"]["frame"]}', 21, QUIET, right=True)
    else:
        text(1590, 1193, reference["name"], 29, bold=True, right=True)
        text(1590, 1237, "mesma escala", 19, QUIET, right=True)
    pen.line((1627, 212, 1627, 1421), RULE, 2)
    for index, (view, caption) in enumerate((("front", "FRENTE"), ("right", "¾ DIREITA"),
                                             ("profile", "PERFIL"), ("back", "COSTAS"))):
        x, y = 1663 + 350*(index % 2), 215 + 626*(index//2)
        label(x, y, f"{index+3:02}", caption)
        fit(sheet, images[view], (x, y+65, 314, 505), ground=True)
    pen.line((1663, 813, 2334, 813), RULE, 2)
    pen.line((66, 1448, 2334, 1448), RULE, 2)
    text(66, 1481, "D3D11   /   2× SS   /   " + report["device"], 23, QUIET, bold=True)
    text(2334, 1481, "BUILD    " + report["variant"], 23, INK, right=True)
    return sheet
