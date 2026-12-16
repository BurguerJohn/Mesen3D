"""Inspect the two actual OBJ banks captured at VBlank, even for extended 3D frames."""
import struct
from dataclasses import dataclass
from functools import cached_property

from PIL import Image

from .project import write_json
from .traces import OBJ_SIZE, SNES_SIZE

# Same small/large modes and rectangular Y mirrors as SnesPpu::FetchSpriteAttributes.
WIDTH = (8, 8, 8, 16, 16, 32, 16, 16, 16, 32, 64, 32, 64, 64, 32, 32)
HEIGHT = (8, 8, 8, 16, 16, 32, 32, 32, 16, 32, 64, 32, 64, 64, 64, 32)


@dataclass(frozen=True)
class Sprite:
    slot: int
    x: int
    y: int
    tile: int
    flags: int
    width: int
    height: int

    @property
    def palette(self):
        return (self.flags >> 1) & 7

    @property
    def flip_x(self):
        return bool(self.flags & 64)

    @property
    def flip_y(self):
        return bool(self.flags & 128)

    @property
    def priority(self):
        return (self.flags >> 4) & 3

    def tile_at(self, col, row):
        """Return the displayed 8x8 cell in a wrapping 16x16 character page."""
        size = self.width // 8
        if self.flip_x:
            col = size - 1 - col
        if self.flip_y:
            row = (size if row < size else size * 3) - 1 - row
        return ((self.tile & 256) | (((self.tile >> 4) + row) & 15) << 4 |
                ((self.tile + col) & 15))

    def describe(self):
        return {"slot": self.slot, "x": self.x, "y": self.y, "width": self.width,
                "height": self.height, "palette": self.palette, "priority": self.priority,
                "flip_x": self.flip_x, "flip_y": self.flip_y,
                "tiles": [[self.tile_at(x, y) for x in range(self.width // 8)]
                          for y in range(self.height // 8)]}


class Objects:
    def __init__(self, record):
        if len(record) != OBJ_SIZE:
            raise ValueError("Registro OBJ incompleto.")
        self.number, self.mode, self.base, self.offset = struct.unpack_from("<4I", record)
        if self.mode > 7:
            raise ValueError("Modo OAM inválido.")
        self.oam = record[16:560]
        self.palette = struct.unpack_from("<256H", record, 560)
        self.banks = record[1072:]
        self.tiles = {}
        self.images = {}

    @classmethod
    def read(cls, path, index=0):
        with path.open("rb") as stream:
            if index < 0 or path.stat().st_size % OBJ_SIZE:
                raise ValueError("Índice ou tamanho do arquivo OBJ inválido.")
            stream.seek(index * OBJ_SIZE)
            return cls(stream.read(OBJ_SIZE))

    def sprite(self, slot):
        x, y, tile, flags = struct.unpack_from("4B", self.oam, slot * 4)
        extra = (self.oam[512 + slot // 4] >> (2 * (slot % 4))) & 3
        mode = self.mode | (extra & 2) << 2
        return Sprite(slot, x - (extra & 1) * 256, y if y < 224 else y - 256,
                      tile + (flags & 1) * 256, flags, WIDTH[mode], HEIGHT[mode])

    def tile(self, index, palette):
        key = index, palette
        if key not in self.tiles:
            colors = [(0, 0, 0, 0)]
            for i in range(1, 16):
                c = self.palette[128 + 16 * palette + i]
                colors.append(tuple(((c >> bit) & 31) * 255 // 31 for bit in (0, 5, 10)) + (255,))
            data = self.banks[index * 32:(index + 1) * 32]
            pixels = []
            for y in range(0, 16, 2):
                a, b, c, d = data[y], data[y + 1], data[y + 16], data[y + 17]
                for shift in range(7, -1, -1):
                    color = ((a >> shift & 1) | (b >> shift & 1) << 1 |
                             (c >> shift & 1) << 2 | (d >> shift & 1) << 3)
                    pixels.append(colors[color])
            result = Image.new("RGBA", (8, 8))
            result.putdata(pixels)
            self.tiles[key] = result
        return self.tiles[key]

    def image(self, sprite):
        if sprite.slot not in self.images:
            result = Image.new("RGBA", (sprite.width, sprite.height))
            for y in range(sprite.height // 8):
                for x in range(sprite.width // 8):
                    tile = self.tile(sprite.tile_at(x, y), sprite.palette)
                    if sprite.flip_x:
                        tile = tile.transpose(Image.Transpose.FLIP_LEFT_RIGHT)
                    if sprite.flip_y:
                        tile = tile.transpose(Image.Transpose.FLIP_TOP_BOTTOM)
                    result.paste(tile, (8 * x, 8 * y))
            self.images[sprite.slot] = result
        return self.images[sprite.slot]

    @cached_property
    def visible(self):
        result = []
        for slot in range(128):
            s = self.sprite(slot)
            if s.x >= 256 or s.x + s.width <= 0 or s.y + s.height <= 0:
                continue
            bounds = self.image(s).getbbox()
            if (bounds and s.x + bounds[0] < 256 and s.x + bounds[2] > 0
                    and s.y + bounds[1] < 224 and s.y + bounds[3] > 0):
                result.append(s)
        return result

    def pick(self, x, y):
        for s in self.visible:
            dx, dy = x - s.x, y - s.y
            if 0 <= dx < s.width and 0 <= dy < s.height and self.image(s).getpixel((dx, dy))[3]:
                return s
        return None

    def compose(self, sprites=None):
        """Sprite layer only. OAM order, no backgrounds, windows or scanline limits."""
        out = Image.new("RGBA", SNES_SIZE)
        for s in reversed(self.visible if sprites is None else sprites):
            out.alpha_composite(self.image(s), (s.x, s.y))
        return out

    def group(self, seed, gap=1):
        """Suggest a cluster of adjacent hardware sprites. Touching actors may merge."""
        def bounds(s):
            left, top, right, bottom = self.image(s).getbbox()
            return s.x + left, s.y + top, s.x + right, s.y + bottom

        # Large transparent margins can make one character's feet intersect
        # another's hair even when the actors are visibly apart.
        boxes = {s.slot: bounds(s) for s in self.visible}
        chosen = {seed.slot}
        queue = [seed]
        while queue:
            a = queue.pop()
            left, top, right, bottom = boxes[a.slot]
            for b in self.visible:
                if b.slot in chosen:
                    continue
                x, y, x2, y2 = boxes[b.slot]
                margin = gap if a.palette == b.palette else 0
                if (right + margin >= x and x2 + margin >= left and
                        bottom + margin >= y and y2 + margin >= top):
                    chosen.add(b.slot)
                    queue.append(b)
        return [s for s in self.visible if s.slot in chosen]

    def export(self, folder, sprites=None):
        chosen = self.visible if sprites is None else sprites
        folder.mkdir(parents=True, exist_ok=False)
        self.compose(chosen).save(folder / "objects.png")
        info = {"frame": self.number, "mode": self.mode, "base": self.base, "offset": self.offset,
                "objects": [s.describe() for s in chosen]}
        for sprite in chosen:
            self.image(sprite).save(folder / f"obj-{sprite.slot:03}.png")
        write_json(folder / "objects.json", info)
        return folder
