## Faster Windows builds and GitHub runs (2027-01-01; not released)

- **Release builds with MSVC link without link-time optimization by default** (`cmake/MealKit.cmake`, `MEALKIT_LTO`). With it MSVC compiles the whole program again in every link: on GitHub's Windows machines the Release build of the engine with its samples took 16 minutes with it and 6 without (medians of 13 and 29 runs). Exports always have it, as before. `MEALKIT_LTO=1` in the environment turns it on for a Release build. A build tree made before keeps its setting until it is deleted.
- **`build.bat Export` builds only what the export runs** (targets `game_cook` and `<name>_cook`): the game's Release program, which cooks the assets, and the build tools. Before, it also built the headless programs, the unit tests and the mod tools. `build.ps1 -Config Export -Target <name>_export` exports one game of several.
- **GitHub, pull requests**: a run stops when its pull request is merged or closed, because main's run tests the same code. A pull request builds MSVC Release and Editor, Linux headless and the Linux front end; clang-cl, the presets and the exports run on main.
- **GitHub, macOS**: on main only, and no machine waits any more for the Linux result before a Mac starts. The comparison with Linux looks for it at the end.
- **GitHub, compiler caches**: each Windows job keeps its compiled files in one cache (before, every file was an entry of its own, up to 155 of 1,600 couldn't be written, and pull requests pushed main's entries out). The Linux headless job has a cache, and the one of the Linux front end holds all three of its configurations. The suite repositories' Windows and Linux jobs had none and got one.
- **GitHub, export job**: two samples instead of three.

Where the time went (945 runs from 2026-12-31 19:00 to 2027-01-01 17:00 UTC): all 20 machines of the plan were busy at the worst times; a job waited up to 72 minutes for one. Pull requests, which are merged without waiting, took half of the machine time.

