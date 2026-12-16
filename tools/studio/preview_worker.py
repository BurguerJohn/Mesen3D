"""Run the optional renderer ABI outside Tk and the emulator process."""
import ctypes
from pathlib import Path
import sys

from PIL import Image


def render(library, side):
    dll = ctypes.CDLL(str(library))
    try:
        draw = dll.RenderActorPreview
    except AttributeError as error:
        raise ValueError("Esta DLL não oferece prévia D3D11. Compile e selecione um candidato atualizado.") from error
    draw.argtypes = [ctypes.c_void_p, ctypes.c_size_t, ctypes.c_uint, ctypes.c_void_p, ctypes.c_size_t,
                     ctypes.c_char_p, ctypes.c_size_t]
    draw.restype = ctypes.c_int
    data = Path("views.bin").read_bytes()
    count, extra = divmod(len(data), 32 + 256*48)
    if extra or not 1 <= count <= 16 or not 128 <= side <= 1280:
        raise ValueError("Parâmetros da prancha inválidos.")
    size = side * side * 4
    pixels = bytearray(size * count)
    target = (ctypes.c_uint8 * len(pixels)).from_buffer(pixels)
    info = ctypes.create_string_buffer(1024)
    if not draw(data, len(data), side, target, len(pixels)//4, info, len(info)):
        raise ValueError(info.value.decode("utf-8", errors="replace") or "Falha no render D3D11.")
    for index in range(count):
        frame = memoryview(pixels)[size*index:size*(index+1)]
        rgba = Image.frombytes("RGBA", (side, side), frame, "raw", "BGRA")
        if not rgba.getbbox():
            raise ValueError(f"Vista {index+1} sem geometria visível. Confira o rig e a câmera.")
        rgba.save(f"{index}.png", compress_level=2)
    print(info.value.decode("utf-8", errors="replace"))


if __name__ == "__main__":
    render(Path(sys.argv[1]), int(sys.argv[2]))
