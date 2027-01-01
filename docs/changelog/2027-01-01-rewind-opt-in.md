## Recording for rewind is opt-in, and a long session test (2027-01-01; not released)

- **Solo play in the editor no longer keeps its past by default.** Before, every solo play kept each tick's inputs and hash and a snapshot of the whole state every 150 ticks, 40 of them. **Record for rewind** in the play options turns it on, and so does the clock button on the bar during play: rewinding then reaches back to that tick. Turning it off frees the memory. The editor remembers the setting (`playRewind`).
- Pause (`F6`) and step (`F7`) work without it. Replays and bug reports are always recorded, as they are opened to look around in.
- module-game: `SimDebug::setRecording`, `kApiVersion` 36 (rebuild the game code). Multiplayer matches keep their 3 snapshots for desync dumps as before. The agent link's `agent/state` tells `recording` in its timeline.
- **`tools/soak_test.ps1`**: long matches without a window, solo (with the shadow simulation) and multiplayer. Fails when a process keeps growing after the first quarter of the run, on a desync, or when the players end with different states. `-Minutes 240` plays four hours per match.
