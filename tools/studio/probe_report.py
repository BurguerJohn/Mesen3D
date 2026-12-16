"""Human-readable interpretation of the signal rankings and a PackFrame draft."""
from dataclasses import replace
from html import escape

from .emulator import Take
from .probe import Probe
from .project import timestamp, write_json
from .recording import Capture, Recording
from .reports import page, quantity
from .selection import replay, selection


FIELDS = {
    "x": "X", "y": "Y", "camera_x": "Câmera X", "camera_y": "Câmera Y",
    "pose": "Pose", "timer": "Tempo da pose", "room": "Sala", "chapter": "Capítulo",
    "map_dimensions": "Dimensões do mapa", "map_pages": "Páginas do mapa",
    "actor_table": "Tabela de atores",
}

HELP = {
    "x": "Deslocamento horizontal dos sprites, compensado pela rolagem.",
    "y": "Deslocamento vertical dos sprites, compensado pela rolagem.",
    "camera_x": "Rolagem horizontal no PPU. Espelhos podem empatar.",
    "camera_y": "Rolagem vertical no PPU. Espelhos podem empatar.",
    "pose": "Mudanças na forma e nos blocos do grupo de sprites.",
    "timer": "Contagem regular com reinícios perto da posição do herói.",
    "room": "Campos estáveis que diferem entre cenas. Podem refletir o mapa indiretamente.",
    "chapter": "Mesmo valor entre áreas, com alteração no carregamento. Teste em outros capítulos.",
    "map_dimensions": "Possíveis limites em páginas. A grade pode começar em zero.",
    "map_pages": "Sequência de endereços de páginas com intervalos regulares.",
    "actor_table": "Mesma estrutura de coordenadas e indicadores de atividade em outros personagens.",
}


def draft(rankings):
    """WRAM offsets cannot be used as PackFrame offsets. Allocate a new page."""
    fields, memory = {}, {}
    cursor = 4

    def add(name, address, code):
        nonlocal cursor
        size = 2 if code == "H" else 1
        cursor += (-cursor) % size
        fields[name] = [cursor, code]
        memory[name] = [address, code]
        cursor += size

    for key, name in FIELDS.items():
        rows = rankings.get(key)
        if not rows or key == "actor_table":
            continue
        best = rows[0]
        if key == "map_dimensions":
            add("Limite X", best["offset"], "B")
            add("Limite Y", best["y"], "B")
        else:
            add(name, best["offset"], best["type"])
    return {"page": {"signature": b"M3D1".hex(), "fields": fields}, "wram": memory,
            "note": "Rascunho. Copie a assinatura e os campos da WRAM para a página estendida em SampleScene. "
                    "Confirme os candidatos em outras salas antes de usar page no studio.json."}


def detail(row):
    if "stride" in row:
        return f'passo {row["stride"]} · X+{row["x"]} Y+{row["y"]}'
    if "values" in row:
        return f'Y 0x{row["y"]:04x}' + (" · grade confere" if "directory" in row else "")
    if "rows" in row:
        return f'{row["columns"]} colunas · linhas {", ".join(map(str, row["rows"]))}'
    return {"H": "16 bits", "B": "8 bits"}[row["type"]]


def render(report):
    sessions = report["sessions"]
    total = sum(s["frames"] for s in sessions)
    content = "<p>Offsets em relação ao início da WRAM. Leia 16 bits em ordem little-endian. "
    content += "Compare os pontos dentro de cada categoria. Empates exigem um teste adicional. "
    content += "Os campos da página são uma proposta para SampleScene.</p><div class=grid>"
    for session in sessions:
        content += (f'<article><b>{escape(session["scene"])}</b>'
                    f'<p>Grupo seguido em {session["tracked"]} de {session["frames"]} quadros</p>'
                    f'<small>OBJ · paleta {session["palette"]} · banco {session["bank"]}</small>')
        grid = session.get("map")
        if grid:
            pages = ", ".join(map(str, grid["pages"]))
            content += (f'<p>Mapa provável {grid["group"]} · {grid["width"]} × {grid["height"]} páginas</p>'
                        f'<small>Limites em {" e ".join(grid["limits"])}<br>'
                        f'Início de {grid["directory"]} · {pages} × {grid["alignment"]} bytes</small>')
        content += "</article>"
    if any("map" in session for session in sessions):
        content += ("</div><p>As áreas estão agrupadas pelas dimensões e pelas primeiras páginas. "
                    "A numeração vale só neste relatório. O alinhamento estimado pode mudar "
                    "com outras amostras.</p><div>")
    content += "</div><div class=grid>"
    for key, title in FIELDS.items():
        rows = report["rankings"][key]
        content += f"<article><h2>{title}</h2><p>{HELP[key]}</p>"
        if not rows:
            content += '<p class=warn>Sem sinal suficiente. Varie o movimento ou a sala.</p>'
        else:
            content += '<table><tr><th>WRAM</th><th>Pontos</th><th>Leitura</th></tr>'
            for i, row in enumerate(rows):
                label = row["hex"]
                if i == 0:
                    label = f"<b>{label}</b>"
                content += (f'<tr><td><code>{label}</code></td><td>{row["score"]:.3f}</td>'
                            f'<td><small>{escape(detail(row))}</small></td></tr>')
            content += "</table>"
        content += "</article>"
    return page("Investigação da WRAM", report["pack"],
                f"{quantity(len(sessions), 'sessão', 'sessões')} · {total} quadros examinados · hipóteses a confirmar",
                content+"</div>", links=(("Dados completos", "probe.json"), ("Rascunho de campos", "fields.json")))


class MemoryExplorer:
    def __init__(self, project, progress=print):
        self.project = project
        self.progress = progress

    def run(self, *, scenes=None, states=None, captures=None, frames=280, inputs=None):
        recordings = []
        runner = Capture(self.project, self.progress)
        for source in selection(self.project, scenes, states, captures):
            if isinstance(source, Recording):
                recordings.append(source)
                continue
            buttons = inputs if inputs is not None else default_motion(frames)
            if replay(self.project, source):
                buttons = ""
            take = Take(replace(source, original=True), frames, max(1, (frames+39)//40), buttons, wram=True)
            recordings.append(runner.record(take))
        self.progress("Correlacionando sprites, scroll e dados da WRAM…")
        report = Probe(recordings).analyze()
        report["pack"] = self.project.game.id
        folder = self.project.folder / "probes" / timestamp()
        folder.mkdir(parents=True)
        write_json(folder / "probe.json", report)
        write_json(folder / "fields.json", draft(report["rankings"]))
        index = folder / "probe.html"
        index.write_text(render(report), encoding="utf-8")
        for key, name in FIELDS.items():
            rows = report["rankings"][key]
            if rows:
                self.progress(f"{name:22} {rows[0]['hex']} · {detail(rows[0])}")
        return index


def default_motion(frames):
    if frames >= 280:
        return "-:25,right:80,right+b:35,right:30,left:50,-:20,right"
    if frames < 8:
        raise ValueError("Use pelo menos oito quadros para investigar a WRAM.")
    part = frames//8
    return f"-:{part},right:{part*3},right+b:{part},left:{part*2},-"
