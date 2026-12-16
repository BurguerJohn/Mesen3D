"""Versioned development capture, synchronized by SNES frame number."""
from dataclasses import dataclass
import gzip
import struct

from .traces import exact

MAGIC = b"M3DRAM01"
HEADER = struct.Struct("<IHHB")
RAM_SIZE = 128 * 1024
PAGE_SIZE = 256
MASK_SIZE = RAM_SIZE // PAGE_SIZE // 8


@dataclass(frozen=True)
class Snapshot:
    number: int
    scroll_x: int
    scroll_y: int
    mode: int
    oam: bytes
    ram: bytes


def snapshots(stream, *, output=None, frames=None):
    if exact(stream, 8) != MAGIC:
        raise ValueError("Formato de rastreamento WRAM incompatível.")
    if output:
        output.write(MAGIC)
    ram = bytearray(RAM_SIZE)
    previous = None
    index = 0
    while frames is None or index < len(frames):
        raw = stream.read(HEADER.size)
        if not raw and frames is None:
            return
        if len(raw) != HEADER.size:
            raise ValueError("Rastreamento WRAM incompleto.")
        number, x, y, mode = HEADER.unpack(raw)
        if (mode > 7 or (previous is not None and number != previous+1)
                or (frames is not None and frames[index]["n"] != number)):
            raise ValueError(f"WRAM fora de sincronia no quadro {number}.")
        oam = exact(stream, 544)
        mask = exact(stream, MASK_SIZE)
        if output:
            output.write(raw+oam+mask)
        for byte, flags in enumerate(mask):
            while flags:
                lowest = flags & -flags
                page = byte*8 + lowest.bit_length()-1
                block = exact(stream, PAGE_SIZE)
                ram[page*PAGE_SIZE:(page+1)*PAGE_SIZE] = block
                if output:
                    output.write(block)
                flags -= lowest
        yield Snapshot(number, x, y, mode, oam, bytes(ram))
        index += 1
        previous = number


def save_trace(raw, folder, frames):
    path = raw / "wram.bin"
    if not path.is_file():
        raise ValueError("O núcleo não gravou a WRAM. Recompile com tools\\build.cmd.")
    with path.open("rb") as source, gzip.open(folder / "wram.gz", "wb", compresslevel=3) as dest:
        for row, snapshot in enumerate(snapshots(source, output=dest, frames=frames)):
            if frames[row]["saved"]:
                obj = (folder / f"{snapshot.number}.objbin").read_bytes()
                if snapshot.oam != obj[16:560] or snapshot.mode != struct.unpack_from("<I", obj, 4)[0]:
                    raise ValueError(f"OBJ fora de sincronia no quadro {snapshot.number}.")


def read_trace(recording):
    path = recording.folder / "wram.gz"
    if not path.is_file():
        raise ValueError("Use uma captura feita com --wram.")
    with gzip.open(path, "rb") as stream:
        yield from snapshots(stream, frames=recording.frames)
        if stream.read(1):
            raise ValueError("Rastreamento WRAM contém quadros excedentes.")
