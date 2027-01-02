# Source modules

How source modules work: what a module is, how it enters a game's build, where modules live and how they're found. Decided in `docs/DECISIONS.md` 2026-10-28 "Source modules" (direction from 2026-10-16/2026-10-21); built in stage 4 ①~⑧, details in `docs/CHANGELOG.md`. The user-facing pages are the docs repo's "Manual > Modules" and "Working on the engine > Writing modules".

## Summary

Since 2026-11-09 engine modules live in the same `modules/<name>/` with the same `module.txt` (plus `type engine`) and the same `tools\module.ps1` (`docs/ENGINE_MODULES.md` "Module selection and versions"). This document is about source modules; where engine modules differ, that document says so.

A module is **a source folder copied into the project's `modules/<name>/`**. The build gathers that folder's `sim/`, `view/`, `app/` and `editor/` like game code and includes `sim/` in SimCheck and the simulation version hash. Assets are read via `modules/<name>/...` paths.
Game code puts module state in as a `WorldState` field and calls module functions from `World::step()`. The engine doesn't call them automatically.
**One module = one git repo**, official or not. When a one-line info file per module is placed in the repo **`MealKit-Modules` (registry)**, CI verifies it and builds `index.json` and a search site. The editor, Manager, and `tools\module.ps1` find modules by name in that list and add them.
There are no source modules in the engine repo (its `modules/` holds the vendored engine modules, `docs/ENGINE_MODULES.md`). The reference samples (own repos, `docs/SAMPLES.md`) carry copies of source modules in their `modules/`, like any other game: sandbox has `ai`, `camrig`, `cooldown`, `effects`, `health`, `matchflow`, `screens`, `stats`, `tags`; coop has `camrig`, `matchflow`, `screens`.

## Why this approach

| Alternative | Why not used |
|---|---|
| Built-in engine features | The engine gets heavier and one design is forced on every game |
| Official modules in the engine repo's `modules/` (draft 1) | Only added modules go into the shipping exe, but unused features come along in the engine repo and distributions, and they look like "the engine's chosen answer", getting different treatment from others' modules. Official module releases get tied to engine releases |
| Prefabs only | They hold only data (placement, values) and can't carry `sim/` logic |
| Binary plugins (DLLs) | The shipping exe is a static single file, and `sim/` must pass SimCheck |
| Package managers (dependency resolution at install, vcpkg/npm style) | Doesn't fit the offline, version-pinned, source-included principles, and games couldn't modify module code |
| Upload server (asset store style: accounts, file uploads, review) | Costs accounts, storage, and operations, and nobody would use it yet. Planned as `docs/ROADMAP.md` "Deferred features, now planned" #27, starting with a submission flow on the registry, not a server of our own |

Copying source has benefits. Cloning one project repo is enough to build, and games freely modify modules. SimCheck, hashes, snapshots, and desync diagnosis apply as is.
The cost is that modified files must be merged by hand on update (`.new`).

## Module repo layout

The module repo's root is the module folder. It repeats the project folder layout (`docs/CODING_MODEL.md` "Project folder layout"), and `tools\check_layout.ps1` checks it with the same rules.

```
module-cooldown/             (repo = modules/cooldown/ once copied into a project)
  module.txt          module info (below)
  LICENSE
  sim/                state MEALKIT_STRUCT + system functions. Checked by SimCheck
  view/               drawing, filling view models, feedback
  app/                code that drives screens and sessions (below)
  editor/             the module's own editor windows and its demo, compiled only for the editor ("Module windows" below)
  assets/<kind>/      .ui, .table, prefabs, sounds, etc. Kind folder rules are the same as the project's assets/
  art/                Penpot sources etc. (excluded from shipping and hash)
  docs/               index.md (English source, single-page template per DECISIONS 2026-10-21)
  tests/              module unit tests (built only by module CI, ignored by game builds)
  .github/workflows/  one line calling the registry's shared workflow (below, "Module CI")
```

- Only the module structure is copied: `module.txt`, `sim/`, `view/`, `app/`, `editor/`, `assets/`, `art/`, `docs/`, and root `LICENSE*`/`README*` (excluding `*.new`). Build folders, `tests/`, `.git`, `.github/` don't go. `module.files` (the install record) is added at that time. `module.files` has a first line `source folder <path>` or `source git <url> <tag|-> <commit> [modules/<name>]`, followed by `<sha256>  <module-relative path>` lines. Hashes are line-ending-independent for text files and bytewise otherwise.
- `app/` (since 2026-11-15, `docs/DECISIONS.md` "Templates carry no game shape"): view-side code that drives screens and sessions through `ctx.match`, built into the game exe and editor DLL like `view/` (never into headless, never included from `sim/`). The game still owns its own `app/` and calls the module from there; a module's `app/` doesn't define `main` or `MEALKIT_GAME_MODULE`. One module is one feature, and big features are split into several small modules with dependencies.
- `assets/strings/<lang>.txt`: the module's text lines, read under the project's table (a project line with the same key wins), so a module's `.ui` files work without copying lines into the project.
- **There are no official modules** (user decision 2026-10-28). The first modules, by author KingProtea99, live in the MealKit-Engine organization (`github.com/MealKit-Engine/module-<name>`, MIT; moved from the author's account, 2027-01-02) and are registered exactly like others' modules, which stay in their authors' repos. `index.json`, the site, and tools have no official mark. The repo name `module-<name>` is only recommended.
- New modules are made from the registry's `template/` with `python tools/new_module.py <name> <folder> --author <name>` (no separate `module-template` repo. The template, shared CI, and registration checks must be in one repo to be fixed together).

### `module.txt`

```
@format module 1
name cooldown
version 0.1.0
engine 0.8
title Cooldowns
summary TickTimer bundles for skill cooldowns, with a cooldown icon .ui
tags gameplay timer ui
icon timer
requires
```

`type` is `source` when absent; `type engine` marks an engine module. In `requires`, a name may be an engine module of the build (a minimap needs `render`), with an optional minimum version after it.

| Key | Meaning |
|---|---|
| `name` | The folder name, C++ namespace, and asset path prefix. Lowercase letters, digits, `_` only. Whoever registers first in the registry gets it |
| `version` | The module's semver. Must match the repo tag `v<version>` (checked by registry CI) |
| `engine` | The engine it builds with. `0.9` is every 0.9 engine; `0.9.74` is 0.9 engines from 0.9.74 on, for a module that uses something that came with that patch. Engines before it keep offering the last version that fits them |
| `requires` | Dependency modules as `name minVersion`, space-separated |
| `title`/`summary`/`tags` | Used for listing and search |
| `icon` | Optional. One keyword for the picture in the editor [Modules] window and MkManager (below). Without it, the first tag that is a keyword, then the name, then a puzzle piece |

Icon keywords (each program draws its own picture for them; unknown keywords fall back as if absent): `gameplay`, `timer`, `combat`, `health`, `ai`, `map`, `save`, `ui`, `audio`, `render`, `camera`, `physics`, `net`, `online`, `input`, `data`, `asset`, `scene`, `debug`, `tool`, `settings`, `loc`, `feedback`, `live`, `session`, `sim`, `game`, `editor`.
They include the engine module names, so engine modules get their picture without an `icon` line.

## How modules enter the build

`mealkit_add_game()` in `cmake/MealKit.cmake` gathers `modules/*/` the same way as `source/`. The game's `CMakeLists.txt` doesn't change. Modules have no CMake files, so adding a module doesn't run module code at configure time.

| What | Now (game `source/`) | Added for modules |
|---|---|---|
| Source gathering | `source/{sim,view,app}/**` | `modules/*/{sim,view}/**` |
| Include paths | `source/` → `#include "sim/World.h"` | `modules/` → `#include "cooldown/sim/Cooldown.h"` |
| SimCheck | `sim/` files | Module `sim/` is checked too. A module's `sim/` includes only the engine core, the same module's `sim/`, and dependency modules' `sim/`. Including the game's `source/` fails (modules don't know the game) |
| Simulation version hash | game `sim/` + engine core | Module `sim/` is included too. Peers with different module sim code are refused connection (the current rule as is) |
| Headless target | `sim/` + `Headless.cpp` | Module `sim/` is included too |
| Editor-only code | `source/editor/**` | `modules/*/editor/**`. Only in the game library the editor loads (with ImGui, MkKit and `mealkit/editor/` headers), never in the shipping game or headless |
| Hot reload | game DLL | Goes into the same DLL, so as is |

- **namespace**: module code is in `namespace <name>` (e.g. `cooldown::`). The registry gives out each name only once, so modules don't collide.
- **"Takes only its own state"**: module system function arguments are only the module state reference, the tick number, the module tuning, and engine core types (`Pool`, `Id`, `PhysicsWorld&` queries, etc.). Anything to tell the game is returned via return values or a result array inside the module state (no callback registration, `docs/CODING_MODEL.md` "Notifying within the simulation").

### How a game uses a module

```cpp
// source/sim/World.h
#include "cooldown/sim/Cooldown.h"
MEALKIT_STRUCT(WorldState) {
    ...
    MEALKIT_FIELD(cooldown::Cooldowns, cooldowns, {}, "Cooldowns");   // automatically goes into the hash, snapshots, and [State] panel
};

// source/sim/Tuning.h
MEALKIT_STRUCT(Tuning) {
    ...
    MEALKIT_FIELD(cooldown::Tuning, cooldown, {}, "Cooldown module");  // goes into game.tuning like "cooldown.slots 8"
};

// source/sim/World.cpp — the game decides the call order
void World::step(...) {
    ...
    cooldown::step(state.cooldowns, tick);
    for (const auto& ready : cooldown::readyThisTick(state.cooldowns)) onCooldownReady(ready);
}
```

- **Tuning**: a module only provides its own `Tuning` struct with defaults. It's a nested field of the game's `Tuning`, so there's no separate file. `game.tuning`, the [Tuning] panel, and the content hash use it as now (Reflect already supports nested `MEALKIT_STRUCT`s and `a.b` paths). View values go in `view.tuning` the same way.
- **Tables**: if a module needs a definition data table, it points to the example table in the module folder. e.g. `MEALKIT_TABLE(ItemDef, "modules/inventory/tables/items.table", 0)`. If the game edits that table, it becomes a modified file.
- **No automatic calls** unless the game uses module composition (see "Composition"). The order must be visible in game code as is for determinism debugging. The glue code is put verbatim in the module docs' "How to add".

## Registered systems (module composition, 2026-12-03)

A module may also describe itself to the engine with `MEALKIT_SYSTEM` (`mealkit/core/SystemRegistry.h`) in a `sim/*System.cpp`: component type, tuning type, event names, action names, and `init`/`step`/`act` functions that see only their own state and the context. Composition data will pick systems by name (`health`, `objects.itemSpawn`; a module's names start with the module name). `health`, `cooldown` and `objects` register today.

Two other sorts, written under the reserved kind `Match` (the match itself; `docs/DECISIONS.md` 2026-12-06): `system.match = true` for a component the whole match has (one, in slot 0, attached by `Runner::setup`; the game lists no kind for it and writes its inputs with `parts.edit<T>("Match", 0, "name")`), and `system.view = true` for settings only (no component and no step, nothing in the hash; view code reads them with `Runner::viewSettings<T>(name)`). `matchflow` is the first, `screens` and `camrig` are the other kind. The game's own rules and its view read a match system's settings with `Runner::matchSettings<T>(name)` (the same on every peer). `dialogue` (0.4.0) and `quest` (0.2.0) are match systems that read files of their own.

**Files and names** (`docs/DECISIONS.md` 2026-12-28): `system.files<T, &build>("dialogue", ".dialogue")` gives a system the project's files of one kind folder; `build` turns their text into `T` once per match and lists the names a designer may write (`FileNames`: `with` for actions, `events` for events). Functions read it with `Context::dataAs<T>()`, view code with `Runner::fileData<T>(name)`. An action listed in `Info::named` needs a name (`with` in a flow row, `Context::name`), and an event can carry one (`emit(..., name)`; a row's `from` then matches it). Such names are checked like the names of systems. The files must be in the content hash (`game::hashSimFiles` covers the kind folders the engine knows).

**A headless exe** has no `app/` and `view/` code, so it doesn't have the view systems. The build passes it their names (`cmake/MealKit.cmake` reads the `MEALKIT_SYSTEM` lines) and `registerElsewhere` makes `use screens` a known name there; its settings aren't checked in that exe.

The runner that calls them is described under "Composition".

- Event and action indices are the position in `events`/`actions`. Only add at the end: composition data and flow rows will use the names, code uses the indices.
- Components are plain simulation state (no strings); `step` walks them in slot order.
- A module with a `*System.cpp` needs an engine that has `SystemRegistry.h` (newer than 0.9.40), and its `tests/CMakeLists.txt` adds the `.cpp` to the test executable.

## Composition

`assets/game.compose` says which object kind has which system, with which settings, and the step order (`mealkit/core/Composition.h`):

```
@format compose 1

kind Pawn
  # push cooldown
  use cooldown
    length 0.5

order
  cooldown
```

- Comments are whole lines only. A setting is a field of the system's tuning, written as in `.tuning`. Every used system is in `order` once.
- The game: reads the file in `app/` (`systems::loadComposition`) and passes it to `World::reset`; keeps `systems::ComponentStore parts` as a `WorldState` field and a `systems::Runner` beside it; calls `setup` at reset, `sync(parts, "Kind", pool, tick)` after reset and after each `Pool::endTick`, `step` once per tick, and `act` where game code makes something happen. The view reads components with `parts.find<T>(kind, slot, system)`.
- A game that needs a rule to run at its own place among the others marks the system with `Runner::stepByGame({"name"})` before `setup` and calls `Runner::stepSystem(parts, tick, "name")` there; `step` skips it. The system sees only its component, so the game writes what it needs to know (role, position, ...) into the component first, and turns the system's events (`events()`) into game events. FuseTag's `sim/Crows.cpp` and the sandbox's `sim/Match.cpp` are the examples.
- Components are in the state hash, snapshots (rewind, late join) and desync dumps like other state. The editor's [State] panel shows their fields.
- The file is in the content hash and always cooked into the pack. A peer with a different one is refused (reported as the `Dialogue` content part, which games and the `screens` module name `content.simFiles`: "dialogue or module composition").
- Mistakes (unknown system, kind or setting, order mismatch) leave nothing attached. The editor does not start Play on them; a game exe or headless run logs them and runs without the systems.
- A system can limit how it is composed (`Info::kinds`: object kinds it attaches to; `Info::after`: systems that must be earlier in `order` when also composed). Both are checked like other mistakes.
- **Edited during play** (solo play in the editor, or `reload` in the dev console): saving `game.compose`, a table, `flow.table` or a system's files applies them to the running match. The editor calls `GameInstance::reloadData`; the game reads its files again and calls `Runner::reload(composition, flowTable, parts, tick, errors)`: components stay, a system that is new on a kind starts fresh, one that is gone is taken off, and with a mistake nothing changes and the match goes on with the old rules. Tables go through `game::updateRows` (`mealkit/game/LiveData.h`), which keeps the rows state already points to: known ids take the new values, new ids are added at the end, a deleted row stays until the next match. A match with several players never reloads: their content must stay equal. A game that doesn't have `reloadData` reads its rules when a match starts, as before. Settings under `use` aren't in the [Tuning] panel.
- **Rounds** (`mealkit/game/Rounds.h`): a game that has `static void round(const World&, RoundInfo&)` in its headless `Game` gets a `ROUND <n> ticks <t> winner <side>` line per finished round with `--final-state`, and round length and win rate on the editor's Balance page. `--bots <n>` plays the match with several bots.
- The editor's [State] panel also lists the last 64 flow actions (`systems::flowTrace`).
- Events are collected per tick in `Runner::events()`; flow rows act on them (below).
- A **value wire** feeds one system from another of the same object: under a `use`, `<input> @<system>.<output>` (`maxHealth @effects.maxHealth`). Systems declare `outputs` and `inputs`; the input is set before every step of its system, so put the source earlier in `order`.
- **Output names**: game rules and view code read an output of an object by its name, whichever system gives it: `parts.value("Pawn", slot, "speed", 1.0f)` (the last number is used when no composed system has it). So the game writes the line once and a designer adds or removes the module without game code. The same name means the same thing in every module; use these before inventing one:

  | Output | Means | Given by |
  |---|---|---|
  | `speed` | movement speed multiplier, 1 = normal | `effects` |
  | `healthRatio` | health, 0 = dead to 1 = full | `health` (0.5.0 on) |
  | `maxHealth` | points | `effects` |
  | `damageTaken` | multiplier, 1 = as dealt | `effects` |

  With several systems giving the same output the first in the file counts.
- `parts[N]` in scenario tests and [State] counts all columns in a row (kinds in file order, their systems in file order), so adding a system to a kind moves the indices after it.

`samples/sandbox` runs the Pawns' push cooldown, their health and effects (the combat kit) and the match itself (`matchflow` under `kind Match`) this way, and loads `tables/flow.table`. Its movement reads `speed`, and its name tags show a health bar when something gives `healthRatio`. Without `matchflow` in `game.compose` its match has no phases: it plays until the players leave.

### Flow rows: event → action

`assets/tables/flow.table` links systems: one row is one event → one action. The game declares it (`using mealkit::systems::FlowRow; MEALKIT_TABLE(FlowRow, "tables/flow.table", 0);`), loads it like other tables, calls `runner.setFlow(rows, errors)` after `setup`, and `order` says `flow` where the rows run.

```
row mud_in
when objects.trigger.enter
from mud
run game.speed.start
target Other
amount 0.6
duration 0
```

- `when` is `<system>.<event>`, `run` is `<system>.<action>`, both of systems the composition uses (checked in `setFlow`).
- `from` limits the row to objects the game named with `runner.tag(kind, slot, name)` (a zone's scene field). Rows with the same `from` act as one source, so a start and a stop match.
- `from` also names an event that carries a name (`dialogue.event`, `from give_tough`: the script's `<<event give_tough>>`), and `with` names what an action is about (`dialogue.start`, `with host.hello`).
- A row whose action belongs to a system only `Match` has is for the match, whatever object reported the event: a zone can count for a shared quest.
- `to` (a `from` tag) names other objects than the reporting one: `when objects.trigger.enter`, `from button`, `run objects.platform.go`, `to lift`. Every placed object with that tag gets the action; empty leaves it to `target`.
- `target`: `Self` (the object that reported), `Other` (the second object of the event), `All` (every visitor), `Inside` (the visitors inside the reporting object's area: a system with `Info::members`, such as `objects.trigger` from `objects` 0.4.0). Visitors are what `runner.setVisitors(kind, slots, points, count)` passed this tick; zone systems see the same list. The target must already have the component.
- Rows run in table order over the tick's events so far; events their actions report run in the next wave, at most `kMaxFlowWaves` (4) deep. Events reported after the `flow` step are not handled.
- `amount` and `duration` reach the action (`Context::duration`, `Context::source`). The amount is the row's times the event's value (`Event::value`: 1 for most, the points of a periodic tick).
- Objects that are not in a `Pool` (scene objects, player slots) get components with `runner.place(...)` once at match start.
- `also` (`system.event`, empty = none) makes the row need a second event: the same object (kind and slot) must also have reported it this tick, in the same wave or an earlier one. An `also` event that arrives in a later wave does not count, so name events the systems report in their steps or in the same wave. One extra event per row (`docs/DECISIONS.md` 2026-12-16). A row whose action reports its own `when` event runs again in the next wave while the `also` event stands (up to 4 waves), as without `also`. Not in yet: OR and state conditions.

### Scene objects as parts

A scene object kind whose name is a composition kind fills a system's component, declared once in a `sim/` .cpp (`mealkit/scene/SceneParts.h`, `scene` 0.3.10) instead of a branch in the game's scene loading:

```cpp
MEALKIT_SCENE_PART(ruleTimer, RuleTimer, "objects.timer", objects::Timer) { // (object, entity, part)
    part.period = object.period;
    return object.rule; // the flow tag (`from`), "" = none
}
```

After `setup` and `setFlow`, `scene::placeParts(runner, parts, scene)` places every such object in scene order (slots 0, 1, 2 ... per kind) and returns the counts; add the kind names to `setup` (`scene::addPartKinds`, or by hand). Other systems the composition gives the kind are attached with their defaults.

### In the editor

- **[Data] > Composition** (shown when the project has `assets/game.compose`): the kinds and their systems (read only), the step order (arrows write the file; comments stay with their names), and what a match would refuse, checked with the game library's systems (`Runner::check`). Under a message are buttons that fix it (`mealkit/core/CompositionFix.h` `fixesFor`: the nearest name, remove the line, move it to `Match`, step a system earlier, the default value, delete or change the flow row). A module that isn't in the project is looked for on the Modules page. The page can be edited during solo play, and says so when an edit wasn't applied. Object kind names are not checked there: only the game knows which it has.
- **[Data] > Event Graph** (`editor/.../panels/EventGraphPage.cpp`, the model in `mealkit/editor/EventGraph.h`): the flow rows as boxes and lines. An event with the same `from` is one box, every row is a line from it to its own action box, and `also` is a box in between. Dashed lines go from an action to the events of its own system it can lead to (by the names in the system's files); they are a guess from names and can't be edited. The table stays the source: an edit changes the open table (`TablesApi::changeTable`), so undo, co-edit, saving and solo play work as in [Tables]. Box places are kept in `build/editor/events.places`. During play rows light up from `systems::flowActivity()` (what each row heard and ran, not state).
- In [Tables], a flow row's `when` and `run` are lists of the events and actions of the composed systems, and `with` of the names their files have. A string field with `pick=list:flow.from` in its label lists the table's `from` names, here and in MkRender (where a new name can also be typed).
- **MkRender, Composition window** (shown when the project has `assets/game.compose`): add a system to a kind or take it off, and set its settings; the file is written at once and only the edited lines change. A system joins the order before `flow` when first used (reorder in the editor). The systems offered come from `build/editor/systems.txt`, written by the editor when it loads the game code and by `<game>_headless --write-kinds`, and only those that may attach to the kind: the kind `Match` is offered match and view systems, any other kind object systems (limited to `Info::kinds` when a system names some). A new object kind still needs game code.

FuseTag's mud zone and cold snap run this way (its system `game.speed` in `sim/Rules.cpp`).

## Kits

A kit adds modules already connected: their systems and settings on one object kind, value wires and flow rows.

```bash
pwsh tools/kit.ps1 list
pwsh tools/kit.ps1 add combat -Project <folder> -Kind <object kind>
pwsh tools/kit.ps1 add match -Project <folder>
pwsh tools/kit.ps1 add dialogue -Project <folder>
pwsh tools/kit.ps1 add quest -Project <folder>
```

In the editor the same is a button under "Kits" on the [Data] > Composition page (it runs the script, reads the composition and the flow table again and builds the game code). It waits for unsaved flow table edits, because the kit writes that file.

- It adds the modules the project lacks, then merges `tools/kits/<kit>/game.compose` and `flow.table` into the project's. A system the kind already uses and a row id already there are left as they are, so running it again changes nothing. `-ModulesFrom <folder>` takes the modules from `module-<name>` checkouts instead of the registry.
- The game code still has to run the composition for that kind (above) and declare the flow table, then be built.
- **combat** (`tags`, `stats`, `effects`, `health`): four effects (1 slow, 2 vulnerable, 3 poison, 4 tough) whose changes to max health and damage taken feed `health`; poison ticks damage; death clears effects and respawns after the tuned wait. Something has to apply an effect or damage: add a flow row such as `when objects.trigger.enter` → `run effects.apply`, `amount 3`, `target Other`, or call `runner.act`. The game's movement reads the output `speed`, and its health bar `healthRatio` ("Output names" above); the sandbox and projects from the `arena` template do.
- **match** (`matchflow`, `screens`, `camrig`; always on `Match`): the match phases and rounds as a match system, the screen flow and camera controls as view systems. The game writes `present`, `alive` and `score` of the `matchflow::Match` component before each step and reads `flow`.
- **dialogue** (`matchflow`, `dialogue`; always on `Match`): conversations everyone in the match sees, a first one in `assets/dialogue/welcome.dialogue`, and the row that starts it with the round. The game hands the players' presses to the system and shows `dialogue::Box` (the module's docs, "Designer surface"): projects from the templates `arena`, `coop` and `racing` do. `kit.ps1` warns when the project's code draws no conversations or no quest tracker, and the module (0.7.2) says so in the log when one is open.
- **quest** (`matchflow`, `quest`, `dialogue`; always on `Match`): a guide offers `assets/quest/first.quest` in a conversation, rows count for it and thank the players when it is done. The game shows the tracker (`quest::fill` with `quest::questsOf`, the module's docs) and the conversations as above. Take this kit or **dialogue**, not both: each starts its first conversation with the round.
- A new kit is a folder with `kit.txt` (`title`, `summary`, `modules`, and `kind Match` when it holds match and view systems: other kinds are refused then, and `Match` is refused for the rest), `game.compose` with `kind @`, `flow.table`, and optionally `assets/` with files to copy (a file the project has is kept).

## Code-free task tests

`tools/codefree_test.ps1` does what a designer does by editing data only (shorter rounds, a system taken off, a flow row, a conversation with a choice that does something, two kits, a lift called by a row, five typical mistakes) on a copy of the sandbox's data, and checks the result with an exe that isn't rebuilt (`<game>_headless --project <folder>`). It runs in CI (`tools/ci_test.ps1`) and in `check.ps1` (`det`). A new designer task that composition should allow gets a task there.

## Designer surface

A module is finished when a designer can use it without code (`docs/DECISIONS.md` 2026-12-03). Its `docs/index.md` has a "Designer surface" table with these rows, saying "none" where it has nothing:

| Row | What a designer gets | Where they edit it |
|---|---|---|
| Attaches to | Which object kinds can take it | the object kind (MkRender) |
| Numbers | Tuning fields | [Tuning] |
| Rows | Tables | [Tables] |
| Scene objects | Kinds to place | MkRender |
| Events | What can be reacted to (sound, shake, flow rows) | [Feedback], flow table |
| Actions | What a flow row can do | flow table |
| UI bindings | View model names | MkUI `.ui` |
| Rule conditions and effects | Rule row choices | rule tables |

A module that registers no system says so above the table, and what a designer gets from it anyway (`ai`, `hfsm`, `procgen`, `stats`, `tags`).

### Asking for a new system

When flow rows aren't enough, a designer describes the missing system in the form "New system" (the organization's issue templates, and the manual's "Composing a game from modules"). Its fields are the rows of the table above, filled with what the system should offer, plus an example flow row and what must be true when it works. The developer turns the answers into `Tuning` fields, events, actions and a scenario test.

## Asset paths

Export also copies `modules/*/assets/` to the shipping folder `modules/<name>/assets/` (`cmake/MealKitExport.cmake`). Module components are put into game screens with `use <name> modules/<module>/ui/x.ui` in `.ui`.

Paths starting with `modules/<name>/<kind>/...` resolve under that module's `assets/`. e.g. `modules/health/ui/healthbar.ui` → `<project>/modules/health/assets/ui/healthbar.ui`.
Only kind folders can be directly under `assets/`, so this doesn't collide with project assets. Paths are resolved in only one place, `assetFilePath` in `platform/Paths.h` (file lookup is `findAssetFile`) (it's the bottom layer, so tables, UI, sound, models, and the editor can all use it). The content hash, asset browser, and asset cooking use the same function.
If a game wants to change a module's `.ui` a lot, it copies it into the project's `assets/ui/` and uses its own path. That leaves the module file unmodified, keeping updates easy.

## Module windows

A window, a settings page or a visual editor that only makes sense with one module belongs to that module, not to the editor. The module brings it in `editor/`; a project without the module never sees it. The editor's part is only a dock window, the menus and the running game.

```cpp
// editor/GraphWindow.cpp
#include "mealkit/game/ModuleWindow.h"
#include <imgui.h>

MEALKIT_MODULE_WINDOW(hfsm_graph, "hfsm", "Graph", "States and transitions as a graph") {
    ImGui::TextUnformatted(window.projectFolder);     // window.game: the running game during play, window.dt, window.status
}
```

- They open from the module's page in [Modules], Window > Module Windows, the command palette, and `MkEditor --module-window <module>/<title>`. They exist once the game code is built, hot reload with it, and an open one is opened again with the project.
- A game has the same in `source/editor/`, under the module name `game`. There it can also hand a module what only the game knows: `hfsm` takes chart sources, so its graph shows charts a game keeps in its own format and the machines running on them.
- State that must survive a closed window or a reload goes in a file: the project's data in `assets/`, what is only about the view (box positions) in `build/editor/<module>/`.
- A window for the files of a system says so: `MEALKIT_MODULE_WINDOW_FOR(id, module, title, summary, "dialogue quest")`. A double-click on an action in the Event Graph that names a conversation or quest opens it with `window.focus` = `"dialogue guide.offer"` for one frame; `window.openFlowRow = id` goes the other way.
- `window.flowRows()`, `setFlowRow(id, row, why)` and `removeFlowRow(id, why)` are the flow table as the editor has it open, unsaved edits included. Use them instead of writing `flow.table`: the open table would write its own rows over the file.
- Shared things a binary registers use `MEALKIT_MODULE_LOCAL`, as `moduleWindows()` does: the editor and the game library each have their own copy.
- Widgets follow the editor's look (`docs/TOOL_DESIGN.md`): MkKit's checkboxes, icon buttons and colors.

### Demos

A module shows what it does with `MEALKIT_MODULE_DEMO(id, "name", "one line")`, the first button on its [Modules] page. A demo runs the module's real functions without a game, in the same form for every module (`mealkit/editor/ModuleDemo.h`):

1. One or two sentences: what it does and why it does it that way.
2. The clock (pause, one tick, start over, speed) for anything that counts ticks.
3. Something to touch, with the module's settings beside it, and its state drawn as it is.
4. **Look for**: what to try and what that shows. Each pair is one rule of the module that is easy to get wrong.
5. **What happened**: the module's events and return values with their tick.
6. **In the game's code**: the lines a game needs.

It is the first page of the docs one can press; `docs/index.md` shows a picture of it (the module's own `images/demo.png` beside the page). The registry's template starts with one.

## Files of a module's own kind

A module that reads a format of its own keeps those files in `assets/<module name>/` (`assets/hfsm/boss.hfsm`); `tools\check_layout.ps1` accepts the folder when the module is installed. The engine doesn't know what the files are for, so it takes no chances: they are always packed (with the module's `module.txt`) and always part of the content hash, so players with different files are told when they join (`game::moduleKindFolders`). A module named like an engine kind folder (`effects`, `dialogue`) can't have such a folder: that folder's kind rules apply.

## The registry `MealKit-Modules`

This is where modules are gathered. It's made without a server, as **a git repo + CI + a static site**. Names have a single source of truth here (the same approach as crates.io-index or a Homebrew tap).

```
MealKit-Modules/
  entries/<name>.txt       one file per module (added by people via PR)
  index.json               full list built by CI (what the editor, Manager, and module.ps1 download)
  site/                    search site built by CI (GitHub Pages)
  template/                new module template
  .github/workflows/       PR checks, daily re-reads, the shared workflow module repos call
```

### Registration file `entries/<name>.txt`

```
@format module-entry 1
name cooldown
repo https://github.com/MealKit-Engine/module-cooldown
author KingProtea99
```

- Registration files contain only the name and repo. Version, summary, dependencies, and engine are read by CI from the module repo's tags and `module.txt`. This keeps information from living in two places.
- One exception: `needs 0.4.0 0.9.74` lists version 0.4.0 and later with engine 0.9.74, for tags that are already out and say only `engine 0.9`.
- `engine` in `index.json` is what an engine compares. Engines up to 0.9.74 take only versions listed with exactly their MAJOR.MINOR, so a version listed with `0.9.74` is never offered to them (0.9.74 itself included); newer engines compare the patch too.
- There's no official mark. All modules get the same treatment.

### What CI does

| When | What it does |
|---|---|
| Registration PR | Checks that the name is free and follows the rules. Reads `v*` tags from the repo and checks each tag's `module.txt` (name/version match), `LICENSE`, and `docs/index.md`. Puts the latest tag **into an empty project and builds with the engine version in `module.txt`**, and runs SimCheck and the module's `tests/`. Failure blocks the PR |
| Daily | Reads new tags of all registered modules and rebuilds `index.json` and the site. New tags are checked as above, and also built with the latest engine release, recording states like "build fails on engine 0.9" |
| Before an engine release | Engine repo CI uses the registry's shared workflow to **build all registered modules against the new engine**. If an API change breaks modules, it's known before release (this replaces draft 1's reason for keeping them in the engine repo) |

### `index.json` (one module example)

```json
{ "name": "cooldown", "repo": "https://github.com/MealKit-Engine/module-cooldown",
  "title": "Cooldowns", "summary": "...", "tags": ["gameplay","timer","ui"], "license": "MIT", "author": "KingProtea99",
  "versions": [ { "version": "0.1.0", "tag": "v0.1.0", "commit": "3f2a…", "engine": "0.8", "requires": [],
                  "checks": { "0.8": "pass", "0.9": "fail" } } ] }
```

`commit` is recorded, so if someone moves a tag, the commit differs on download and it's noticed.

### Three places to browse (same `index.json`)

| Where | What |
|---|---|
| Site (`mealkit-engine.github.io/MealKit-Modules`) | Search, tags, engine version filter. A page per module rendering `docs/index.md`, version/build status, repo link, a one-line add command |
| MkManager [Modules] tab | The same list and search as the site. Adds to the chosen project (calls that project engine's `tools\module.ps1`). The downloaded list is cached in `%LOCALAPPDATA%\MealKit\module-index.json`, and the cache is shown when offline (`module.ps1` uses the same cache. The list URL is `raw.githubusercontent.com/MealKit-Engine/MealKit-Modules/main/index.json`, changed with `-Index`/`MEALKIT_MODULE_INDEX`) |
| Editor [File] > [Modules...] (`editor/ModulesPanel`) | An installed module table (name, version and new version, modified file/`.new` counts, source, [Update]/[Remove]/[Docs]) and the registry list ([Add]). Not changed during play; changes rebuild game code |

The editor and Manager get installed modules (`installed` lines) and the registry (`module` lines, or `error` lines if download fails) with one `module.ps1 search -Tsv -Project <folder>`. The line shape is written by `module.ps1` and read by one parser, `parseModuleList` in MealKit-Contract (`mkcontract/Modules.h`), which the editor's `ModulesPanel.cpp` (`editor/src/mealkit/editor/project/`) and the Manager both use.

When adding a registry module for the first time, it warns once (the same for any module). "This code runs inside the editor and the game. Registry CI only checks the build and doesn't review the code."

## Add, update, remove (`tools\module.ps1`)

The rules live in one PowerShell tool (`tools\module.ps1`, reusing `project_common.ps1`). The editor and Manager call this tool (the same relationship as `upgrade_project.ps1` now).

```
tools\module.ps1 search  [<query>] [-Tag <tag>]                    registry list (those matching the project engine version first)
tools\module.ps1 list    -Project <folder>                         installed modules, versions, modified file counts, new versions available
tools\module.ps1 add     -Project <folder> <name[@version] | gitUrl#tag | folder>
tools\module.ps1 update  -Project <folder> <name> [-To <version>] [-DryRun] [-Force]
tools\module.ps1 update  -Project <folder> -All [-DryRun]          every registry/engine module with a newer version for the engine
tools\module.ps1 remove  -Project <folder> <name>
tools\module.ps1 resolve -Project <folder> <name> -File <path> -Use new|mine   settle a <file>.new left by update (the record takes the .new's hash)
tools\module.ps1 versions <name> [-Project <folder>] [-Tsv]          registry versions, or the engine module repo's v* tags
```

| Action | What it does |
|---|---|
| add (name) | Picks the newest version in `index.json` that fits the project engine (`engine` above). Downloads with `git clone --depth 1 --branch <tag>` into `%LOCALAPPDATA%\MealKit\module-cache\` and checks the commit matches the list. Shows a list of modules missing from `requires` (`-WithRequires` adds them too). After copying, writes per-file sha256 and `source registry cooldown 0.1.0 <commit> <repo> <tag>` to `module.files` (`update` uses this line to find it in the registry again, and `-To <version>` picks a version), and opens the module docs' "How to add" |
| add (git URL/folder) | Modules not in the registry (in development, in-house). Same approach, recorded as `source git …`/`source folder …` |
| update | The upgrade tool rules as is. Unmodified files (hash matches the record) are replaced with new ones, and modified files are left with `<file>.new` written. Files removed in the new version are deleted if unmodified, or left with a notice if modified. `-All` never goes back to an older version |
| remove | Refuses if another module `requires` it. If the game's `source/` has lines including `"<name>/`, it shows those lines and refuses (`-Force` to proceed anyway). Deletes the folder (git handles undo) |

- **The installed list is the `modules/` folder itself.** There's no separate list in `mealkit.project`. The list and folders can't drift apart.
- Modules are committed to the project repo. Teammates and CI build without downloading anything. The network is used only for `search`, `add`, `update`.
- The reference samples commit their module copies like any other game (`samples/sandbox/modules/*`, `samples/coop/modules/*`; the samples are fetched from their own repos, `docs/SAMPLES.md`). The engine repo has no source modules of its own.

## Module CI (per module repo)

Module unit tests are `tests/CMakeLists.txt` (includes the engine's `cmake/MealKit.cmake`, links `mealkit_core`, and creates `#include "<name>/..."` forwarding headers in the build folder) + `tests/*.cpp` (`main`). Built standalone with `cmake -S tests -B build/tests -G Ninja -DMEALKIT_ROOT=<engine> -DMEALKIT_HEADLESS_ONLY=ON`. The shared workflow runs this.

The template contains one workflow line. It calls the registry's shared workflow (`uses: MealKit-Engine/MealKit-Modules/.github/workflows/module.yml@v1`).
The shared workflow fetches the newest engine tag `v<MAJOR.MINOR>.*` matching the engine version in `module.txt` (`main` if none), and runs the registry's `tools/check_module.ps1` on Windows and Linux: checks `module.txt`, `LICENSE`, `docs/index.md`, builds and runs `tests/`, places it in `modules/<name>/` and runs SimCheck. The same script checks locally too. Building a whole game in an empty project and cross-platform hash comparison don't exist yet.
All modules use the same checks, so even with many repos, CI is fixed in one place.

## Docs

Module docs are one page, `docs/index.md`, in the module repo. The template stays: Overview / How to add (glue code) / Usage / How it works / Version history. It's copied into projects too, so the docs for the version in use stay alongside.

- **Where to read them**: the registry site renders all module docs in the same shape. The same regardless of author.
- The docs repo (MealKit-Docs) "Game developer guide > Modules" has only one how-to page and a link to the registry site. "Engine developer guide > Writing modules" gets this document's rules (folders, `module.txt`, include rules, namespace, how to register).
- This changes DECISIONS 2026-10-21's "the docs build gathers the engine's `modules/*/docs`". Korean goes in the module repo's `docs/index.ko.md` (optional), and the site lets you pick the language.

## Decisions (2026-10-28)

1. One module = one repo (official modules alone aren't gathered into one repo)
2. The registry is a git repo + CI + GitHub Pages (not just topic search, not an upload server — the server is in the deferred table)
3. Registration PRs are merged by a person after CI passes
4. The installed list is the `modules/` folder itself (no list in `mealkit.project`)
5. Asset path prefix `modules/<name>/...`, namespace is the module name
6. Module docs on the registry site, MealKit-Docs has one guide page and links. Korean in `index.ko.md`
