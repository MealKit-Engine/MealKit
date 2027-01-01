## New projects: language, settings, title (2027-01-01)

- **`tools/new_project.ps1`**: writes `language` into `mealkit.project`: `-Language`, else the sample's, else this PC's when the template has texts in it, else English. Existing projects keep the engine's default (Korean without the line).
- A project made from a sample (`arena`, `coop`, `racing`, your own repo) keeps the sample's project settings (`photoMode`, `navmesh.*`, `game.*` and the rest), not only `scene` and `packInclude`.
- The window and the title screen show the project's name instead of the sample's (`game.title` in every `assets/strings/<language>.txt`).
- **`tools/kit.ps1`** warns when a kit brings conversations or quests and the project's code draws none.
