"""Frame browser, timeline and a wipe between synchronized emulator images."""
import tkinter as tk
from functools import lru_cache
from time import monotonic

from PIL import Image, ImageDraw, ImageTk

from .recording import DIRECTIONS
from .review import Comparison, LABELS, thumbnail
from .sprites import Objects
from .widgets import AMBER, BG, BLUE, DIM, EDGE, FG, FONT, MINT, PANEL, SOFT, box, button, label

MODE_COLOR = {"3d": MINT, "native": BLUE, "declined": AMBER}


def checkerboard():
    image = Image.new("RGBA", (256, 224), "#1b2534")
    brush = ImageDraw.Draw(image)
    for y in range(0, 224, 8):
        for x in range(y % 16, 256, 16):
            brush.rectangle((x, y, x + 7, y + 7), fill="#263243")
    return image


class Viewer:
    def __init__(self, parent, changed):
        self.parent = parent
        self.changed = changed
        self.preview = self.recording = self.before = self.objects = None
        self.selected = []
        self.board = checkerboard()
        self.index = 0
        self.mode = "Saída"
        self.split = .5
        self.zoom = 1
        self.center = (.5, .5)
        self.rect = (0, 0, 1, 1)
        self.playing = self.pending = None
        bar = box(parent, BG)
        bar.pack(fill="x", pady=(0, 8))
        self.tabs = {}
        for tab in ("Saída", "SNES", "Dividir", "Sprites", "Antes", "Diferença"):
            self.tabs[tab] = button(bar, tab, lambda name=tab: self.set_mode(name), small=True)
            self.tabs[tab].pack(side="left", padx=(0, 3))
        self.zoom_btn = button(bar, "1×", lambda: self.set_zoom(1 if self.zoom == 4 else self.zoom * 2), small=True)
        self.zoom_btn.pack(side="right")
        self.canvas = tk.Canvas(parent, bg="#070c12", highlightthickness=0, bd=0, width=1, height=1)
        self.canvas.pack(fill="both", expand=True)
        self.canvas.bind("<Configure>", self.refresh)
        self.canvas.bind("<ButtonPress-1>", self.click)
        self.canvas.bind("<B1-Motion>", self.wipe)
        self.canvas.bind("<MouseWheel>", self.wheel)
        self.canvas.bind("<ButtonPress-3>", self.begin_pan)
        self.canvas.bind("<B3-Motion>", self.pan)
        self.canvas.bind("<Double-Button-3>", lambda _: self.set_zoom(1))
        self.hint = label(parent, "", SOFT, 13)
        self.hint.pack(fill="x", pady=(6, 2))
        self.track = tk.Canvas(parent, height=32, bg=BG, highlightthickness=0, cursor="hand2")
        self.track.pack(fill="x")
        self.track.bind("<Configure>", self.timeline)
        self.track.bind("<Button-1>", self.seek)
        self.track.bind("<B1-Motion>", self.seek)
        self.track.bind("<Motion>", self.inspect)
        self.track.bind("<Leave>", lambda _: self.hint.configure(text=self.help_text, fg=SOFT))
        controls = box(parent, BG)
        controls.pack(fill="x", pady=(3, 0))
        self.play = button(controls, "▶  Reproduzir", self.toggle, small=True)
        self.play.pack(side="left")
        button(controls, "◀", lambda: self.step(-1), small=True).pack(side="left", padx=3)
        button(controls, "▶", lambda: self.step(1), small=True).pack(side="left")
        self.position = label(controls, "", FG, 14, True)
        self.position.pack(side="left", padx=10)
        self.legend = label(controls, "", DIM, 13)
        self.legend.pack(side="right")
        self.set_mode("Saída")

    @property
    def source(self):
        """Keep the inspector, timeline and editable study on the displayed variant."""
        return self.before if self.mode == "Antes" else self.recording

    @property
    def row(self):
        return self.source.samples[self.index] if self.source else None

    def load(self, preview=None, recording=None, before=None, preview_label="Miniatura do estado"):
        self.stop()
        self.index = recording.preview_index if recording else 0
        self.cached.cache_clear()
        self.preview, self.recording, self.before = preview, recording, before
        self.preview_label = preview_label
        self.zoom, self.center = 1, (.5, .5)
        self.zoom_btn.configure(text="1×")
        self.split = .5
        self.set_mode("Saída")

    @lru_cache(maxsize=8)
    def cached(self, recording, index, native):
        return recording.image(recording.samples[index], native)

    def set_mode(self, mode):
        self.mode = mode
        active = self.recording is not None
        for name, widget in self.tabs.items():
            available = active and (name not in ("Antes", "Diferença") or self.before)
            widget.configure(state="normal" if available else "disabled",
                             bg=EDGE if name == mode else PANEL,
                             fg=MINT if name == mode else DIM)
        self.canvas.configure(cursor="sb_h_double_arrow" if mode == "Dividir" else
                              "crosshair" if mode == "Sprites" else "arrow")
        self.play.configure(state="normal" if active else "disabled")
        self.show(self.index)

    def show(self, index):
        self.index = index
        self.selected = []
        self.objects = None
        if self.recording:
            n = len(self.recording.samples)
            self.position.configure(text=f"{index+1} / {n}    ·    #{self.row['n']}")
            self.legend.configure(text="3D" if self.row["mode"] == "3d" else "SNES",
                                  fg=MODE_COLOR[self.row["mode"]])
            if self.mode == "Sprites":
                self.objects = Objects(self.recording.objects(self.row))
        else:
            self.position.configure(text=self.preview_label if self.preview else "Sem captura")
            self.legend.configure(text="")
        if self.mode == "Sprites":
            help_text = "Clique para agrupar  ·  Ctrl + clique ajusta a seleção  ·  Rodinha amplia"
        elif self.mode == "Dividir":
            help_text = "Arraste a divisão  ·  Rodinha amplia  ·  Botão direito move a imagem"
        elif self.mode == "Diferença":
            help_text = "Diferença absoluta entre A e B, ampliada 4×"
        elif self.recording:
            help_text = "←  →  navegar     Espaço  reproduzir     Rodinha  ampliar     Botão direito  mover"
        else:
            help_text = "Escolha uma cena e clique em Capturar para inspecionar os quadros."
        self.help_text = help_text
        self.hint.configure(text=help_text)
        self.paint()
        self.timeline()
        self.changed(self)

    def stop(self):
        if self.playing is not None:
            self.parent.after_cancel(self.playing)
            self.playing = None
        self.play.configure(text="▶  Reproduzir")

    def step(self, offset):
        self.stop()
        if self.recording:
            self.show((self.index + offset) % len(self.recording.samples))

    def toggle(self):
        if self.playing is not None:
            self.stop()
        elif self.recording:
            self.play.configure(text="Ⅱ  Pausar")
            self.tick()

    def tick(self):
        start = monotonic()
        self.show((self.index + 1) % len(self.recording.samples))
        duration = min(500, max(55, round(self.recording.data["stride"] * 1000 / 60)))
        self.playing = self.parent.after(max(1, duration - int(1000 * (monotonic() - start))), self.tick)

    def timeline(self, event=None):
        bar = self.track
        bar.delete("all")
        w = max(1, bar.winfo_width() - 10)
        if not self.recording:
            bar.create_rectangle(5, 13, w+5, 16, fill=EDGE, width=0)
            return
        frames = self.source.frames
        start = frames[0]["n"]

        def pos(number):
            return 5 + (number - start) * w / max(1, len(frames) - 1)

        for span in self.source.summary["ranges"]:
            x = pos(span["first"])
            bar.create_rectangle(x, 12, max(x + 1, pos(span["last"]+1)), 19,
                                 fill=MODE_COLOR[span["mode"]], width=0)
        for sample in self.source.samples:
            x = pos(sample["n"])
            bar.create_line(x, 21, x, 25, fill=SOFT)
        for kind in ("brief_gaps", "brief_turns"):
            for number in self.source.summary.get(kind, []):
                x = pos(number)
                bar.create_polygon(x-4, 4, x+4, 4, x, 11, fill=AMBER)
        x = pos(self.row["n"])
        bar.create_rectangle(x-2, 5, x+2, 25, fill=FG, width=0)
        bar.create_polygon(x-5, 3, x+5, 3, x, 9, fill=FG)

    def inspect(self, event):
        if not self.recording:
            return
        frames = self.source.frames
        n = round((event.x-5) * (len(frames)-1) / max(1, self.track.winfo_width()-10))
        row = frames[max(0, min(n, len(frames)-1))]
        details = [f"#{row['n']}", LABELS[row["mode"]]]
        if "hero" in row:
            hero = row["hero"]
            details.append(f"{DIRECTIONS[hero['direction']]}  ({hero['x']}, {hero['y']})")
        details.extend(f"{k} {v}" for k, v in list(row.get("fields", {}).items())[:2])
        if row["n"] in self.source.summary.get("brief_turns", []):
            details.append("Inversão breve")
        elif row["n"] in self.source.summary.get("brief_gaps", []):
            details.append("Pausa no 3D")
        self.hint.configure(text="    ·    ".join(details), fg=FG)

    def seek(self, event):
        if not self.recording:
            return
        self.stop()
        start = self.recording.frames[0]["n"]
        n = start + (event.x-5) * (len(self.recording.frames)-1) / max(1, self.track.winfo_width()-10)
        rows = self.recording.samples
        i = min(range(len(rows)), key=lambda j: abs(rows[j]["n"] - n))
        if i != self.index:
            self.show(i)

    def wheel(self, event):
        zoom = min(4, self.zoom * 2) if event.delta > 0 else max(1, self.zoom // 2)
        if zoom != self.zoom:
            x, y, w, h = self.rect
            u, v = (event.x - x) / w, (event.y - y) / h
            self.center = (u - (event.x - self.canvas.winfo_width()/2) * self.zoom / (w * zoom),
                           v - (event.y - self.canvas.winfo_height()/2) * self.zoom / (h * zoom))
            self.set_zoom(zoom)

    def set_zoom(self, zoom):
        self.zoom = zoom
        if self.zoom == 1:
            self.center = (.5, .5)
        self.zoom_btn.configure(text=f"{self.zoom}×")
        self.refresh()

    def begin_pan(self, event):
        self.anchor = (event.x, event.y, *self.center)

    def pan(self, event):
        if self.zoom == 1 or not hasattr(self, "anchor"):
            return
        x, y, u, v = self.anchor
        self.center = (u + (x-event.x)/self.rect[2], v + (y-event.y)/self.rect[3])
        self.refresh()

    def click(self, event):
        self.canvas.focus_set()
        if self.mode == "Sprites" and self.objects:
            self.stop()
            x, y, w, h = self.rect
            picked = self.objects.pick(int((event.x-x)*256/w), int((event.y-y)*224/h))
            if picked and event.state & 4:
                slots = set(self.selected)
                slots.symmetric_difference_update({picked})
                self.selected = sorted(slots, key=lambda s: s.slot)
            else:
                self.selected = self.objects.group(picked) if picked else []
            self.paint()
            self.changed(self)
        else:
            self.wipe(event)

    def wipe(self, event):
        if self.mode == "Dividir":
            self.split = max(0, min(1, event.x / max(1, self.canvas.winfo_width())))
            self.refresh()

    def refresh(self, event=None):
        if self.pending is None:
            self.pending = self.parent.after(16, self.paint)

    def _region(self, image, area, size):
        if self.zoom == 1:
            return thumbnail(image, size)
        left, top, right, bottom = area
        crop = (left*image.width, top*image.height, right*image.width, bottom*image.height)
        return image.resize(size, Image.Resampling.NEAREST if image.width <= 512 else Image.Resampling.BILINEAR,
                            box=crop)

    def paint(self):
        if self.pending is not None:
            self.parent.after_cancel(self.pending)
            self.pending = None
        cv = self.canvas
        cv.delete("all")
        cw, ch = cv.winfo_width(), cv.winfo_height()
        if cw < 8 or ch < 8:
            return
        if not self.recording and self.preview is None:
            cv.create_text(cw//2, ch//2-16, text="Início da ROM", fill=FG, font=(FONT, -23, "bold"))
            cv.create_text(cw//2, ch//2+18, text="Jogue ou capture a partir do primeiro quadro.",
                           fill=DIM, font=(FONT, -14))
            return
        scale = min(cw / 256, ch / 224) * self.zoom
        w, h = round(256 * scale), round(224 * scale)
        x = round(max(min(0, cw-w), min(cw/2 - w*self.center[0], 0))) if w > cw else (cw-w)//2
        y = round(max(min(0, ch-h), min(ch/2 - h*self.center[1], 0))) if h > ch else (ch-h)//2
        self.rect = x, y, w, h
        self.center = ((cw/2-x)/w, (ch/2-y)/h)
        left, top = max(0, x), max(0, y)
        right, bottom = min(cw, x+w), min(ch, y+h)
        region = ((left-x)/w, (top-y)/h, (right-x)/w, (bottom-y)/h)
        size = right-left, bottom-top
        if not self.recording:
            original = self.preview
        elif self.mode == "Sprites":
            original = Image.alpha_composite(self.board, self.objects.compose())
        elif self.mode == "Diferença":
            original = Comparison.difference(self.cached(self.before, self.index, False),
                                             self.cached(self.recording, self.index, False))
            original = original.point(lambda v: min(v*4, 255))
        else:
            original = self.cached(self.source, self.index, self.mode == "SNES")
        output = self._region(original, region, size)
        if self.mode == "Dividir":
            split = max(left, min(right, round(cw*self.split)))
            other = self.cached(self.before or self.recording, self.index, self.before is None)
            output.paste(self._region(other, region, size).crop((0, 0, split-left, size[1])), (0, 0))
        self.photo = ImageTk.PhotoImage(output)
        cv.create_image(left, top, anchor="nw", image=self.photo)
        if self.mode == "Dividir":
            cv.create_line(split, top, split, bottom, fill=FG, width=2)
            cv.create_oval(split-12, ch/2-12, split+12, ch/2+12, fill=BG, outline=FG, width=2)
            cv.create_text(split, ch/2, text="↔", font=(FONT, -16, "bold"), fill=FG)
            for xpos, text in ((left+36, "A" if self.before else "SNES"),
                               (right-36, "B" if self.before else ("3D" if self.row["mode"] == "3d" else "SNES"))):
                cv.create_rectangle(xpos-26, top+10, xpos+26, top+34, fill=BG, width=0)
                cv.create_text(xpos, top+22, text=text, fill=FG, font=(FONT, -13, "bold"))
        if self.mode == "Sprites" and self.objects:
            for s in self.objects.visible:
                selected = s in self.selected
                cv.create_rectangle(x+s.x*scale, y+s.y*scale, x+(s.x+s.width)*scale, y+(s.y+s.height)*scale,
                                    outline=MINT if selected else "#7186a5", width=2 if selected else 1)
                if selected and self.zoom >= 2:
                    cv.create_text(x+s.x*scale+3, y+s.y*scale+3, text=str(s.slot), fill=MINT,
                                   anchor="nw", font=(FONT, -12, "bold"))
