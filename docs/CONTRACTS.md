# MealKit contracts

What a game made with MealKit can rely on when it updates the engine. Scope decided in `docs/DECISIONS.md` 2026-11-03 ("Contract freeze scope"); the review is in `docs/CHANGELOG.md` "v0.9.0" and "Contract freeze review item 1"~"4".
MealKit is a 0.x beta until 1.0, the official release (`docs/DECISIONS.md` 2027-01-01). These contracts hold across PATCH versions (0.9.x → 0.9.y). Breaking any of them needs a `docs/DECISIONS.md` row, a migration in `tools\upgrade_project.ps1` and a MINOR bump (0.9 → 0.10), per `docs/ROADMAP.md` "Versions".

## Game API: public headers, source compatible

- The headers in `engine/public_headers.txt` are the game API. A game that builds on one version builds on every later PATCH of the same MINOR after a rebuild.
- Types and functions those headers declare are public, also when they come from a header that isn't listed.
- Binary compatibility isn't promised: game libraries are rebuilt for each engine version (the editor refuses a game DLL with another `kApiVersion`).
- Every other engine header is internal. `tools\check_public_headers.ps1` (check.ps1) fails when samples, templates or source modules include one; `-Path <folder>` checks a game project.
- A PATCH may add headers to the list, add functions and fields, and add virtual functions with a default body to `game::GameInstance`. It doesn't remove or rename, change signatures or change what an existing call means.
- The shape a game writes: `GameSession` derives from `game::SimulationGame<World>` (`game/SimulationGame.h`) and writes `start`, `stop`, `update`, `buildFrame` (optionally `lobby`, `menus`, `debugUi`); `app/main.cpp` is `MEALKIT_GAME_MAIN`, `app/Headless.cpp` is `MEALKIT_HEADLESS_GAME`, the editor library is `MEALKIT_GAME_MODULE`.

## Files

Every text format starts with `@format <kind> <N>` after its comment header (no line = version 1, `core/TextFormat.h`). A reader skips unknown keys of a newer version with a warning and migrates older versions. Within a MINOR a format only gains keys, or a new `N` that still reads every older file.

| File | Format line | Version at the review |
|---|---|---|
| `mealkit.project` | `project` | 1 |
| `assets/game.tuning`, `assets/view.tuning` | `tuning` | 1 |
| `*.table` (rows of the same shape only) | `table` | 1 |
| `assets/input.bindings` | `bindings` | 1 (0.9.28; `tools\convert_formats.ps1` converts the old `table` file) |
| `assets/game.feedback` | `feedback` | 1 (0.9.28; was `assets/feedback.table`) |
| `assets/animation/*.anim` | `anim` | 1 (0.9.28; was `tables/animation.table`) |
| `assets/game.compose` (module composition, `docs/MODULES.md` "Composition") | `compose` | 1 (added after the review) |
| `assets/cutscenes/*.cutscene` | `cutscene` | 1 (0.9.28; was `tables/cutscenes.table`) |
| `assets/dialogue/*.dialogue` | `dialogue` | 1 (read by the `dialogue` source module) |
| `*.scene` | `scene` | 4 at the review (reads 1~3 and old `version N` lines); now 6 (`kSceneFormatVersion` in MkRender `tool/SceneFile.h`; the samples hold scenes of versions 2~5) |
| `assets/prefabs/*.prefab` | `prefab` | 2 (read by MkRender `tool/Prefab.h`) |
| `*.ui`, `theme.ui` | `ui` | 1 (a next version comes with a step in `mkui/Format.h`: older files are then rewritten in memory when read, and in place by `MkUI --convert --project <folder>`) |
| `assets/strings/<language>.txt` | `strings` | 1 |
| `assets/strings/words/<language>.txt` (bad words hidden in chat and names, `mealkit/game/WordFilter.h`) | none (one entry per line) | 1 |
| `assets/effects/*.fx` | `effect` | 2 (0.9.64; reads 1; more fields in 0.9.65; `mkfx/Effect.h` in `third_party/mkfx`) |
| `assets/terrain/*.scatter` | `scatter` | 1 |
| `tests/*.scenario` | none (version 1) | 1 |
| `mealkit-tool.txt` (tool manifest) | `tool` | 1 |
| `module.txt` with `type engine` (engine module manifest, same format as source modules) | `module` | 1 |
| `modules.lock` (engine) | `module-lock` | 1 |
| `assets/sounds.events` | `audio-events` | owned by MkAudio, versioned by MealKit-Contract (`docs/CONTRACT.md` in that repo, `<workspace>/tools/MealKit-Contract`) |

**Player-side files** live on players' PCs and outlive game versions, so they are kept the same way, and a MINOR that changes one still reads the old version:

| File (in the user folder) | Version |
|---|---|
| `saves/<name>.save` | the game's own save version (first line `# MealKit save <N>`, `game::readSave` migrate) |
| `settings.ini` | `settings` 1 |
| `input.bindings` (keys the player changed) | `bindings` 1 (files written before 0.9.28 as `table` 1 are still read) |

**Particle shaders** (`assets/shaders/<name>.particle.hlsl`, 0.9.65): one function, `surfParticle(inout ParticleSurface s)`. The fields of `ParticleSurface` (`ParticleSurface.hlsli` in `third_party/mkrender/shaders`) are only added to.

**Crash stacks** (0.9.66): in the `crash.txt` of a crash report, `module = <file name>` and `build = <id>`, then after `stack:` one `<module>+0x<offset>` per line, innermost first; the offsets of callers lie inside their call. `build/symbols/<id>/` in the build root has the symbols of an Export. MkQA reads both; new lines may be added before `stack:`.

**Unsaved files of a tool in a running dev build** (0.9.77; the live server of `module-live`, not in Export builds): `POST /<token>/assets/preview?path=<file under assets>&session=<id>` with the whole text as the body shows a `.ui` or `.fx` file instead of the one on disk for 5 seconds (empty body: back to the file), `GET /<token>/assets/previews` lists what is shown. The tools use it through `mkcontract/Preview.h`; what every file format holds is in MealKit-Contract `docs/FORMATS.md`.

**Effects of a tool in a running dev build** (0.9.65; the live server of `module-live`, not in Export builds): `POST /<token>/effects/preview?name=<effect>` with the text of a `.fx` file as the body shows it instead of the file for 5 seconds (empty body: back to the file), `POST /<token>/effects/play?name=<effect>` plays it in front of the camera. The answer is `{"ok":true}` or `{"ok":false,"error":"..."}`.

## Engine modules

- Engine modules are chosen by the folders in a project's `modules/` (`type engine`, `tools\module.ps1`); the 0.9.1 `mealkit.project` lines `enginePreset`/`engineModules`/`engineWithout`/`engineModuleVersion` were dropped in 0.9.2 (`upgrade_project.ps1` converts them).
- A game builds against an engine version (`VERSION` + `modules.lock`), never against module versions one by one. A module's public headers are part of the game API when they are in `engine/public_headers.txt`.
- `#if MEALKIT_HAS_<NAME>` is how game code checks for an optional module, and `game::MatchService::multiplayerAvailable()` tells a menu whether this build has `net`.

## Simulation rules

- The determinism rules in `docs/CODING_MODEL.md` "Determinism rules (simulation code)".
- SimCheck errors `SIM001`~`SIM011` and `SIM013`~`SIM015` (`engine/tools/SimCheck.cpp`). Rules added later are warnings only, like `SIM012`; turning one into an error needs a MINOR bump with a `docs/DECISIONS.md` row, so a PATCH update never stops a game's build.
- The simulation state rules: fields declared with `MEALKIT_FIELD` in `WorldState`, only `f32/i32/u32/bool/Vec3/Quat/Id<T>/physics::BodyId`/fixed arrays, no strings, pointers or `vector`.

## Not part of the contract

- **Simulation results across engine versions.** An engine update (a Jolt version or a physics fix, for example) may change what the same inputs produce. Results are the same only within one simulation version (engine and game `sim/` sources, `mealkit_build_info.h`), which is also what replays and crossplay match on.
- Replays (`.rec`, version 3) recorded by another simulation version, cooked pack files (`.pak`, rebuilt by Export), baked probes (`.mkprobe`), desync dumps, logs and `build/`.
- Engine internals outside the public headers, the editor's own files (layouts, preferences), command line options of tools.
