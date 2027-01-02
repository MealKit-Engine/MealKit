# MealKit contracts

What a game made with MealKit can rely on when it updates the engine. Scope decided in `docs/DECISIONS.md` 2026-11-03 ("Contract freeze scope"); the review is in `docs/CHANGELOG.md` "v0.9.0" and "Contract freeze review item 1"~"4". The rules for 1.x were added on 2027-01-02 (`docs/DECISIONS.md`), and the user agreed to them the same day.

## Which versions keep it

Everything under "Game API" to "Simulation rules" holds between the versions of one **line**. A later version of the line keeps it; an earlier one isn't promised to read what a later one wrote.

| | One line | May break in |
|---|---|---|
| Now (0.x beta) | the PATCH versions of one MINOR: 0.9.x → 0.9.y | the next MINOR (0.10), with a `docs/DECISIONS.md` row and a migration in `tools\upgrade_project.ps1` |
| From 1.0 (**not released yet**) | every 1.x version: 1.0 → 1.y | 2.0 only |

From 1.0:

- **PATCH** (1.2.0 → 1.2.1) is fixes. **MINOR** (1.2 → 1.3) adds: engine features, functions, headers, keys, file formats. Neither breaks anything below.
- **Deprecation.** What is to go in 2.0 keeps working in every 1.x. It is marked deprecated in a MINOR's changelog, with what to use instead, at least one MINOR and six months before the 2.0 that removes it.
- **Upgrading.** `tools\upgrade_project.ps1` of any 1.x version takes a project made with an earlier release, of 1.x or of 0.9 from 0.9.72 on, to that version. It replaces the template files you didn't change, leaves `<file>.new` beside the ones you did, updates older engine module copies (`-KeepModules` leaves them) and converts the data files of before 0.9.28. Code or module files you changed yourself may need merging by hand.
- **Releases.** Fixes go into the newest release. An older MINOR gets no fixes of its own, and no support period is promised for 1.x once 2.0 is out. Published engine packages stay downloadable.
- **Requirements.** 1.x doesn't raise the minimum hardware or operating system of a Windows or Linux game. The tools needed to build (compiler, SDKs, CMake, Blender) may need newer versions; the changelog says which.
- **Exception.** A security hole, or a fault that desyncs, crashes or loses data, may be fixed in a way that breaks a line below. It gets a `docs/DECISIONS.md` row and a changelog note on what a game must change.

## Game API: public headers, source compatible

- The headers in `engine/public_headers.txt` are the game API. A game that builds on one version builds on every later version of the line after a rebuild.
- Types and functions those headers declare are public, also when they come from a header that isn't listed.
- Binary compatibility isn't promised: game libraries are rebuilt for each engine version (the editor refuses a game DLL with another `kApiVersion`).
- Every other engine header is internal. `tools\check_public_headers.ps1` (check.ps1) fails when samples, templates or source modules include one; `-Path <folder>` checks a game project.
- A later version of the line may add headers to the list, add functions and fields, and add virtual functions with a default body to `game::GameInstance`. It doesn't remove or rename, change signatures or change what an existing call means.
- The shape a game writes: `GameSession` derives from `game::SimulationGame<World>` (`game/SimulationGame.h`) and writes `start`, `stop`, `update`, `buildFrame` (optionally `lobby`, `menus`, `debugUi`); `app/main.cpp` is `MEALKIT_GAME_MAIN`, `app/Headless.cpp` is `MEALKIT_HEADLESS_GAME`, the editor library is `MEALKIT_GAME_MODULE`.

## Files

Every text format starts with `@format <kind> <N>` after its comment header (no line = version 1, `core/TextFormat.h`). A reader skips unknown keys of a newer version with a warning and migrates older versions. Within a line a format only gains keys, or a new `N` that still reads every older file.

| File | Format line | Version |
|---|---|---|
| `mealkit.project` | `project` | 1 |
| `assets/game.tuning`, `assets/view.tuning` | `tuning` | 1 |
| `*.table` (rows of the same shape only) | `table` | 1 |
| `assets/input.bindings` | `bindings` | 1 (0.9.28; `tools\convert_formats.ps1` converts the old `table` file) |
| `assets/game.feedback` | `feedback` | 1 (0.9.28; was `assets/feedback.table`) |
| `assets/animation/*.anim` | `anim` | 1 (0.9.28; was `tables/animation.table`) |
| `assets/game.compose` (module composition, `docs/MODULES.md` "Composition") | `compose` | 1 (added after the review) |
| `assets/cutscenes/*.cutscene` | `cutscene` | 2 (1: 0.9.28, a camera and events, still read and written as it is; 2: 0.9.122, actors, objects, sounds, voice, effects, subtitles, `length`, `hidePlayers`) |
| `assets/dialogue/*.dialogue` | `dialogue` | 1 (read by the `dialogue` source module) |
| `*.scene` | `scene` | 6 (reads 1~5 and old `version N` lines) |
| `assets/prefabs/*.prefab` | `prefab` | 2 (read by MkRender `tool/Prefab.h`) |
| `*.ui`, `theme.ui` | `ui` | 1 (a next version comes with a step in `mkui/Format.h`: older files are then rewritten in memory when read, and in place by `MkUI --convert --project <folder>`) |
| `assets/strings/<language>.txt` | `strings` | 1 |
| `assets/strings/words/<language>.txt` (bad words hidden in chat and names, `mealkit/game/WordFilter.h`) | none (one entry per line) | 1 |
| `assets/effects/*.fx` | `effect` | 2 (0.9.64; reads 1; more fields in 0.9.65; `mkfx/Effect.h` in `third_party/mkfx`) |
| `assets/terrain/*.scatter` | `scatter` | 1 |
| `<model file>.import` | `import` | 1 |
| `*.material` | `material` | 1 |
| `profiles/*.profile` (build profiles) | `profile` | 1 |
| `art/ui/tests/*.uitest` (MkUI click tests) | `ui-test` | 1 |
| `assets/rules/*.luau` (rules in Luau, below) | none | — |
| `tests/*.scenario` | none (version 1) | 1 |
| `mealkit-tool.txt` (tool manifest) | `tool` | 1 |
| `module.txt` with `type engine` (engine module manifest, same format as source modules) | `module` | 1 |
| `modules.lock` (engine) | `module-lock` | 1 |
| `assets/sounds.events` | `audio-events` | owned by MkAudio, versioned by MealKit-Contract (`docs/CONTRACT.md` in that repo, `<workspace>/tools/MealKit-Contract`) |

**Player-side files** live on players' PCs and outlive game versions, so they are kept the same way, and a later line that changes one still reads the old version:

| File (in the user folder) | Version |
|---|---|
| `saves/<name>.save` | the game's own save version (first line `# MealKit save <N>`, `game::readSave` migrate) |
| `settings.ini` | `settings` 1 |
| `input.bindings` (keys the player changed) | `bindings` 1 (files written before 0.9.28 as `table` 1 are still read) |
| `blocked_players.txt` | `blocked` 1 |

**Particle shaders** (`assets/shaders/<name>.particle.hlsl`, 0.9.65): one function, `surfParticle(inout ParticleSurface s)`. The fields of `ParticleSurface` (`ParticleSurface.hlsli` in `third_party/mkrender/shaders`) are only added to.

**Crash stacks** (0.9.66): in the `crash.txt` of a crash report, `module = <file name>` and `build = <id>`, then after `stack:` one `<module>+0x<offset>` per line, innermost first; the offsets of callers lie inside their call. `build/symbols/<id>/` in the build root has the symbols of an Export. MkQA reads both; new lines may be added before `stack:`.

**Unsaved files of a tool in a running dev build** (0.9.77; the live server of `module-live`, not in Export builds): `POST /<token>/assets/preview?path=<file under assets>&session=<id>` with the whole text as the body shows a `.ui` or `.fx` file instead of the one on disk for 5 seconds (empty body: back to the file), `GET /<token>/assets/previews` lists what is shown. The tools use it through `mkcontract/Preview.h`; what every file format holds is in MealKit-Contract `docs/FORMATS.md`.

**Effects of a tool in a running dev build** (0.9.65; the live server of `module-live`, not in Export builds): `POST /<token>/effects/preview?name=<effect>` with the text of a `.fx` file as the body shows it instead of the file for 5 seconds (empty body: back to the file), `POST /<token>/effects/play?name=<effect>` plays it in front of the camera. The answer is `{"ok":true}` or `{"ok":false,"error":"..."}`.

Data of before 0.9.28 that lived in tables (`assets/input.bindings` as `table`, `feedback.table`, `tables/animation.table`, `tables/cutscenes.table`) isn't read as it is: `upgrade_project.ps1` converts it (`tools\convert_formats.ps1`).

## Rules in Luau

For `assets/rules/*.luau` (`docs/RULES.md`), within a line:

- The functions, fields and options that `docs/RULES.md` describes keep their names and meaning; new ones are only added. A rules file that loads and runs on one version loads and runs on the later ones.
- The limits (steps in a tick, memory) don't get smaller.
- The language is Luau as `third_party/luau` has it. An update of Luau that would refuse such a file waits for the next line.
- Like C++ simulation code, the same rules may give other results on another engine version.

## Mods

For what players make with the game alone (`docs/MODDING.md`), within a line:

- A mod folder that packs keeps packing: the keys of `mod.info`, replacing a game file by its path under `assets/`, and `needs`. `requires = 0.9` means that version or later.
- A built `.pak` with its `.pak.info` keeps mounting. **Except** the converted files in it (`.mkmodel`, `.mktex`, `.mkcam`, `.mkenv`): their format may change with an engine update, and the author then runs the new `mealkit_modcook` on the mod folder and packs again.
- View scripts (`assets/scripts/*.wasm`): the functions of module `mk` (`modules/script/sdk/mk.h`) and the functions a script exports are only added to.
- A mod follows the game's own files. When the game developer renames or changes a file, its mods are not covered by this document.

## Engine modules

- Engine modules are chosen by the folders in a project's `modules/` (`type engine`, `tools\module.ps1`); the 0.9.1 `mealkit.project` lines `enginePreset`/`engineModules`/`engineWithout`/`engineModuleVersion` were dropped in 0.9.2 (`upgrade_project.ps1` converts them).
- A game builds against an engine version (`VERSION` + `modules.lock`), never against module versions one by one. A module's public headers are part of the game API when they are in `engine/public_headers.txt`.
- `#if MEALKIT_HAS_<NAME>` is how game code checks for an optional module, and `game::MatchService::multiplayerAvailable()` tells a menu whether this build has `net`.

## Simulation rules

- The determinism rules in `docs/CODING_MODEL.md` "Determinism rules (simulation code)".
- SimCheck errors `SIM001`~`SIM011` and `SIM013`~`SIM015` (`engine/tools/SimCheck.cpp`). Rules added later are warnings only, like `SIM012`; turning one into an error needs a new line with a `docs/DECISIONS.md` row, so an update within a line never stops a game's build.
- The simulation state rules: fields declared with `MEALKIT_FIELD` in `WorldState`, only `f32/i32/u32/bool/Vec3/Quat/Id<T>/physics::BodyId`/fixed arrays, no strings, pointers or `vector`.

## Not part of the contract

- **Simulation results across engine versions.** An engine update (a Jolt version or a physics fix, for example) may change what the same inputs produce. Results are the same only within one simulation version (engine and game `sim/` sources, `mealkit_build_info.h`), which is also what replays and crossplay match on.
- Replays (`.rec`, version 3) recorded by another simulation version, the game's own cooked pack files (`.pak`, rebuilt by Export; mods above), baked probes (`.mkprobe`), desync dumps, logs and `build/`.
- Engine internals outside the public headers, the editor's own files (layouts, preferences), command line options of tools.
- Playing together across versions: every player needs the same simulation version.
- macOS, browser, Android and iOS, which 1.0 labels experimental.
- Gameplay source modules, module kits and the tools (MkRender, MkUI and the others). Each has its own version; the file formats above that a tool writes are covered.

## How it is checked

What runs on its own, and what doesn't (2027-01-02):

- **API**: `check.ps1` fails when a sample, template or source module includes an internal header, and builds them all. Nothing compares the declarations of two versions, so a changed signature that no sample uses would pass: it is on the reviewer.
- **Files**: `mealkit_tests` covers a project file without a format line, a player's bindings file of before 0.9.28, a pack of version 2 and effect format 1. Scene versions 1 and 2 from the samples' history were loaded by hand on 2027-01-02. No test keeps a set of old files of every format and player-side file and loads them all.
- **Upgrades**: `tools\upgrade_test.ps1` (check.ps1 group `upgrade`) makes a project with the release everyone has and with the newest preview, upgrades each, builds it, plays its old replay to the end and records a new match. It runs on Linux (and could on Windows, where it hasn't run); its projects have no code or module files of their own, and it takes the `arena` template unless told otherwise (`-Templates`). Releases older than those two aren't tried.
- **Rules and mods**: `mealkit_tests` runs the rules and packs of the current version only.
