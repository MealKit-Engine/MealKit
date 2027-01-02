# Engine tool scripts

Index of `tools/`, by task. Each script's header comment has the details and options. `.ps1` scripts run with `pwsh -NoProfile -File tools/<name>.ps1` (Windows PowerShell: `powershell -ExecutionPolicy Bypass -File`); "dot-sourced" ones are helpers for other scripts, not commands. From an agent shell, build through `<workspace>/.claude/scripts/mk-build.ps1`, not `build.ps1` directly.

## Build and package

| Script | What it does |
|---|---|
| `build.ps1` | The build for the engine and game projects, every OS (configs listed in its header) |
| `build_project.bat` | Windows entry for `build.ps1` with a project folder |
| `rebuild_editor.ps1` | Rebuilds the engine library when a running editor holds it |
| `build_deps.ps1`, `build_dirs.ps1`, `build_lock.ps1` | Dot-sourced: header-dependency safety, build folder layout, one build per tree |
| `package_engine.ps1` | Engine zip for MkManager |
| `package_tool.ps1` | Zip of a built suite tool for MkManager |
| `changelog.ps1` | Moves the entries of `docs/changelog/` to the top of `docs/CHANGELOG.md` (at a release) |
| `release_notes.ps1` | Release notes from the changelog, for MkManager |
| `release_index.ps1` | Adds a package to the release index (`-Channel preview`, `-Promote`), signs it (`-NewKey`, `-Sign`) |
| `build_times.ps1` | Seconds and compiles of the build after one edited file, for typical files (`-List` shows them) |
| `size_report.ps1` | Shipping exe size per library and module (from the linker map) |

## Checks and tests

| Script | What it does |
|---|---|
| `check.ps1` | All checks by group (`-Changed`, `-Only <groups>`, `-DryRun`); run only when the user asks |
| `prepush.ps1`, `prepush_setup.sh`, `windows-wine.sh` | Linux: what to run before every push, in the engine and with `-Repo` in a suite repository (`-Windows`: also clang-cl and Wine); installs what that needs; runs a Windows test program. Runs the tests of what changed (`-All`: every test) |
| `upgrade_test.ps1` | Projects made with the published releases (everyone's and the newest preview) are upgraded, built and replayed (`check.ps1 -Only upgrade`, and before a release) |
| `changed_areas.ps1`, `affected_tests.py` | Which checks and unit test areas a changed engine file needs (`check.ps1 -Changed`, `prepush.ps1`); which tests of a suite repository a changed file can affect |
| `build_cache.sh` | Shares compiled objects between machines through packed ccache files in a shared folder (`restore`, `save`, `status`) |
| `translate.ps1` | First drafts of a game's text in other languages: lists new and changed lines, checks and writes drafts, marks what a person reviewed. `check_translate.ps1` tests it |
| `check_context_access.ps1`, `check_layout.ps1`, `check_libs.ps1`, `check_modules.ps1`, `check_platform.ps1`, `check_public_headers.ps1`, `check_strings.ps1` | Static checks `check.ps1` calls (GameContext access, folder layout, tool runtime boundary, engine modules, platform layer, public headers, UI strings) |
| `ci_test.ps1`, `ci_compare.ps1` | CI: tests of one build; comparison of detmath bits and tick hashes across builds |
| `android_test.ps1` | `ci_test.ps1`'s tests on an Android device over adb |
| `codefree_test.ps1` | What a designer does by editing data only, checked on a copy of the sandbox's data without rebuilding |
| `soak_test.ps1` | Long matches without a window, solo and multiplayer: memory that keeps growing, players that drift apart |
| `mp_test.ps1` | Multiplayer determinism test (host + N clients, lag/loss, desync, late join, two devices) |
| `tutorial_game.ps1` | Builds the game of the manual's tutorial (Star Shrine) from the co-op sample and `tutorial_game/`; `.github/workflows/tutorial-game.yml` runs it by hand for Windows and Linux |
| `record_replay.ps1` | Fixed input recordings for CI (`samples/*/replays/*.rec`) |
| `desync_diff.ps1` | Compares two desync dumps |
| `compare_images.ps1` | Pixel comparison of two PNGs |
| `live_probe.ps1` | Live connection check and example client (tool contract) |
| `assert_samples.ps1` | Dot-sourced: stops when `samples/` differs from `samples.lock` |

## Modules, samples and suite libraries

| Script | What it does |
|---|---|
| `module.ps1` | Game modules: add, update, remove; `module.ps1 engine status\|sync\|bump\|local` for the engine's own |
| `module_engine.ps1` | What `module.ps1 engine` runs |
| `modules.ps1` | Old name of `module.ps1 engine` (forwards) |
| `kit.ps1` | Adds a module kit to a game project |
| `sample.ps1` | Reference samples: `status`, `sync`, `bump <name>`, `local on\|off` |
| `update_tool.ps1` | Pulls a suite library (`mkaudio`, `mkcontract`, `mkfx`, `mkkit`, `mkrender`, `mkui`) from its checkout into `third_party/` and regenerates notices. `update_<name>.ps1` are the old names |
| `gen_notices.ps1` | Regenerates `third_party/VERSIONS.txt` and `THIRD_PARTY_NOTICES.txt` (never edit those by hand) |
| `check_avatar_notices.ps1` | Checks that the notices of a game name its VRM avatars' authors and licences |
| `lock_repo.ps1`, `engine_modules_common.ps1`, `vendor_header.ps1`, `workspace_repo.ps1` | Dot-sourced: lock files, module locations, vendored-copy headers, finding repos in the workspace |

## Game projects

| Script | What it does |
|---|---|
| `new_project.ps1` | New project from a template or sample |
| `rename_project.ps1`, `move_project.ps1` | Rename or move a project |
| `upgrade_project.ps1` | Updates unmodified template files to this engine (modified ones get `.new`) |
| `convert_formats.ps1` | Old `@format table 1` data files to their own formats |
| `project_common.ps1` | Dot-sourced by the project scripts |
| `ide.ps1` | Writes `.vscode` (build tasks with problem matchers, launch and attach configurations) and `.clangd` for this OS; `new_project.ps1` runs it |

## Assets and generators (Python)

| Script | What it does |
|---|---|
| `fbx_to_glb.ps1` / `fbx_to_glb.py` | `.fbx` to `.glb` with Blender, no window |
| `blender-addon/` | Blender add-on (export and checks) |
| `make_sample_models.py`, `make_sample_sounds.py`, `make_sample_terrain.py` | Sample models, sounds, terrain |
| `make_empty2d_art.py` | Pixel art of the `empty2d` template |
| `make_editor_icon.py`, `make_suite_icons.py` | Editor and suite app icons (Pillow) |
| `gen_api_index.py` | `API.txt` per kernel folder and module (index for agents) |
| `relay.py` | WebSocket relay for multiplayer in browser builds |
| `nat_test.sh` | A match by room code between two simulated homes behind routers, through `relay.py`; `--loss`, `--lag` (Linux, root) |
| `relay_test.py` | Starts a relay and passes voice-sized packets between two members (`python3 tools/relay_test.py`) |
| `serve_web.py` | Serves a browser export locally with the COOP/COEP headers a voice game needs |
| `kits/` | Module kit definitions for `kit.ps1` |
