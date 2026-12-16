"""Offline HTML shared by the pose catalog and the memory explorer."""
from html import escape

STYLE = """
:root{color-scheme:dark;--tint:#89ecd1;--hint:#abbcd3;--border:#32415a}
*{box-sizing:border-box}body{margin:0;background:#101828;color:#eef3ff;font:16px/1.5 "Segoe UI",sans-serif}
main{max-width:1380px;margin:auto;padding:36px clamp(15px,4vw,60px) 72px}
header{margin:0 0 28px;border-bottom:1px solid var(--border);padding-bottom:22px}
h1{font-size:clamp(28px,4vw,44px);line-height:1.1;margin:10px 0}
h2,h3,p{margin:6px 0}h2{font-size:21px}h3{font-size:17px}a,b,summary{color:var(--tint)}
a{margin-right:1em;text-decoration-thickness:1px;text-underline-offset:.2em}
.top{color:var(--tint);letter-spacing:.12em;text-transform:uppercase;font-size:12px;font-weight:700}
small,p{color:var(--hint)}code{font-family:Consolas,monospace;font-size:15px}
.grid{display:grid;grid-template-columns:repeat(auto-fill,minmax(min(340px,100%),1fr));gap:16px;margin-top:20px}
article{background:#192539;border:1px solid var(--border);border-radius:12px;padding:16px;overflow-wrap:anywhere}
article:hover{border-color:#548379}small{font-size:13px}.warn{color:#ffc58b}summary{cursor:pointer}
table{border-collapse:collapse;width:100%;font-variant-numeric:tabular-nums}
th,td{text-align:left;border-bottom:1px solid var(--border);padding:6px}
th{font-weight:400;color:var(--hint);font-size:13px}
"""


def quantity(count, unit, plural=None):
    word = unit if count == 1 else plural or unit + "s"
    return f"{count} {word}"


def page(title, pack, subtitle, content, *, style="", links=()):
    nav = "".join(f'<a href="{escape(path)}">{escape(name)}</a>' for name, path in links)
    return f"""<!doctype html><html lang="pt-BR"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>{escape(title)} · {escape(pack)}</title><style>{STYLE}{style}</style></head>
<body><main><header><div class="top">Mesen3D &nbsp; / &nbsp; {escape(pack)}</div>
<h1>{escape(title)}</h1><p>{escape(subtitle)}</p><nav>{nav}</nav></header>
{content}</main></body></html>"""
