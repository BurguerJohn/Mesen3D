"""Reconstruct the camera and animated joints in a fresh process using the pack DLL."""
import ctypes
import os
from pathlib import Path

FRAME_SIZE = 17176
JOINTS = 256
LEGACY_JOINTS = 160


def timeline():
    renderer = ctypes.CDLL(os.environ["STUDIO_RENDERER"], winmode=0x1100)
    read = renderer.ReadPackPose
    read.argtypes = (ctypes.c_void_p, ctypes.c_void_p, ctypes.c_size_t)
    read.restype = ctypes.c_int
    output = ctypes.create_string_buffer(48 * JOINTS + 32)
    with Path("input.frames").open("rb") as stream:
        while frame := stream.read(FRAME_SIZE):
            if len(frame) != FRAME_SIZE:
                raise ValueError("PackFrame truncado.")
            if read(frame, output, len(output)) != 1:
                # Older installed DLLs only expose the original 160-joint view.
                if len(output) == 48 * JOINTS + 32:
                    output = ctypes.create_string_buffer(48 * LEGACY_JOINTS + 32)
                    if read(frame, output, len(output)) == 1:
                        yield frame, output.raw
                        continue
                raise ValueError("Falha ao recuperar a pose de um PackFrame.")
            yield frame, output.raw


def solve():
    scene = None
    for _, scene in timeline():
        pass
    if not scene:
        raise ValueError("A captura não possui quadros 3D.")
    Path("scene.bin").write_bytes(scene)


if __name__ == "__main__":
    solve()
