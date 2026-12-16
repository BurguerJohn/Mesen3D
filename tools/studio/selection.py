"""Common inputs for offline analysis and capture from states or replays."""
from pathlib import Path

from launcher.runtime import LaunchOptions
from .recording import Recording


def selection(project, scenes=None, states=None, captures=None):
    if not (scenes or states or captures):
        scenes = project.highlights
        if not scenes:
            raise ValueError("Indique cenas, estados .mss ou pastas de captura.")
    for path in captures or ():
        rec = path if isinstance(path, Recording) else Recording(Path(path).resolve())
        if rec.data.get("sha256") != project.game.sha256 or rec.data.get("pack") != project.game.id:
            raise ValueError("A captura pertence a outro cartucho ou pack.")
        yield rec
    for scene in scenes or ():
        if scene not in project.scenes:
            raise ValueError(f"Cena desconhecida neste pack: {scene}")
        yield LaunchOptions(scene=scene)
    for path in states or ():
        yield LaunchOptions(state=Path(path).resolve())


def replay(project, option):
    pack = project.game.pack
    return bool(pack and option.scene and option.scene in pack.replays)
