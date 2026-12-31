## Old saves can be checked

Module game 0.2.90.

- The windowed game takes `--user-folder <folder>`: saves, settings and keys are read and written there, also in automated runs. Replays and crash reports don't go to it.
- `game::readSave` prints `Save loaded: <path> (version N)`, and `Save problem: <path>: ...` as a warning for unknown fields, bad values and saves from a newer version.
- MkQA's old save tests use both (`tests/saves/<name>/*.save`).
