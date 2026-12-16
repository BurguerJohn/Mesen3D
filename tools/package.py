"""Build the Windows distribution from a clean checkout after tools/build.cmd."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import zipfile

ROOT = Path(__file__).resolve().parents[1]
WORK = ROOT / "work"
sys.path.insert(0, str(ROOT))
from sdk.msh4 import check_package


def compile_apps():
    subprocess.run(["dotnet", "publish", "engine/UI/UI.csproj", "-c", "Release",
                    "-r", "win-x64", "--self-contained", "true", "-p:SelfContained=true", "-p:DebugType=None",
                    "-p:DebugSymbols=false", f"-p:PathMap={ROOT}=/_/",
                    "-p:BaseIntermediateOutputPath=obj/Portable/", "-p:DefaultItemExcludes=obj/**",
                    f"-p:SolutionDir={ROOT}/engine/", "-o", "work/runtime"], check=True)
    subprocess.run([sys.executable, "-m", "PyInstaller", "--noconfirm", "--onefile",
                    "--windowed", "--name", "Mesen3D", "--icon", ROOT / "engine/UI/Assets/Icon.ico",
                    "--distpath", "work/dist", "--specpath", "work", "--workpath", "work/freeze",
                    "launch.py"], check=True)


def contents():
    runtime = WORK / "runtime"
    yield WORK / "dist/Mesen3D.exe", "Mesen3D.exe"
    for name in ("README.md", "CONTRIBUTING.md", "LICENSE", "roms/README.md", "launcher/defaults.json"):
        yield ROOT / name, name
    for file in sorted(runtime.glob("*.dll")):
        yield file, "player/" + file.name
    for name in ("Mesen.exe", "Mesen.runtimeconfig.json", "Mesen.deps.json"):
        yield runtime / name, "player/" + name
    for name in ("MesenCore.dll", "GraphicsEngineD3D11_64r.dll", "DiligentCore-License.txt"):
        yield ROOT / "player" / name, "player/" + name
    version = json.loads((runtime / "Mesen.runtimeconfig.json").read_text())["runtimeOptions"]["includedFrameworks"][0]["version"]
    cache = Path(os.environ.get("NUGET_PACKAGES", Path.home()/".nuget/packages"))
    for name in ("LICENSE.TXT", "THIRD-PARTY-NOTICES.TXT"):
        yield cache / "microsoft.netcore.app.runtime.win-x64" / version / name, "licenses/dotnet-" + name
    yield Path(sys.base_prefix) / "LICENSE.txt", "licenses/python.txt"
    yield Path(sys.base_prefix) / "tcl/tk8.6/license.terms", "licenses/tcl-tk.txt"
    # Never recurse through the user's player, ROM, or work directories.
    files = subprocess.check_output(["git", "ls-files", "-z", "--", "packs"])
    yield from pack_files(files.decode().strip("\0").split("\0"))


def editable_source(name):
    path = Path(name)
    return (any(part.lower() == "models_src" for part in path.parts)
            or path.suffix.lower() in (".glb", ".fbx") or ".blend" in path.name.lower())


def pack_files(paths):
    for name in paths:
        if editable_source(name) or not name.startswith("packs/") or ".." in Path(name).parts:
            continue
        path = ROOT / name
        if len(Path(name).parts) == 3 and path.name == "README.md":
            yield path, name
            continue
        if len(Path(name).parts) == 3 and path.name == "pack.json":
            if json.loads(path.read_text(encoding="utf-8"))["renderer"] == "plugin":
                binary = f"player/renderers/{path.parent.name}/renderer.dll"
                yield ROOT / binary, binary
        elif len(Path(name).parts) != 4 or path.parent.name not in {"assets", "pixel", "videos"}:
            continue
        if path.suffix not in {".mesh", ".ao3", ".bin", ".cso", ".mp4", ".json", ".mq3", ".mqi"}:
            raise ValueError(f"Unexpected pack entry {name}")
        yield path, name


def write_archive(target, files):
    with zipfile.ZipFile(target, "w", zipfile.ZIP_DEFLATED, compresslevel=6) as archive:
        for file, name in files:
            if editable_source(name) or editable_source(file):
                raise ValueError(f"Private file in package: {name}")
            if name in archive.namelist():
                raise ValueError(f"Duplicate file {name}")
            archive.write(file, name)
    with zipfile.ZipFile(target) as archive:
        for name in archive.namelist():
            if (name.lower().startswith(("work/", "tools/")) or
                    name.lower().endswith((".mss", ".mmo", ".sfc", ".smc", ".srm", ".sav",
                                           ".frame", ".objbin", ".blend", ".gz", "/studio.json"))):
                raise ValueError(f"Private file in package: {name}")
            if name.endswith("/pack.json"):
                manifest = json.loads(archive.read(name))
                for asset in manifest.get("assets", []):
                    archive.getinfo(name[:-9] + "assets/" + asset)
                if manifest.get("victory"):
                    archive.getinfo(name[:-9] + "videos/" + manifest["victory"])
            if name.endswith(".mesh"):
                with archive.open(name) as mesh:
                    check_package(mesh)
        if archive.testzip() or "player/hostfxr.dll" not in archive.namelist():
            raise ValueError("Incomplete Windows package")


def main():
    os.chdir(ROOT)
    parser = argparse.ArgumentParser()
    parser.add_argument("--package-only", action="store_true")
    if not parser.parse_args().package_only:
        compile_apps()
    target = WORK / "Mesen3D-win-x64.zip"
    with tempfile.TemporaryDirectory(dir=WORK) as temp:
        staged = Path(temp) / target.name
        write_archive(staged, contents())
        staged.replace(target)
    sha = hashlib.sha256()
    with target.open("rb") as file:
        for block in iter(lambda: file.read(1024 * 1024), b""):
            sha.update(block)
    checksum = sha.hexdigest()
    target.with_suffix(".zip.sha256").write_text(f"{checksum}  {target.name}\n", encoding="ascii")
    print(target, checksum)


if __name__ == "__main__":
    main()
