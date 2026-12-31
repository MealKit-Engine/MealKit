## Small fixes found by making a game

- A game window run with `--host --auto-start <n>` starts one match. Before, it started another each time it came back to the lobby, forever.
- `--state-trace` also writes positions, rotations, ids, colors and plain arrays.
- A scene object whose tag has no row in `tables/flow.table` gives a note in the log instead of a warning: the tag may be there for the game's own code.
- MkAudio 0.28.1: saving `sounds.events` keeps the comments in the file.
