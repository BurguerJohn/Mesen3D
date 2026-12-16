"""Offline catalog. No remote fonts, libraries, image requests or live server."""
from html import escape

from .reports import page, quantity

FLAGS = {
    "no_3d": "Sem 3D", "abrupt_turn": "Inversão breve", "unknown_pose": "Pose sem correspondência",
    "invisible": "Sprite invisível", "no_sample": "Sem amostra", "offscreen": "Fora da câmera 3D",
}

STYLE = """
.pair{display:grid;grid-template-columns:1fr 1fr;gap:5px;margin:10px 0}
figure{margin:0;display:grid;text-align:center;background:#111a2a;border-radius:7px;overflow:hidden}
figcaption{font-size:12px;color:var(--hint);padding:6px 0}
figure div{display:grid;place-items:center;aspect-ratio:1;min-width:0;overflow:hidden;
 background:repeating-conic-gradient(#29384c 0% 25%,#243145 0% 50%) 50% / 22px 22px}
figure img{width:100%;height:100%;object-fit:contain;min-height:0}
figure:first-child img{width:80%;height:80%;image-rendering:pixelated}
input,select{margin:3px 6px 3px 0;padding:9px;background:#192539;border:1px solid var(--border);
border-radius:7px;color:inherit;font:inherit;max-width:100%}
span.warn{font-size:12px;background:#412f30;padding:3px 6px;margin:4px 3px 0 0;
display:inline-block;border-radius:4px}details{margin-top:8px;font-size:14px}
.count{font-variant-numeric:tabular-nums;float:right;font-size:14px;color:var(--tint)}
"""

FILTER = """
<script>
const find = document.querySelector('input'), type = document.querySelector('select');
function filter() {
 let n = 0;
 for(const card of document.querySelectorAll('article')) {
   const visible = card.textContent.toLowerCase().includes(find.value.toLowerCase()) &&
      (!type.value || card.dataset.flags.split(' ').includes(type.value));
   card.hidden = !visible;
   if (visible) n++;
 }
 document.querySelector('output').textContent = n === 1 ? '1 visível' : n + ' visíveis';
}
find.addEventListener('input',filter);
type.addEventListener('change',filter);
filter();
</script>
"""


def label(value):
    return "—" if value is None else escape(str(value))


def card(pose):
    flags = " ".join(pose["flags"])
    title = (f'<span class=count>{quantity(pose["occurrences"], "quadro")}</span>'
             f'<h2>Pose {label(pose["pose_id"])}</h2>'
             f'<small>Ação {label(pose["action_id"])} &nbsp; / &nbsp; Sala {label(pose["room"])}</small>')
    first = pose["sources"][0]
    scene = escape(pose.get("scene", first["scene"]))
    frame = pose.get("frame", first["first"])
    images = ""
    for key, name in (("snes", "SNES · OBJ"), ("render", "Render 3D")):
        path = pose.get(key)
        img = (f'<img loading="lazy" src="{escape(path)}" alt="{name} · {scene} · {frame}">'
               if path else '<small>Indisponível</small>')
        images += f"<figure><div>{img}</div><figcaption>{name}</figcaption></figure>"
    tags = "".join(f'<span class=warn>{FLAGS[k]} · {n}</span>' for k, n in pose["flags"].items())
    origins = "".join(f'<p>{escape(s["scene"])} · desde #{s["first"]} · {s["count"]}×</p>'
                      for s in pose["sources"])
    return f"""<article data-flags="{escape(flags)}">{title}<div class=pair>{images}</div>
    <b>{scene}</b> &nbsp; #{frame} <small> · {quantity(pose["samples"], "amostra")}</small>
    <div>{tags}</div><details><summary>Ocorrências</summary>{origins}</details></article>"""


def render(report):
    controls = '<input type="search" aria-label="Filtrar poses" placeholder="Cena, pose ou sala">'
    controls += '<select aria-label="Alerta"><option value="">Todos os alertas</option>'
    controls += "".join(f'<option value="{k}">{label(v)}</option>' for k, v in FLAGS.items())
    controls += '</select><output></output>'
    content = controls + '<div class="grid">' + "".join(map(card, report["poses"])) + "</div>"
    totals = (quantity(len(report["poses"]), "combinação", "combinações"),
              quantity(report["frames"], "quadro"),
              quantity(len(report["sessions"]), "sessão", "sessões"))
    return page("Catálogo de poses", report["pack"],
                " · ".join(totals) + ". Cada par mostra o mesmo quadro.",
                content+FILTER, style=STYLE, links=(("Dados em JSON", "poses.json"),))
