"""Binary interfaces from PackGraphics.h, PackFrame.h, monitor.cpp and SaveStateManager.cpp."""
import struct
import zipfile
import zlib
from dataclasses import dataclass, replace

from PIL import Image

OBJ_SIZE = 16 + 544 + 512 + 16384
PACK_SIZE = 17176
SNES_SIZE = (256, 224)


def exact(stream, count):
    data = stream.read(count)
    if len(data) != count:
        raise ValueError(f"Registro incompleto em {getattr(stream, 'name', 'arquivo')} ({len(data)}/{count})")
    return data


def ppu_image(width, data):
    """Remove the standard 7/8 line top/bottom borders, respecting doubled fields."""
    scale = width // 256
    image = Image.frombytes("RGB", (width, 239 * scale), data, "raw", "RGB;15")
    return image.crop((0, 7 * scale, width, 231 * scale))


def state_preview(path):
    """Read only the SNES framebuffer embedded in a state or replay."""
    def decode(stream):
        signature, _, version = struct.unpack("<3sII", exact(stream, 11))
        if signature != b"MSS" or version not in (3, 4):
            raise ValueError("Estado incompatível com o leitor de miniaturas.")
        if version == 3:
            exact(stream, 40)
        system, length, width, height, _, packed = struct.unpack("<6I", exact(stream, 24))
        if (system != 0 or (width, height) not in ((256, 239), (512, 478))
                or length != width * height * 2 or packed > 2 * 1024 * 1024):
            raise ValueError("Miniatura SNES inválida.")
        decoder = zlib.decompressobj()
        try:
            pixels = decoder.decompress(exact(stream, packed), length + 1)
        except zlib.error as error:
            raise ValueError("Falha ao abrir a miniatura.") from error
        if len(pixels) != length or not decoder.eof:
            raise ValueError("Miniatura incompleta.")
        return ppu_image(width, pixels)

    if path.suffix.lower() == ".mmo":
        with zipfile.ZipFile(path) as movie, movie.open("SaveState.mss") as state:
            return decode(state)
    with path.open("rb") as state:
        return decode(state)


def field_values(pack_frame, schema):
    """Interpret only the optional extended page specified by this pack."""
    if not schema:
        return {}
    room = struct.unpack_from("<I", pack_frame, 8)[0]
    if "rooms" in schema and room not in schema["rooms"]:
        return {}
    page = pack_frame[-8192:]
    if not page.startswith(bytes.fromhex(schema["signature"])):
        return {}
    values = {}
    for name, (offset, code) in schema["fields"].items():
        if code not in ("b", "B", "h", "H", "i", "I") or not 0 <= offset <= len(page) - struct.calcsize(code):
            raise ValueError(f"Campo inválido em studio.json: {name}")
        values[name] = struct.unpack_from("<" + code, page, offset)[0]
    return values


@dataclass(frozen=True)
class Draw:
    number: int
    room: int
    width: int
    height: int
    micros: int
    view: int
    x: int
    y: int
    motion: int
    offset: int
    rgb_hash: str = ""

    @property
    def rendered(self):
        return self.width > 0 and self.height > 0

    def pose(self, stream):
        stream.seek(self.offset)
        frame = exact(stream, PACK_SIZE)
        if struct.unpack_from("<III", frame) != (0x31443343, self.number, self.room):
            raise ValueError(f"PackFrame fora de sincronia no quadro {self.number}.")
        return frame

    def sample(self, stream):
        frame = self.pose(stream)
        native = Image.frombytes("RGB", SNES_SIZE, exact(stream, 256 * 224 * 4), "raw", "BGRX")
        rendered = None
        if self.rendered:
            pixels = exact(stream, self.width * self.height * 4)
            rendered = Image.frombytes("RGB", (self.width, self.height), pixels, "raw", "BGRX")
        return frame, native, rendered


def draws(stream, stride, verify=False):
    version, spacing, size = struct.unpack("<8sII", exact(stream, 16))
    if version not in (b"M3DMON02", b"M3DMON03") or spacing != stride or size != PACK_SIZE:
        raise ValueError("Versão ou intervalo inválido no monitor.")
    if verify and stride > 1 and version != b"M3DMON03":
        raise ValueError("O monitor não gravou os hashes para conferir os quadros intermediários.")
    records = {}
    while True:
        number, = struct.unpack("<I", exact(stream, 4))
        if number == 0xffffffff:
            if stream.read(1):
                raise ValueError("Dados inesperados após o fim da captura.")
            return records
        row = Draw(number, *struct.unpack("<8I", exact(stream, 32)), stream.tell())
        if (max(row.width, row.height) > 4096 or bool(row.width) != bool(row.height)
                or number in records):
            raise ValueError(f"Registro de vídeo inválido ou duplicado no quadro {number}.")
        stream.seek(PACK_SIZE, 1)
        if number % stride == 0:
            stream.seek(256 * 224 * 4 + row.width * row.height * 4, 1)
        elif version == b"M3DMON03" and row.rendered:
            row = replace(row, rgb_hash=exact(stream, 32).hex())
        records[number] = row


def ppu_frames(objects, frames, count):
    """Frame numbers are absolute cartridge ticks. Never match by list position."""
    previous = None
    for _ in range(count):
        obj = exact(objects, OBJ_SIZE)
        number, width = struct.unpack("<II", exact(frames, 8))
        if width not in (256, 512) or number != struct.unpack_from("<I", obj)[0]:
            raise ValueError(f"Imagem e OAM fora de sincronia no quadro {number}.")
        if previous is not None and number != previous + 1:
            raise ValueError(f"Quebra na sequência do Mesen entre {previous} e {number}.")
        previous = number
        yield number, obj, width, exact(frames, width * (239 if width == 256 else 478) * 2)
