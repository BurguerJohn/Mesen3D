"""Double-click studio.cmd for the desktop app, or run python -m tools.studio -h."""
import argparse
import struct
import subprocess
import sys
import zipfile
from pathlib import Path

from launcher.app import ROOT
from launcher.catalog import Library
from launcher.runtime import LaunchOptions
from .project import Builder, Project, blender_executable, run, timestamp


def parser():
    cli = argparse.ArgumentParser(prog="python -m tools.studio", description="Estúdio Mesen3D")
    sub = cli.add_subparsers(dest="command")
    sub.add_parser("gui", help="Abrir o estúdio (padrão)")
    games = argparse.ArgumentParser(add_help=False)
    games.add_argument("--pack", help="ID do pack")
    games.add_argument("--rom", type=Path, help="Arquivo de cartucho")
    sub.add_parser("doctor", parents=[games], help="Validar o ambiente e os arquivos locais")
    for command, description in (("promote", "Instalar uma versão de teste com backup"),
                                 ("rollback", "Restaurar uma instalação anterior")):
        install = sub.add_parser(command, help=description)
        install.add_argument("identifier", metavar="ID")
        install.add_argument("--pack")
    from .storage import CATEGORIES
    clean = sub.add_parser("clean", help="Medir work/ e simular limpeza por categoria")
    clean.add_argument("--pack")
    clean.add_argument("--category", "--categories", nargs="+", choices=CATEGORIES,
                       action="extend", default=[], metavar="CATEGORIA", help=", ".join(CATEGORIES))
    mode = clean.add_mutually_exclusive_group()
    mode.add_argument("--apply", action="store_true", help="Remover itens elegíveis das categorias escolhidas")
    mode.add_argument("--dry-run", action="store_true", help="Somente leitura (padrão)")
    new = sub.add_parser("new-pack", help="Criar, compilar e instalar um novo pack a partir do cartucho")
    new.add_argument("--id", required=True, help="Exemplo: meu-jogo-us")
    new.add_argument("--rom", required=True, type=Path)
    new.add_argument("--title", help="Nome a exibir na biblioteca")
    build = sub.add_parser("build", parents=[games], help="Compilar em work/ sem trocar a versão instalada")
    build.add_argument("--blender", metavar="ALVO", help="Exportar também um alvo listado em doctor")
    telemetry = sub.add_parser("telemetry", help="Resumir telemetria JSONL ou uma captura")
    telemetry.add_argument("source", type=Path, metavar="ARQUIVO-OU-CAPTURA")
    verify = sub.add_parser("verify", parents=[games], help="Conferir os cenários de regressão do pack")
    version = verify.add_mutually_exclusive_group()
    version.add_argument("--trial", nargs="?", const=True, default=True, metavar="ID",
                         help="Build a verificar (padrão: teste mais recente)")
    version.add_argument("--installed", action="store_false", dest="trial", help="Verificar a versão instalada")
    audit = sub.add_parser("audit", parents=[games], help="Verificar várias cenas sem guardar capturas completas")
    selection = audit.add_mutually_exclusive_group()
    selection.add_argument("--all", action="store_true", help="Verificar todos os estados e replays locais")
    selection.add_argument("--scenes", nargs="+", metavar="CENA", help="Lista de cenas. Padrão: destaques do pack")
    audit.add_argument("--trial", nargs="?", const=True, default=False, metavar="ID",
                       help="Verificar a versão de teste indicada ou a mais recente")
    audit.add_argument("--frames", type=int, default=24)
    audit.add_argument("--step", type=int, default=6)
    audit.add_argument("--extend-dark", action="store_true", help="Repetir prévias escuras em 180 quadros")
    audit.add_argument("--require-3d", action="store_true", help="Exigir imagem 3D em todos os quadros")
    for name, text in (("capture", "Capturar uma sessão do Mesen"),
                       ("ab", "Comparar a versão instalada com uma versão de teste")):
        cmd = sub.add_parser(name, parents=[games], help=text)
        start = cmd.add_mutually_exclusive_group()
        start.add_argument("--scene", help="Estado ou replay da pasta de demos")
        start.add_argument("--state", type=Path, help="Arquivo .mss")
        mode = cmd.add_mutually_exclusive_group()
        mode.add_argument("--trial", nargs="?", const=True, default=name == "ab", metavar="ID",
                          help="Usar uma versão de teste pelo nome da pasta ou a mais recente se não informar o ID")
        if name == "capture":
            from .emulator import DEBUG_VIEWS
            mode.add_argument("--original", action="store_true", help="Capturar apenas SNES e sprites")
            cmd.add_argument("--debug-view", choices=DEBUG_VIEWS, default="", help="Visualizar dados do renderizador")
            cmd.add_argument("--telemetry", action="store_true", help="Salvar telemetry.jsonl com a captura")
        else:
            cmd.add_argument("--fail-on-diff", action="store_true", help="Falhar se houver diferenças no A/B")
        cmd.add_argument("--frames", type=int, default=90, help="Duração em quadros (1–1200)")
        cmd.add_argument("--step", type=int, default=6, help="Intervalo entre imagens (até 60 imagens)")
        cmd.add_argument("--inputs", default="", help="Exemplo: right:30,right+b:12,-:4,left")
        cmd.add_argument("--camera", type=int, choices=range(10), default=0)
        cmd.add_argument("--light", action="store_true")
        cmd.add_argument("--no-blur", action="store_true")
        cmd.add_argument("--wram", action="store_true", help="Rastrear WRAM, OAM e scroll em cada quadro")
        cmd.add_argument("--video", action="store_true", help="Gravar todos os quadros para vídeo")
        cmd.add_argument("--require-3d", action="store_true", help="Falhar se qualquer quadro ficar em SNES")
    for name, description in (("poses", "Catalogar poses com imagens SNES e 3D"),
                              ("probe-ram", "Ranquear variáveis na WRAM por movimento e OAM")):
        analysis = sub.add_parser(name, parents=[games], help=description)
        analysis.add_argument("--scenes", nargs="+", help="Cenas e replays, por padrão os destaques do pack")
        analysis.add_argument("--states", nargs="+", type=Path, help="Estados .mss externos")
        analysis.add_argument("--captures", nargs="+", type=Path, help="Pastas de capturas existentes")
        analysis.add_argument("--inputs", help="Comandos do controle em cada cena")
        analysis.add_argument("--frames", type=int, default=280 if name == "probe-ram" else 48)
        if name == "poses":
            analysis.add_argument("--trial", nargs="?", const=True, default=False, metavar="ID")
    video = sub.add_parser("video", parents=[games], help="Exportar MP4 comparativo em 60 fps")
    source = video.add_mutually_exclusive_group()
    source.add_argument("--capture", type=Path, help="Captura existente, inclusive a saída de ab")
    source.add_argument("--after", type=Path, help="Captura B, use com --before")
    source.add_argument("--scene", help="Cena a gravar em intervalo 1")
    source.add_argument("--state", type=Path, help="Estado a gravar em intervalo 1")
    video.add_argument("--before", type=Path, help="Captura A")
    video.add_argument("--ab", action="store_true", help="Antes × depois em vez de SNES × 3D")
    video.add_argument("--frames", type=int, default=120)
    video.add_argument("--inputs", default="")
    video.add_argument("--camera", type=int, default=0, choices=range(10))
    video.add_argument("--trial", nargs="?", const=True, default=False, metavar="ID")
    preview = sub.add_parser("preview-actor", parents=[games], help="Revisar o modelo com os shaders D3D11 do pack")
    preview.add_argument("--actor", required=True, help="Modelo em blender/rig.json")
    versions = preview.add_mutually_exclusive_group()
    versions.add_argument("--trial", nargs="?", const=True, default=True, metavar="ID",
                          help="Candidato do Estúdio, por padrão o mais recente")
    versions.add_argument("--installed", action="store_false", dest="trial")
    preview.add_argument("--capture", type=Path, help="Captura opcional para extrair o sprite do SNES")
    spin = sub.add_parser("turnaround", parents=[games], help="Exportar ficha e MP4 de um personagem em 360°")
    spin.add_argument("--actor", required=True, help="Modelo em blender/rig.json")
    spin.add_argument("--frames", type=int, default=180)
    spin.add_argument("--size", type=int, default=720, help="Resolução quadrada do vídeo")
    spin.add_argument("--trial", nargs="?", const=True, default=False, metavar="ID")
    compare = sub.add_parser("compare", help="Comparar duas pastas de captura já gravadas")
    compare.add_argument("before", type=Path)
    compare.add_argument("after", type=Path)
    compare.add_argument("--fail-on-diff", action="store_true", help="Sair com código 2 se houver mudanças")
    study = sub.add_parser("study", help="Exportar um quadro 3D para um novo arquivo .blend")
    study.add_argument("folder", type=Path, help="Pasta da captura")
    study.add_argument("--frame", type=int, required=True, help="Número absoluto do quadro salvo")
    study.add_argument("--actor", help="Exportar este ator em repouso com as referências da captura")
    study.add_argument("--import-model", type=Path, help="Importar .glb ou .fbx no lugar do ator em repouso")
    for name, help_text in (("test-model", "Testar um modelo .blend, .glb ou .fbx em uma cópia"),
                            ("save-model", "Salvar uma fonte limpa, manter backup e recompilar")):
        model = sub.add_parser(name, parents=[games], help=help_text)
        model.add_argument("file", type=Path)
        model.add_argument("--actor", help="Nome do modelo em blender/rig.json")
    edit = sub.add_parser("edit", help="Gerar versão de teste com personagens editados no Blender")
    edit.add_argument("blend", type=Path, help="Arquivo .blend salvo na pasta da captura")
    sprites = sub.add_parser("sprites", help="Montar as peças de uma captura OBJ do launcher ou do estúdio")
    sprites.add_argument("file", type=Path)
    sprites.add_argument("--index", type=int, default=0, help="Índice do registro no .objbin")
    sprites.add_argument("--slot", type=int, choices=range(128), metavar="N", help="Agrupar perto de um OBJ")
    return cli


def doctor(root, args):
    from .release import tracked_files, untracked
    tracked = tracked_files(root)
    if tracked is None:
        print("  Aviso · rastreamento Git indisponível.")
    try:
        from .video import ffmpeg_executable
        print("ffmpeg", ffmpeg_executable())
    except (ValueError, ImportError) as exc:
        print("Opcional para vídeos:", exc)
    try:
        import numpy
        print("NumPy", numpy.__version__)
    except ImportError:
        print("Instale numpy para investigar a WRAM e projetar poses 3D.")
    library = Library(root)
    games = list(library.games(args.rom))
    if args.pack:
        games = [g for g in games if g.pack and g.id == args.pack]
    # Packaging enumerates tracked packs, including those without a local ROM.
    # Keep the diagnostic useful in a source checkout and respect explicit filters.
    cartridges = {game.sha256 for game in games}
    for pack in library.packs.values():
        if (args.pack and pack.id != args.pack) or (args.rom and pack.sha256 not in cartridges):
            continue
        missing = untracked(pack, tracked)
        if missing:
            print(f"  AVISO · {pack.id} · fora do Git, ausente no ZIP: {', '.join(missing)}")
    if not games:
        raise ValueError("Nenhum cartucho encontrado. Confira a pasta roms/ e o ID do pack.")
    errors = 0
    for game in games:
        project = Project(root, game)
        print(f"\n{game.title}  [{game.id}]")
        try:
            project.validate(project.variant())
            if game.pack:
                print(f"  {len(game.pack.assets)} assets · {len(game.pack.states)} estados · "
                      f"{len(game.pack.replays)} replays")
                preferred = project.settings.get("scenes", {})
                print("  Cenas em destaque:", ", ".join(s for s in project.scenes if s in preferred) or "—")
                print("  Alvos do Blender:", ", ".join(project.targets) or "—")
                validator = game.pack.root / "tools/validate.py"
                if validator.is_file():
                    print(" ", run([sys.executable, validator], game.pack.root).strip() or "Assets válidos")
            print("  OK" if game.enhanced else "  OK · SNES original")
        except (OSError, RuntimeError, ValueError) as exc:
            errors += 1
            print("  ERRO", exc)
    try:
        print("\nBlender", blender_executable())
    except ValueError as exc:
        print("Opcional para gerar modelos:", exc)
    try:
        import PIL
        import tkinter
        print(f"Pillow {PIL.__version__} · Tk {tkinter.TkVersion}")
    except ImportError as exc:
        print("Interface indisponível:", exc)
        errors += 1
    return int(errors != 0)


def execute(root, args):
    if args.command in ("promote", "rollback"):
        from .release import Installer, find_project
        rollback = args.command == "rollback"
        project = find_project(root, args.identifier, args.pack, rollback)
        backup = Installer(project).install(args.identifier, rollback=rollback)
        print(f"Instalado {project.game.id} · para reverter use python -m tools.studio rollback {backup.name}")
        return 0
    if args.command == "clean":
        from .storage import Workspace
        Workspace(root, args.pack).clean(args.category, apply=args.apply)
        return 0
    if args.command == "doctor":
        return doctor(root, args)
    if not args.command or args.command == "gui":
        from .desktop import main
        return main(root)
    if args.command == "new-pack":
        from .scaffold import PackGenerator
        print(PackGenerator(root).create(args.rom, args.id, args.title))
        return 0
    if args.command == "build":
        game = Library(root).select(args.rom, pack_id=args.pack)
        output = Builder(Project(root, game)).build(args.blender)
        print("Versão de teste", output.assets)
        return 0
    if args.command == "telemetry":
        from .telemetry import TelemetryReport
        print(TelemetryReport.read(args.source).text())
        return 0
    if args.command == "verify":
        from .verify import Verifier
        project = Project(root, Library(root).select(args.rom, pack_id=args.pack))
        result = Verifier(project).run(args.trial)
        print(result.description)
        print(result.folder / "index.html")
        return 0 if result.passed else 2
    if args.command == "audit":
        from .audit import Audit
        project = Project(root, Library(root).select(args.rom, pack_id=args.pack))
        scenes = project.scenes if args.all else args.scenes
        result = Audit(project).run(scenes, args.trial, args.frames, args.step, extend_dark=args.extend_dark)
        print(result.description)
        print(result.folder / "index.html")
        if result.totals["error"]:
            return 1
        if args.require_3d and any(row["counts"]["3d"] < row["frames"] for row in result.rows):
            return 2
        return 0

    from .emulator import Take
    from .recording import Capture, Recording
    from .review import Comparison
    if args.command == "video":
        from .video import VideoExporter, previous
        if bool(args.after) != bool(args.before):
            raise ValueError("Use --before e --after juntos ou --capture com --ab.")
        folder = args.capture or args.after
        after = Recording(folder.resolve()) if folder else None
        pack_id = args.pack or (after.data["pack"] if after else None)
        project = Project(root, Library(root).select(args.rom, args.scene, pack_id))
        exporter = VideoExporter(project)
        if after:
            if args.trial or args.inputs or args.camera:
                raise ValueError("Use --scene ou --state ao alterar a gravação.")
            before = Recording(args.before.resolve()) if args.before else previous(after) if args.ab else None
            print(exporter.export(after, before))
        else:
            options = LaunchOptions(scene=args.scene, state=args.state, camera=args.camera)
            print(exporter.record(options, args.frames, args.inputs, trial=args.trial, ab=args.ab))
        return 0
    if args.command == "preview-actor":
        from .preview import ActorPreview
        project = Project(root, Library(root).select(args.rom, pack_id=args.pack))
        print(ActorPreview(project).render(args.actor, trial=args.trial, capture=args.capture))
        return 0
    if args.command == "turnaround":
        from .turnaround import Turnaround
        project = Project(root, Library(root).select(args.rom, pack_id=args.pack))
        print(Turnaround(project).render(args.actor, frames=args.frames, size=args.size, trial=args.trial))
        return 0
    if args.command in ("poses", "probe-ram"):
        game_id = args.pack or (Recording(args.captures[0]).data["pack"] if args.captures else None)
        scene = args.scenes[0] if args.scenes else None
        project = Project(root, Library(root).select(args.rom, scene, game_id))
        params = dict(scenes=args.scenes, states=args.states, captures=args.captures, frames=args.frames)
        if args.command == "probe-ram":
            from .probe_report import MemoryExplorer
            print(MemoryExplorer(project).run(inputs=args.inputs, **params))
        else:
            from .poses import PoseCatalog
            print(PoseCatalog(project).run(inputs=args.inputs or "", trial=args.trial, **params))
        return 0
    if args.command in ("test-model", "save-model"):
        from .asset_compiler import AssetCompiler
        from .study import Study
        path = args.file.resolve()
        save = args.command == "save-model"
        recording = Recording(path.parent) if (path.parent / "report.json").is_file() else None
        pack_id = args.pack or (recording.data["pack"] if recording else None)
        project = Project(root, Library(root).select(args.rom, pack_id=pack_id))
        if recording and path.suffix.lower() == ".blend":
            variant = Study(project, recording).apply(path, actor=args.actor, save=save)
        else:
            variant = AssetCompiler(project).compile(path, actor=args.actor, save=save)
        print("Versão de teste", variant.assets)
        return 0
    if args.command in ("study", "edit"):
        from .study import Study
        folder = args.folder.resolve() if args.command == "study" else args.blend.resolve().parent
        rec = Recording(folder)
        game = Library(root).select(pack_id=rec.data["pack"])
        study = Study(Project(root, game), rec)
        if args.command == "edit":
            print("Versão de teste", study.apply(args.blend).assets)
        else:
            print(study.export(args.frame, actor=args.actor, import_model=args.import_model))
        return 0
    if args.command == "sprites":
        from .sprites import Objects
        obj = Objects.read(args.file, args.index)
        chosen = None
        if args.slot is not None:
            seed = next((s for s in obj.visible if s.slot == args.slot), None)
            if not seed:
                raise ValueError("Este OBJ está oculto ou vazio.")
            chosen = obj.group(seed)
        print(obj.export(root / "work" / "studio" / "sprites" / timestamp(), chosen))
        return 0
    if args.command == "compare":
        stats = Comparison(Recording(args.before), Recording(args.after)).save()
        describe_comparison(stats)
        print(args.after / "comparison.png")
        return 2 if args.fail_on_diff and (stats["changed_frames"] or stats["mode_changes"]) else 0

    game = Library(root).select(args.rom, args.scene, args.pack)
    project = Project(root, game)
    options = LaunchOptions(scene=args.scene, state=args.state, camera=args.camera,
                            light=args.light, no_blur=args.no_blur, original=getattr(args, "original", False))
    take = Take(options, args.frames, 1 if args.video else args.step, args.inputs, wram=args.wram, video=args.video,
                debug_view=getattr(args, "debug_view", ""), telemetry=getattr(args, "telemetry", False))
    runner = Capture(project)
    before = None
    if args.command == "ab":
        before, after, stats = runner.compare(take, args.trial)
    else:
        after = runner.record(take, trial=args.trial)
    print(after.description)
    print(after.folder)
    if take.telemetry:
        from .telemetry import TelemetryReport
        print(TelemetryReport.read(after.folder).text())
    for run_info in after.summary["ranges"]:
        if run_info["mode"] != "3d":
            print(f"  {run_info['first']}–{run_info['last']}  {run_info['mode']}")
    if before:
        describe_comparison(stats)
        print(after.folder / "comparison.png")
        if args.fail_on_diff and (stats["changed_frames"] or stats["mode_changes"]):
            return 2
    if args.require_3d and any(r and r.summary["counts"]["3d"] < take.frames for r in (before, after)):
        return 2
    return 0


def describe_comparison(stats):
    from .review import comparison_summary
    print(comparison_summary(stats))
    if stats["changed_frames"]:
        print("Quadros com diferença de imagem", ", ".join(map(str, stats["changed_frames"])))


def main():
    try:
        return execute(ROOT, parser().parse_args())
    except ModuleNotFoundError as exc:
        if exc.name == "PIL":
            print('Instale o Pillow com python -m pip install "Pillow>=9.1"', file=sys.stderr)
        else:
            print(exc, file=sys.stderr)
    except (ValueError, OSError, RuntimeError, struct.error, zipfile.BadZipFile, subprocess.TimeoutExpired) as exc:
        print(f"Estúdio Mesen3D • {exc}", file=sys.stderr)
    return 1


if __name__ == "__main__":
    sys.exit(main())
