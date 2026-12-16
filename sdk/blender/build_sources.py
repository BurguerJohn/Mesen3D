"""Entry point for quick builds and for pack-local Blender scripts."""
from pathlib import Path
import sys


def apply(pack, assets=None, output=None):
    sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
    from sdk.blender.sources import apply_overrides
    return apply_overrides(pack, assets, output)


if __name__ == "__main__":
    import argparse
    parser = argparse.ArgumentParser()
    parser.add_argument("pack", type=Path)
    parser.add_argument("output", type=Path, nargs="?")
    parser.add_argument("--assets", nargs="+")
    arguments = parser.parse_args(sys.argv[sys.argv.index("--")+1:])
    apply(arguments.pack, assets=arguments.assets, output=arguments.output)
