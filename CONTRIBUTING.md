# Contributing to MealKit

Thanks for helping. MealKit is in beta (v0.x): the `GameInstance` API and the file formats may still change between versions (MealKit stays a 0.x beta; `docs/ROADMAP.md` "Versions"). The full guide for working on the engine is in the documentation ("Engine developer guide"); this file holds the rules that change together with the code.

## Before you write code

- Read the plan in [`docs/ROADMAP.md`](docs/ROADMAP.md), the decisions and the "Deferred / not included" table in [`docs/DECISIONS.md`](docs/DECISIONS.md), and the implementation answers in [`docs/CODING_MODEL.md`](docs/CODING_MODEL.md) ("one answer per problem").
- A design question that isn't answered there starts as an issue. It gets a row in the decision log, agreed on before code is written.
- A feature is done when it is used in a reference sample (`samples/sandbox`, `samples/coop`; they are fetched from their own repos, see `docs/SAMPLES.md` for changing one together with the engine: `tools\sample.ps1 local on <name>`, commit and tag the sample, `local off`, `bump`). When it is done, it is removed from `docs/ROADMAP.md` (which lists only work that is left) and the details go to a file of their own in `docs/changelog/` (its README has the name and form), not into `docs/CHANGELOG.md`: a release collects them there.

## Developer Certificate of Origin

Contributions are accepted under the [Developer Certificate of Origin](https://developercertificate.org/); there is no CLA. Sign off every commit with `git commit -s` (a `Signed-off-by: Name <email>` line), which states that you may submit the change under this repository's license: code MIT, sample assets CC0 (except the fonts, SIL OFL; see `samples/*/ASSETS.md`).

## Absolute rules

- Always 3D and multiplayer by default: `net` is an engine module in the default preset, and determinism rules hold for every game, with or without it. The default preset stays light and fast; features over its budget are opt-in with no GPU cost when off.
- OS APIs are called only inside `engine/core/platform/src/mealkit/platform/<os>/`, graphics APIs only inside MkRender's `mkrhi` backends (separate repo `<workspace>/tools/MkRender`, pinned in `third_party/mkrender`; `modules/rhi` is the glue, `tools\check_platform.ps1`). The renderer uses only `rhi::Device`/`CommandList`, and shader bindings have one shape in `shaders/Bindless.hlsli`. DX12 is the reference backend; a graphics feature is done when it works on Vulkan too. No external RHI libraries, no OpenGL/DX11.
- Console SDKs and code built on them (NDA) never go in this repository.
- The engine builds only the deterministic simulation, lockstep networking, the renderer and the editor; everything else uses finished external tools and libraries. Workflows with no suitable free tool become separate MealKit tool repositories (MIT).
- Simulation code (`samples/*/sim/`, a project's `source/sim/`, `modules/physics`) follows the determinism rules in `docs/CODING_MODEL.md`: no CRT trigonometry (`mealkit/core/DetMath.h`), `/fp:precise`, only `Pcg32` for randomness, fixed iteration and body creation order, and state that lives across ticks is a `MEALKIT_FIELD` inside `WorldState`. Game `sim/` is checked by SimCheck at build time.
- Don't change `CROSS_PLATFORM_DETERMINISTIC=ON` or the disabled AVX/FMA in the Jolt options (`cmake/MealKit.cmake`). Clang/GCC use `-ffp-contract=off`; `-ffast-math` is forbidden. No platform branches (`#ifdef`, per-platform libraries) in simulation code.

## The product's name

The product is **MealKit Engine**. Use the full name in every place people see it first: a page's or README's title and first mention, window titles, about and help text, the installer, release titles and store listings. Later mentions on the same page may say MealKit. "MealKit" alone is also a word for food, so the full name is the one to search for and protect. Repository and folder names, code (`mealkit::`, `MEALKIT_`), commands, file names and formats, the user folder and the Mk tool names don't change: changing them would break projects and installs.

## Code style

- C++20, `.clang-format` at the root. Comments, log messages and scene file keys are English.
- Editor text is English source in `tr("...")`/`trl()`/`trf()` with the Korean translation in `engine/res/strings/ko.txt` (`tools\check_strings.ps1`).
- When usage changes, update the documentation repository (MealKit-Docs) in English and Korean in the same change.

## Build

Windows with Visual Studio 2022 (or Build Tools) with C++:

```bat
build.bat            :: Release: build\windows\Release\bin (sandbox.exe, coop.exe, headless, tests)
build.bat Editor     :: build\windows\Editor\bin\MkEditor.exe
build.bat Export     :: shipping folders in samples\<name>\export\<os>\<name>
```

Other configurations: `Debug`, `Profile` (Tracy), `ClangCL`, `Vulkan`, `VulkanEditor`, `Presets`; the full list is in the header of `tools/build.ps1`. Linux builds the same configurations with the X11 + Vulkan front end (`pwsh build.ps1 Editor`, `pwsh build.ps1 Release`); `pwsh build.ps1 Headless` builds only the headless targets and tests (macOS and Linux CI). To check that build on Windows before pushing (core only, clang-cl, as CI builds it on Linux/macOS): `build.bat HeadlessOnly`, then `tools\ci_test.ps1 -Bin build\windows\HeadlessOnly\bin -Name local -Out build\ci-local`.

## Checks

**Before every push**, on Linux (the first time: `bash tools/prepush_setup.sh`):

```sh
pwsh -NoProfile -File tools/prepush.ps1              # the engine: static checks, headless build, the tests of what changed since main
pwsh -NoProfile -File tools/prepush.ps1 -Repo ../MkAudio   # a suite repository: its build, and the tests a changed file can affect
```

`-All` runs every test (before a release), `-BuildOnly` none. On machines with a shared folder (`/mnt/project-files/build-cache` or `MEALKIT_SHARED_CACHE`) the build scripts take what other machines compiled and share what they compiled themselves; before calling `cmake` yourself in a suite repository run `bash tools/build_cache.sh restore`, and `save` after it.

Add `-Windows` when the change touches files, threads, processes, windows or text: it also builds with clang-cl and runs the tests under Wine. Push finished work, not every step; each push starts CI again.

On Windows, run the checks that match what you changed:

| Changed | Run |
|---|---|
| Docs, `*.md`, comments only | nothing |
| Engine, sample or tool code | `powershell -ExecutionPolicy Bypass -File tools\check.ps1 -Changed` (preview with `-DryRun`) |
| One area | `tools\check.ps1 -Only render,editor` or `build\windows\Release\bin\mealkit_tests.exe --only net,physics` |

- Run `check.ps1` on its own (not while building or editing) and with the editor closed; logs are in `build\check\`.
- If you change simulation results on purpose, re-record `samples/*/replays/*.rec` with `tools\record_replay.ps1`, update scenarios with `<sample>_headless --test <file> --update-expected`, commit them in the sample repo, tag it, and `tools\sample.ps1 bump <name>` in the engine, in the same change.
- Multiplayer: `tools\mp_test.ps1 -Clients 3 -Ticks 900` (`-Headless`, distant peers `-Lag 120 -Jitter 30 -Loss 3`).
- CI (`.github/workflows/ci.yml`): a pull request builds Windows MSVC and Editor, Linux headless and the Linux X11 + Vulkan front end, and compares per-tick hashes across them; its run stops when it is merged. main adds clang-cl, the Presets and the exports (on another branch: start it by hand). Changes to `*.md` and `docs/` alone build nothing.
- macOS (`macos.yml`) runs on main only. A macOS failure on main is fixed next, and a release needs its newest run on main to be green.
- When a CI job fails for a reason outside the change (no machine, a download), start only the failed jobs again. When it fails for a real reason, fix it and run `prepush.ps1` before the next push.

## A change across several repositories

1. MkKit and MealKit-Contract go first. Wait for their CI **and** macOS before copying them into the tools, so that one fault doesn't become one in every tool.
2. Then the tools, then the engine with the new copies, then MealKit-Docs.
3. Each pull request brings its own file in `docs/changelog/`. `docs/ROADMAP.md` is edited once for the whole set, in the engine's pull request, not in each one.
4. Link the pull requests to each other, with the order to merge them.

## Adding an external library

A runtime library must be verified as deterministic if it touches the simulation and have a permissive license (MIT, BSD, zlib, public domain and similar).
Copy it into `third_party/<lib>/` at a fixed version with its `LICENSE` and a `mealkit.txt`, then regenerate `third_party/VERSIONS.txt` and `THIRD_PARTY_NOTICES.txt` with `tools\gen_notices.ps1` (never edit those two by hand).

## Reporting

- Bugs: open an issue and attach the bug report zip the game saves with F9 (its `info.txt`, log and input recording let anyone replay it).
- Security problems: see [`SECURITY.md`](SECURITY.md); don't open a public issue.
