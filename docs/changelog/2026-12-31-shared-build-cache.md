## Faster builds and tests in cloud sessions (2026-12-31; not released)

- **Compiled objects are shared between machines** (`tools/build_cache.sh`): one packed ccache file in a shared folder (`MEALKIT_SHARED_CACHE`, or `/mnt/project-files/build-cache` where that exists). `tools/build.ps1`, `tools/prepush.ps1` and `tools/prepush_setup.sh` take it at the start and add to it at the end when 20 or more files were compiled. Objects nobody used for 3 days leave it. Without a shared folder nothing changes.
- **A second checkout finds them too** (`cmake/MealKit.cmake`, `MEALKIT_CCACHE_ANY_FOLDER`, on where the shared folder is): paths are hashed relative to the repository. Precompiled headers are off then: they hold the full paths of the checkout that made them, and one taken from another folder stops the compiler ("could not find file ... referenced by AST file"). Turning them off cost nothing here: 391 s against 399 and 468 s for a whole editor build.
- **`tools/prepush.ps1` runs the tests of what changed**: the unit test areas, and replays and multiplayer when the change can reach the simulation, from the table `tools/check.ps1 -Changed` uses (now `tools/changed_areas.ps1`). In a suite repository `tools/affected_tests.py` asks Ninja which tests use a changed file. A file neither knows runs everything. `-All` runs every test, `-BuildOnly` none.
- **`check.ps1 -Changed` left out most unit tests of modules**: it looked for test areas in `engine/tests/Tests.cpp` only, not in the modules' own `tests/` folders. Fixed. Changes in `camera`, `voice` and `script` no longer run everything.
- **A game project compiles the engine once**: with a module selection of its own, the default target also built the complete engine beside the project's variant. A new empty project's first Release build has 777 steps instead of 967.

Measured on a 4-core cloud machine, engine editor build in a new build tree: 468 s before; 10 s from the shared cache in the same folder, 28 s in another folder. Unit tests, replays and multiplayer: 79 s; a UI change: 7 s, a network change's unit tests: 37 s.

Not tried: Windows (the changed PowerShell scripts ran on Linux with pwsh only) and macOS.
