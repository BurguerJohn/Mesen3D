"""Entry point shared by play.cmd and local scene shortcuts."""
from launcher.app import ROOT, main
from launcher.catalog import catalog, select
from launcher.chrono import validate_scene as validate_assets


def rom_path(demo=False):
    """Compatibility entry point for local capture tools."""
    return select(ROOT, scene="luta")[0]


def validate_scene(edited=False):
    pack = next(p for p in catalog(ROOT / "packs").values() if p.renderer == "chrono")
    validate_assets(pack.root, edited)


if __name__ == "__main__":
    raise SystemExit(main())
