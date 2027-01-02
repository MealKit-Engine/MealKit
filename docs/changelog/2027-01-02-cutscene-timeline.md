## Cutscenes on a timeline (2027-01-02; modules asset 0.37.0, render 0.30.0, camera 0.2.0, game 0.2.119; MkRender 0.73.0, MealKit-Contract 0.22.0; source module `combo` 0.2.0)

- **A cutscene has more than a camera**: characters with animations and expressions, objects of the scene that move, hide or play an animation, sounds, voice lines, effects and subtitles (`.cutscene` version 2, CONTRACTS). Files of version 1 stay as they are. A cutscene without a camera leaves the game's own one on.
- **MkRender's Cutscene window** is the timeline for it: drag, stretch, double-click to add, place things in the view, undo, play. "Play in the editor" shows it with sound.
- **Games need no code**: `camera::Brain` puts the cutscene's moment in the frame (`FrameParams::staging`), `render::SceneDraw` moves, hides and animates the objects and draws the actors, `game::Frontend` plays sounds, effects and subtitles. Only `hidePlayers` asks the game: `Brain::hidesPlayers()` where it draws its characters. `Cutscene::playable()` says whether a cutscene can play (`clip` alone may be empty now).
- It is view only. Moved objects keep their collision; objects inside a moved object don't come along.
- **Combo moves on a timeline**: [Modules] > combo > Moves.
- Fixed: closing the editor during play could crash on Linux, when a game had added a section to the benchmark report.

**Verified (Linux)**: unit tests of the new parts, all headless tests, MkRender's tests with the pictures; by hand under Xvfb: both windows, the editor's preview and a match of the co-op sample (characters, subtitles, hidden players). **Not verified**: Windows, macOS, DX12, and how it sounds (no sound device here).
