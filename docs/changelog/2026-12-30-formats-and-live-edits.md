## File formats written down, one check command, live edits of screens and effects (2026-12-30; engine 0.9.77, not released)

- **Unsaved edits show in the running game**: the MkUI Designer and MkFx send a screen or an effect to a game or a playing editor before it is saved (`assets/preview`). Closing the tool or saving goes back to the file. A lost connection is taken up again.
- **One check command**: `MkQA --check --project <folder>` checks every file of a project with the tool it belongs to (MkQA 0.11, and the MCP tool `mealkit_check_project`). Each tool has `--check-files`, `MkEditor` too for tables.
- **Formats**: every file the engine and the tools read is written down in MealKit-Contract `docs/FORMATS.md`.
- **Fuzzing**: the file readers of the engine (`mealkit_fuzz`, run by GitHub on Linux), the contract and the tools are fed broken files. Faults found and fixed: crashes and memory leaks on damaged `.ogg` files (patched `stb_vorbis`), crashes on numbers out of range in effects and prefabs.
