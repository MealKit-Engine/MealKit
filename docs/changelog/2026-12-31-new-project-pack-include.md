## Exported games of a new project have the sample's cars (2026-12-31; not released)

- **`tools/new_project.ps1` keeps the sample's `packInclude`**: models that only the game's code names (the arena template's cars and jointed figure) were left out of the export, because the new `mealkit.project` lost that line. The exported game then drove invisible cars and logged "file not found under assets/". A project made before this gets them with `packInclude models/characters/rig_figure.glb models/props/buggy.glb models/props/buggy_wheel.glb` in `mealkit.project` (Project Settings).

Checked on Linux: a new project's pack holds the three models. Not checked: Windows PowerShell 5.1.
