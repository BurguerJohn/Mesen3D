"""Compile a study or a complete replacement in an isolated copy of the pack."""
import json
from pathlib import Path
import runpy
import sys

import bpy

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from sdk.blender.compiler import Compiler  # noqa: E402
from sdk.blender.formats import Rig  # noqa: E402
from sdk.blender.sources import import_mesh, save_actor  # noqa: E402


def main():
    if not bpy.app.background:
        raise RuntimeError("Use o Blender em segundo plano.")
    pack, study, stage, capture, *selection = sys.argv[sys.argv.index("--")+1:]
    pack, stage, study = Path(pack), Path(stage), Path(study)
    compiler = Compiler(Rig(pack), stage / "assets")
    actor = compiler.rig.model(selection[0]) if selection and selection[0] != "-" else None
    if study.suffix.lower() == ".blend":
        bpy.ops.wm.open_mainfile(filepath=str(study), load_ui=False, use_scripts=False)
    else:
        if not actor:
            raise ValueError("Indique o ator que será substituído.")
        bpy.ops.wm.read_factory_settings(use_empty=True)
        import_mesh(study, actor, compiler.bundle(actor))
    scene = bpy.context.scene
    if capture != "-" and scene.get("m3d_capture") != capture:
        raise ValueError("Use a pasta da captura que gerou o estudo.")
    if bpy.context.object and bpy.context.object.mode != "OBJECT":
        bpy.ops.object.mode_set(mode="OBJECT")
    bpy.context.view_layer.update()
    if scene.get("m3d_pieces") and not scene.get("m3d_sources"):
        if len(selection) < 3:
            request = {"frame": scene.get("frame")}
            Path("legacy-frame.json").write_text(json.dumps(request), encoding="utf-8")
            return
        from tools.studio.bindings import LegacyStudy
        adapter = runpy.run_path(str(pack / "blender/frame_scene.py"))
        legacy = LegacyStudy(scene, compiler.rig)
        adapter["build"](legacy, stage / "assets", Path("scene.bin"), int(selection[2]))
        legacy.upgrade()
        bpy.context.view_layer.update()
    if not actor and scene.get("m3d_actor"):
        actor = compiler.rig.model(scene["m3d_actor"])
    edits = compiler.compile_scene(scene, bpy.context.evaluated_depsgraph_get(), actor)
    compiler.save()
    result = {key: edit["vertices"] for key, edit in edits.items()}
    if len(selection) > 1 and selection[1] == "save":
        if len(edits) != 1:
            raise ValueError("Selecione um único modelo para salvar no pack.")
        name, edit = next(iter(edits.items()))
        save_actor(scene, name, edit, stage / "model.blend", compiler.bundle(edit["model"]))
    (stage / "edits.json").write_text(json.dumps(result), encoding="utf-8")
    print("Modelos compilados", result)


if __name__ == "__main__":
    main()
