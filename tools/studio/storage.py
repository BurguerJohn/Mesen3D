"""Read-only by default. A deletion unit is a child of a known workspace category."""
from collections import Counter, defaultdict
from dataclasses import dataclass
from pathlib import Path
import re
import shutil
import stat

from launcher.catalog import PACK_ID, Pack
from .project import read_json

PACK_CATEGORIES = ("legacy", "takes", "studio/captures", "studio/builds", "studio/audits",
                   "studio/poses", "studio/probes", "studio/videos", "studio/turnarounds", "studio/previews")
CATEGORIES = (*PACK_CATEGORIES, "studio/phases")


@dataclass(frozen=True)
class Entry:
    path: Path
    category: str
    size: int
    protected: bool


def redirected(path):
    attributes = getattr(path.lstat(), "st_file_attributes", 0)
    return path.is_symlink() or bool(attributes & stat.FILE_ATTRIBUTE_REPARSE_POINT)


def measure(path):
    """Never follow directory junctions, including those inside a take."""
    pending, size, preserve = [path], 0, False
    while pending:
        item = pending.pop()
        if redirected(item):
            preserve = True
        elif item.is_dir():
            pending.extend(item.iterdir())
        else:
            size += item.stat().st_size
            if re.search(r"\.blend(?:\d+|@)?$|\.(?:glb|fbx)$", item.name, re.I):
                preserve = True
    return size, preserve


class Workspace:
    def __init__(self, root, pack=None):
        self.base = root / "work"
        if pack and not PACK_ID.fullmatch(pack):
            raise ValueError("Identificador de pack inválido.")
        self.pack = pack

    @staticmethod
    def _dependencies(entries):
        """Keep both halves of A/B and the build needed to reopen a study."""
        related = defaultdict(set)
        protected = {entry.path for entry in entries if entry.protected}
        captures = {e.path for e in entries if e.category == "studio/captures"}
        for path in captures:
            if redirected(path):
                continue
            try:
                report = path / "report.json"
                if report.is_file() and not redirected(report):
                    variant = str(read_json(report).get("variant", ""))
                    if re.fullmatch(r"\d{8}-\d{6}-\d{6}", variant):
                        related[path].add(path.parent.parent / "builds" / variant)
                comparison = path / "comparison.json"
                if comparison.is_file() and not redirected(comparison):
                    other = path.parent / str(read_json(comparison).get("before", ""))
                    if other in captures:
                        related[path].add(other)
                        related[other].add(path)
            except (AttributeError, OSError, ValueError):
                protected.add(path)
        pending = list(protected)
        while pending:
            dependencies = related[pending.pop()] - protected
            pending.extend(dependencies)
            protected.update(dependencies)
        return protected

    def scan(self):
        if not self.base.exists():
            return []
        if redirected(self.base):
            raise ValueError("A pasta work é um redirecionamento.")
        rows = []

        def add(path, category):
            size, preserve = measure(path)
            rows.append(Entry(path, category, size, preserve or category not in CATEGORIES))

        for pack in self.base.iterdir():
            if self.pack and pack.name != self.pack:
                continue
            if redirected(pack) or not pack.is_dir():
                add(pack, "outros")
                continue
            if pack.name == "studio":
                for folder in pack.iterdir():
                    if (re.fullmatch(r"phase-\d{8}-\d{4}", folder.name)
                            and not redirected(folder) and folder.is_dir()):
                        for unit in folder.iterdir():
                            add(unit, "work/studio" if unit.name == "baseline" else "studio/phases")
                    else:
                        add(folder, "work/studio")
                continue
            manifest = self.base.parent / "packs" / pack.name / "pack.json"
            try:
                if redirected(manifest.parent) or redirected(manifest):
                    raise ValueError("Manifesto redirecionado.")
                Pack.read(manifest)
            except (OSError, ValueError):
                add(pack, "work/outros")
                continue
            for child in pack.iterdir():
                if child.name == "studio" and not redirected(child) and child.is_dir():
                    categories = [(p, "studio/" + p.name) for p in child.iterdir()]
                else:
                    categories = [(child, child.name)]
                for folder, name in categories:
                    if name in PACK_CATEGORIES and not redirected(folder) and folder.is_dir():
                        for unit in folder.iterdir():
                            add(unit, name)
                    else:
                        add(folder, name if name not in CATEGORIES and folder.is_dir() else "outros")
        protected = self._dependencies(rows)
        return [Entry(e.path, e.category, e.size, e.path in protected) for e in rows]

    def clean(self, categories=(), *, apply=False, progress=print):
        chosen = set(categories)
        if chosen - set(CATEGORIES) or (apply and not chosen):
            raise ValueError("Para remover, indique --apply e uma ou mais categorias permitidas.")
        entries = self.scan()
        usage, kept, plans = Counter(), Counter(), []
        for entry in entries:
            usage[entry.category] += entry.size
            if entry.protected:
                kept[entry.category] += entry.size
            elif entry.category in chosen:
                plans.append(entry)
        progress("Categoria                      Total em MiB    Protegido em MiB")
        for key, amount in sorted(usage.items(), key=lambda row: -row[1]):
            progress(f"{key:30} {amount/2**20:12.2f} {kept[key]/2**20:18.2f}")
        total = sum(e.size for e in plans)
        progress(f"Total {sum(usage.values())/2**20:.2f} MiB · seleção {len(plans)} itens, {total/2**20:.2f} MiB")
        if not apply:
            progress("Somente leitura. Para remover use --apply com --category.")
            return entries
        # Recheck before the first removal. Abort if another tool has just saved a study.
        fresh = {e.path: e for e in self.scan()}
        for entry in plans:
            path = entry.path
            if (fresh.get(path) != entry or path.resolve() != self.base.resolve() / path.relative_to(self.base)
                    or path.resolve() == self.base.resolve() or redirected(path)):
                raise ValueError(f"Conteúdo mudou durante a análise: {path}. Repita a simulação.")
        for entry in plans:
            path = entry.path
            if measure(path) != (entry.size, False):
                raise ValueError(f"Conteúdo protegido ou modificado: {path}")
            if path.is_dir():
                shutil.rmtree(path)
            else:
                path.unlink()
            progress(f"Removido {path.relative_to(self.base)}")
        return entries
