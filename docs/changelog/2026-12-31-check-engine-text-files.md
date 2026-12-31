## The project check reads the engine's own text files; places in a room can't be taken (2026-12-31; modules net 0.1.18; mkcontract 0.21.1; MkQA 0.17.1; not released)

- **`MkEditor --check-files`** also checks `.bindings`, `.feedback`, `.anim`, `.cutscene` and `.compose` files, with the readers the game uses, and `--write` takes them. `MkQA --check` shows what it finds with the line, and names the files whose lines a tool can't check. For `.compose` only the text is checked, not whether the systems fit the game's code.
- **[Text] window**: a `.compose` file is checked when it is saved, like the others.
- **A player's place**: clients get a one-way hash of the others' session tokens instead of the tokens, so a modified client can't come back as someone else. A place kept for a player who left goes by name only to the same installation: someone who comes back from another PC gets a free place instead. After a host change the installation isn't known and the name still counts.
- **Chat**: the host takes at most 16 lines at once from a client, then one per half second.

Only on Linux: the editor and MkQA compile, the check was run on the three samples and on damaged copies, and the `net` tests pass with the memory checkers. The full test run, Windows and macOS are left to the end.
