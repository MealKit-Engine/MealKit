## MkQA: engine search, code coverage, hitches (2026-12-31; ROADMAP QA11; MkQA 0.17.0, module game 0.2.94; not released)

- **Search the Engine** (`--bisect <test> --engine`): the search for a breaking change over the engine's commits, with the game as it is now.
- **Code coverage**: `build.ps1 -Config Coverage` (headless game with clang line counters, Linux and macOS) and MkQA `--run-tests --coverage`: lines run per file of the game, and an HTML report.
- **Hitches**: the game writes every frame's time beside the benchmark report (`<report>.frames`, module game 0.2.94); MkQA draws them, counts hitches and takes `budget hitches <n>`.

Checked (Linux, software Vulkan): on a new project from the empty template, the engine search named the breaking commit, coverage gave per-file numbers, a benchmark wrote its frame times and the window drew them. Not tried: Windows, macOS.
