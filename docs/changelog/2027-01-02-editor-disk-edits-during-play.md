## 2027-01-02 Editor play: edits on disk are not play changes, start warnings once

- A value edited in `assets/view.tuning` (or `game.tuning`) on disk while the game plays is no longer counted in "Values changed during play", and Revert leaves it. The dialog asks only about what was changed in the editor.
- A match start's warnings ("Scene has no GoalArea") show once in editor play, not twice: the shadow World of the determinism check starts without repeating them (module game 0.2.131, `log::Quiet`).
