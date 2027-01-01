# LuauTrial

A game project made with the [MealKit engine](/home/user/MealKit/README.md).
The engine and editor are in `/home/user/MealKit`; this folder holds only **game code, assets, and build output**.

## Folders

| Folder/file | What |
|---|---|
| `mealkit.project` | Project settings: name, engine location (`engine`), start scene (`scene`), game items (`game.*`). Edited in the editor via [File] > [Project Settings] |
| `source/` | Game code. `sim/` (deterministic game rules, checked by SimCheck at build time), `view/` (camera, controls, drawing), `app/` (`GameSession` runs a game, `main.cpp` the shipping exe (one line `MEALKIT_GAME_MAIN`, the rest is the engine), `GameModule.cpp` the DLL entry point for the editor) |
| `assets/` | **Only what ships.** Directly under it, only kind folders (`scenes/ prefabs/ models/ materials/ textures/ sounds/ voices/ effects/ ui/ fonts/ tables/ strings/ lut/ probes/ terrain/ animation/ cutscenes/ dialogue/ navmesh/`) and fixed files (`game.tuning`, `view.tuning`, `input.bindings`, `game.feedback`, `sounds.events`). Subfolders inside kind folders are free |
| `art/` | External tool sources (`.blend`, Penpot, PSD, sound projects). Not included in shipping or the content hash |
| `modules/` | Modules the game uses: engine modules (`module.txt` with `type engine`, built into the game) and source modules, added and updated with `/home/user/MealKit/tools/module.ps1` |
| `third_party/` | External libraries the game uses. Each `<lib>/` has the original `LICENSE` and a `mealkit.txt` (name, version, license, licenseFile, source, usedIn, kept). Can't be used in `sim/` |
| `build/<os>/Editor/` | Game code `LuauTrial_game.dll` loaded by the editor |
| `build/<os>/Release/` | Shipping `LuauTrial.exe` (determinism tests, running directly) |
| `export/<os>/LuauTrial/` | **The shipping build.** Give this whole folder to friends or upload it to Steam |

## Workflow

1. Open the project in MkManager, or on Windows with `editor.bat` (the engine's MkEditor opens it). The first time, wait a moment while game code builds.
   Running the engine editor by itself shows the **project manager**, where you can pick a recent project.
2. Open this folder in VS Code and edit game code **with the editor left open**. Other editors that use clangd (Zed, Neovim, CLion, ...) read `.clangd` and need no setup; all of them need one Editor build first for `build/compile_commands.json` (copied from `build/<os>/Editor`). Visual Studio and CLion open the folder through `CMakePresets.json` (Editor/Release/Debug, same `build/windows/<config>` folders as `build.bat`); still run `build.bat Editor` once, since it builds the engine's editor first.
3. `Ctrl+Shift+B` (build game code) → the editor detects the new DLL and **swaps it in automatically** (hot reload). Pressing `Ctrl+R` in the editor works too.
   The scene, camera, and selection stay as they are. During play, it switches after stopping.
4. Scene editing and `F5` play happen in the editor. During editor play, the same game code runs as a DLL.
5. **Shipping build**: editor `Build → Shipping Build` (`Ctrl+B`) or `build.bat Export` (Linux: `pwsh build.ps1 Export`, the same for every `build.bat` here; programs have no `.exe` there) → `export/<os>/LuauTrial/`.
6. Checking multiplayer: `powershell -ExecutionPolicy Bypass -File "/home/user/MealKit/tools/mp_test.ps1" -Clients 3 -Ticks 900 -Exe build/<os>/Release/bin/LuauTrial.exe` (must PASS; `pwsh -File` on Linux). The VS Code launch configurations `Game Host (Release)` and `Game Join 127.0.0.1 (Release)` (written by `tools/ide.ps1`) start two peers by hand.
7. Debugging: VS Code `F5` → `Editor (debug game code)` sets breakpoints in game code inside the editor.

## Rules

- `source/sim/` is lockstep deterministic code. Follow "Determinism rules" in the engine's `docs/CODING_MODEL.md` (no CRT trig functions, only `Pcg32`, fixed iteration order, new state into `hash()`).
- Multiplayer connects only when every player has **the same exe, the same scene, and the same model files**. Share the whole shipping folder.
- The Steam app ID is `STEAM_APP_ID` in `CMakeLists.txt` (default 480 = Valve's test app). With your own app ID, `steam_appid.txt` isn't put in the shipping folder (Steam launches it).
- Engine changes are made in the engine folder (`/home/user/MealKit`). When the engine changes, the editor rebuilds game code.
- The engine decides the folder layout. `/home/user/MealKit/tools/check_layout.ps1 -Project .` finds misplaced files (Export fails with the same check), and the editor warns when opening the project.
