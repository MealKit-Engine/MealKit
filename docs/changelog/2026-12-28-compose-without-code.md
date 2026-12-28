## Module composition: games without writing code (2026-12-28; ROADMAP "Module composition" 2, 3 and 4; engine 0.9.74, game 0.2.80, dialogue 0.4.0, screens 0.3.3, camrig 0.3.2; not released)

- **Dialogue from game data**: `use dialogue` under `kind Match`. A flow row starts a conversation by name (`run dialogue.start`, `with host.hello`), and `<<event give_tough>>` in a script is an event rows act on (`when dialogue.event`, `from give_tough`). Everyone sees the same conversation; any player can press next or choose. `dialogue::Box` shows it. The kit `dialogue` adds it with a first conversation; kits may now bring files.
- **For systems**: `system.files` (a system reads the project's files of a kind folder), named events and actions, `FlowRow::with`, `Runner::fileData`, `Runner::actMatch` by name.
- **Settings of `screens` and `camrig`** are read from `game.compose` by the sandbox and the co-op sample (their `Tuning` moved to headers). The co-op sample's match runs on the `matchflow` system with a `game.compose` and a `flow.table`; its rules are unchanged (all state compared over 1800 ticks). A headless exe accepts `use screens` although it is built without that code.
- **Edits during play**: saving `game.compose`, a table, `flow.table`, `game.tuning` or a dialogue script applies it to the running solo match (`GameInstance::reloadData`, `Runner::reload`, `game::updateRows`, console command `reload`). With a mistake the match goes on with the old rules and the editor says why.
- **Fix buttons** on the Composition page for misspelt systems, settings, events, actions and names, wrong kinds, order, wires, bad values and flow rows (`mealkit/core/CompositionFix.h`), and a button that looks for a missing module.
- **Balance page**: several players per match (`--bots`), rounds finished, their average, shortest and longest length, and how often each side won, for the tuning and the one it is compared with. Games report rounds with `Game::round` (`mealkit/game/Rounds.h`).
- **Code-free task tests**: `tools/codefree_test.ps1` (in `ci_test.ps1` and `check.ps1`), with the headless option `--project <folder>`.
- **Docs**: a "Designer surface" section for `ai`, `dialogue`, `hfsm`, `procgen`, `stats` and `tags`; the form "New system" for asking for one.
- `GameInstance` API version 31: game code has to be built again.

Not here: FuseTag still calls `advanceMatch` itself (it is not in these repositories).

Checked (Linux): unit tests of the Release and Editor builds; all scenarios of both samples (new: `dialogue.scenario`); recordings made again and replayed; `mp_test` with 3 clients (sandbox) and 2 (co-op) over 900 ticks; the ten code-free tasks. In the editor under Xvfb: an edit of `game.compose` and of `flow.table` applied to a running match, a misspelt event fixed with its button, the dialogue box in Korean, the Balance page's rounds.

Not checked: the editor on Windows by hand, and a person who doesn't program doing the tasks (`docs/ROADMAP_HUMAN.md`).
