## AI agents see pictures and write tests (2026-12-28; ROADMAP MCP1, MCP3; MealKit-Contract 0.20.0, MkQA 0.9.0, MealKit-MCP 0.5.0; not released)

- **Pictures**: `mealkit_capture`, `mealkit_render`, `mealkit_effect_preview` and the screenshot of a bug report come back as pictures, not only as the path of a file. Large ones are made smaller for the answer; the file stays as it is.
- **Marks**: every tool of MealKit-MCP says whether it only reads and whether it can change someone's work, and which arguments it needs. A missing, unknown or wrong argument is refused by name before anything runs.
- **Progress and cancel**: tests, builds and renders report how far they are. A cancelled call stops the program it started and everything that one started; a write to project files that has begun is finished.
- **The manual and `API.txt`**: `mealkit_docs_search` and `mealkit_docs_read`, and as MCP resources. The download of MealKit-MCP has the manual in it (MealKit-Releases puts it there).
- **Protocol**: MCP 2026-07-28 beside the older versions.
- **Reports and replays**: `mealkit_qa_report` (values, call stack, end of the log, screenshot), `mealkit_qa_open` (in MkEditor, at the tick of the report), `mealkit_qa_make_scenario` (a test of it).
- **Scenario tests**: `mealkit_scenario_fields` lists what a test can check, with the values after a tick; `mealkit_asset_edit` and `mealkit_asset_undo` take `tests/<name>.scenario`; `mealkit_qa_tests` runs one test, tags, a suite, again and again, with random input, or as `mp_test` with clients, lag, jitter and loss.
- **MkQA in a terminal**: `--fields`, `--write` / `--undo-write`, `--open`, `--show --files <folder>`, and `--run-tests` reports progress to a program that started it. The field picker in its window also shows the values of a test with a recording.
- **MealKit-Contract**: `WriteRules::folder`, for a tool whose files aren't below `assets`.
- **Checked (Linux)**: `node --test` in MealKit-MCP, `ctest` in MkQA and MealKit-Contract. Through the MCP server with the built tools, on the sandbox sample: a scene rendered and seen, a report shown, opened in MkEditor and captured there, a test made of it, a test written, run (one that fails too) and undone, `mp_test` with a lag of 0 and 60 ms, a run cancelled with no game left behind.
- **Not checked**: anything by hand on Windows and macOS (`docs/ROADMAP_HUMAN.md`), and the release workflow with the manual in the package.
