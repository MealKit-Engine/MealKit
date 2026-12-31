## The game checks its own tuning and composition (2026-12-31; ROADMAP "CON1 leftovers"; not released)

- **`<game>_headless --check-files`** (module game 0.2.97) checks `game.tuning` with its presets, `game.compose` and `tables/flow.table` against the game's code, and prints each finding with its line: a name the tuning doesn't have (with the closest one), a value that doesn't fit, a system that isn't in the build, a wrong order. Until now a misspelled tuning line was only a warning in the log of a running game. Exit code 1 on an error.
- **`MkQA --check`** (0.17.2) runs it when the game is built, together with the checks of the editor and the tools.
