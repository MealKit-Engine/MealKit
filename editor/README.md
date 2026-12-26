# MkEditor

This folder is MkEditor, the general-purpose editor of MealKit: scenes, game code, tuning, tables, play testing and builds.

- **Users** get it with every engine that MkManager installs, and open it from there. How to use it is in the manual (repository `MealKit-Docs`, `manual/editor.md`).
- **Build**: `build.bat Editor` in the engine folder (Linux: `pwsh tools/build.ps1 Editor`) makes `build/<os>/Editor/bin/MkEditor`.
- **Start**: `editor.bat` or `editor.sh` in the engine folder. Without a project it shows the start screen; `--project <folder>` opens one.

It is in the engine's repository because it runs the engine itself: it loads `mealkit.dll` and the game's code, and the three must be from the same version. It is never part of a game.

| Path | What it is |
|---|---|
| `CMakeLists.txt` | the `mealkit_editor` library and the `MkEditor` program |
| `src/mealkit/editor/` | `app/` (main, window, menus), `project/`, `builds/`, `play/`, `assets/`, `panels/`, `widgets/` |
| `include/mealkit/editor/` | what panels of other modules use |
| `res/` | icon, made by `tools/make_editor_icon.py` |
| `tests/` | unit tests, built into `mealkit_tests` |
| `module.txt` | which engine modules the editor may use (`tools/check_modules.ps1`) |

A panel about one engine module (sound, UI, tables, effects, look dev) lives in that module: `modules/<name>/editor/`. UI text is translated in `engine/res/strings/ko.txt`.
