# Trial: game rules in Luau

Not part of any release. A small co-op game (Ember Run) whose rules are one file, `assets/rules/main.luau`. Chosen by the user on
2027-01-01 to try; whether MealKit adopts Luau is decided after the results.

- `third_party/luau/glue/RulesVm.*` runs the rules. A script keeps nothing by itself: what it declares in `rules.state`, `rules.player`
  and `rules.things` lives in `WorldState::cells`, so hashes, snapshots, late join, replays and rewind work as for C++.
- `third_party/luau/patches/determinism.patch`: what could differ between systems in Luau 0.751 (`^`, addresses as text, tables and
  functions as table keys, too big numbers turned into integers). Library functions with the same problem are left out or replaced.
- `source/sim/Rules.cpp` connects it to the engine; `source/app/GameSession.cpp` reloads a saved file while playing alone.
- `bench/` runs the rules without the engine and compares them with the same rules in C++ (`NativeRules.h`).

Build the game: copy this folder beside the engine (`games/LuauTrial`), set the `engine` line in `mealkit.project`, `pwsh build.ps1`.
Bench: `cmake -S trials/luau/bench -B <folder> -DMEALKIT_ROOT=<MealKit>`, then `luau_bench <main.luau> hash|torture|twin|hostile|speed`.
`hash` and `torture` must print `bench/expected.txt` on every system.

## Known gaps
- Players with different rules files are noticed at the first tick as a desync. They should be refused when connecting (content hash).
- `sim/` includes the glue of a project library, which SimCheck's rule SIM011 is meant to stop; in the engine this would be a module.
- The rules can't reach physics, sounds, effects or the engine's source modules yet, and the editor doesn't know the file.
- The memory limit and the 2 s watchdog depend on the PC, so they end the rules for good; the step limit is the same everywhere.
