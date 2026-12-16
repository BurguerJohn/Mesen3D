"""Static offline contact sheet with accessible filters. No external resources."""
from html import escape

from .review import LABELS

STYLE = """
* { box-sizing:border-box }
:root { color-scheme:dark; --mint:#62e8c3; --muted:#a7b8ce; --edge:#2d3d51; --panel:#151e2b }
body { background:#0c1119; color:#f3f7ff; font:15px/1.5 'Segoe UI',sans-serif; margin:0 }
.wrap { max-width:1432px; margin:auto; padding:32px clamp(16px,4vw,60px) }
header, nav, h2, .info { display:flex; gap:12px; align-items:center; justify-content:space-between }
header { color:var(--mint); font-weight:700; letter-spacing:1px }
a { color:var(--muted); letter-spacing:0 }
a:hover { color:var(--mint) }
h1 { font-size:clamp(24px,3vw,36px); letter-spacing:-.7px; margin:18px 0 0 }
p { color:var(--muted); margin:4px 0 24px }
input { position:absolute; opacity:0; width:1px; height:1px }
label { display:inline-block; cursor:pointer; font-weight:600; font-size:14px; background:var(--panel);
        margin:0 6px 10px 0; padding:7px 13px; border:1px solid var(--edge); border-radius:20px }
input:checked + label { color:#072321; background:var(--mint); border-color:transparent }
input:focus-visible + label, label:hover { outline:2px solid #eef4ff }
main { display:grid; grid-template-columns:repeat(auto-fill,minmax(min(282px,100%),1fr)); gap:20px; margin:10px 0 28px }
article { background:var(--panel); border-radius:12px; overflow:hidden; align-self:start; border:1px solid var(--edge) }
img { width:100%; display:block; background:#090d12; aspect-ratio:8/7 }
.bar { height:5px; display:flex; gap:1px; background:#090d12 }
.g3d { background:var(--mint) } .native { background:#81aaff } .declined { background:#ffbe70 }
h2 { font-size:19px; line-height:1.25; margin:14px 15px 6px; overflow-wrap:anywhere }
h2 small { color:var(--mint); font-size:13px; flex:none; font-weight:600 }
article[data-k=native] small { color:#81aaff }
article[data-k=start] small { color:#bbd5ff }
article:is([data-k=inspect],[data-k=transition]) small { color:#ffbe70 }
article[data-k=error] small { color:#ff9093 }
.info { font-size:14px; color:var(--muted); padding:0 15px 13px }
details, pre { color:#c4d3e7; font-size:14px; margin:0 15px 14px; border-top:1px solid var(--edge); padding-top:9px }
pre { white-space:pre-wrap; overflow-wrap:anywhere } summary { cursor:pointer; font-weight:600 }
footer { border-top:1px solid var(--edge); padding-top:18px; font-size:14px; line-height:1.8; color:var(--muted) }
"""


def card(row, total, kinds):
    scene, kind = escape(row["scene"]), row["kind"]
    title = f'<h2>{scene}<small>{kinds[kind]}</small></h2>'
    if kind == "error":
        return f'<article data-k="error">{title}<pre>{escape(row["error"])}</pre></article>'
    runs, lines = [], []
    for run in row["ranges"]:
        key = run["mode"]
        name = "g3d" if key == "3d" else key
        label = f'{run["first"]}–{run["last"]} · {LABELS[key]}'
        runs.append(f'<i class="{name}" style="flex:{run["length"]}" title="{label}"></i>')
        lines.append(label)
    for key, text in (("brief_gaps", "Interrupção"), ("brief_turns", "Inversão")):
        lines.extend(f'{text} · #{n}' for n in row[key])
    if row.get("black_native"):
        lines.append(f'Quadros com tela preta no SNES · {row["black_native"]}')
    if "initial_counts" in row:
        lines.append(f'Prévia escura · medição ampliada com intervalo {row["stride"]}')
    total = row.get("frames", total)
    count = row["counts"]["3d"]
    ms = f'{row["median_ms"]:.2f} ms' if count else "SNES"
    return f"""<article data-k="{kind}">
    <img loading="lazy" src="preview-{scene}.png" alt="{scene}, quadro {row['preview']}">
    <div class="bar">{''.join(runs)}</div>{title}
    <div class="info"><span>{count}/{total} em 3D</span><span>#{row['preview']}</span><span>{ms}</span></div>
    <details><summary>Ver quadros</summary>{'<br>'.join(lines)}</details></article>"""


def render(report, kinds):
    data, totals = report.data, report.totals
    stamp = data["date"]
    date = f"{stamp[6:8]}/{stamp[4:6]}/{stamp[:4]} às {stamp[9:11]}:{stamp[11:13]}"
    version = "Instalada" if data["variant"] == "installed" else "Teste " + escape(data["variant"])
    title = escape(data["title"])
    longer = sum("initial_counts" in row for row in report.rows)
    note = f' &nbsp; · &nbsp; {longer} com medição ampliada para 180 quadros' if longer else ""
    controls, rules = [], []
    for key, name in {"all": "Todas", **kinds}.items():
        count = len(report.rows) if key == "all" else totals[key]
        if not count:
            continue
        checked = "checked" if key == "all" else ""
        controls.append(f'<input id="f-{key}" type="radio" name="kind" {checked}>'
                        f'<label for="f-{key}">{name} · {count}</label>')
        if not checked:
            rules.append(f'#f-{key}:checked ~ main article:not([data-k="{key}"]) {{ display:none }}')
    cards = "".join(card(row, data["frames"], kinds) for row in report.rows)
    return f"""<!doctype html>
<html lang="pt-BR"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Mesen3D · {title}</title><style>{STYLE}{''.join(rules)}</style></head>
<body><div class="wrap">
<header>MESEN3D &nbsp; / &nbsp; CENAS<nav><a href="audit.csv">CSV</a><a href="audit.json">JSON</a></nav></header>
<h1>{title}</h1>
<p>{date} &nbsp; · &nbsp; {version} &nbsp; · &nbsp; {data["frames"]} quadros por cena &nbsp; · &nbsp;
Intervalo de amostragem {data["stride"]}{note}</p>
{''.join(controls)}
<main>{cards}</main>
<footer>Verde indica 3D, azul indica SNES e laranja marca o retorno do renderizador ao SNES.
A barra representa todos os quadros. O tempo indicado é a mediana de renderização em 3D.<br>
Revise interrupções e inversões breves no Estúdio. A carga do estado, os menus e as transições podem usar imagens
do SNES. Cada amostra descreve somente o trecho medido.</footer>
</div></body></html>"""
