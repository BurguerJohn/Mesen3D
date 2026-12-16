Local drafts, Blender files, scratch builds and captures belong here. Git ignores everything except this guide.

The local [studio](../tools/studio/README.md) stores per-cartridge captures, Blender studies and test builds under `<pack-id>/studio/`. Keep `demos/`, `studio/test-saves/` and any studies you are editing. A capture refers to the build that produced it. Shared disposable player copies and compiled development tools use `work/studio/`.

Use `python -m tools.studio clean` for a read-only size report. Preview a category with `--category studio/captures --dry-run`. Deletion requires an explicit category and `--apply`. The tool protects unfinished studies, their associated builds, saves and backups. Keep `studio/backups/` for installation rollback and `studio/model-backups/` for previous editable models.
