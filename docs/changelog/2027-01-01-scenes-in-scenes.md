## Scenes made of smaller scenes (2027-01-01; MkRender ROADMAP RD10; module scene 0.11.0)

- A scene placed in another one is a prefab instance whose file is a `.scene` (`docs/DECISIONS.md` 2027-01-01). MkRender keeps its objects whole in the larger scene with `prefab` and `override` lines, so overrides, apply, revert, nesting, undo and co-edit are the ones prefabs have. The game loads one file, as before.
- New built-in kind `group` (marker, in the content hash, no fields): nothing of its own, other objects under it. One stands over each placed scene, so it moves as one thing. Its item number in the `prefab` line is 4294967295, because the smaller file doesn't have it.
- MkRender: drag a scene from Assets, **Place at the origin**, **Open the placed scene**, a click takes the whole placed scene first. Saving a scene also writes the scenes and prefabs that hold it (`updateHolders` in `tool/SubScene.h`), straight or through another one; a file with lines the reader would drop is left alone with a message. `--check-prefabs` and `--update-prefabs` cover placed scenes.
- A file that holds itself changes nothing and is reported, for prefabs too.
- Checked on Linux: unit tests in MkRender and module-scene, `tests/edit_e2e.py`, and the sandbox's arena placed in an empty scene: 300 ticks headless with the same state as the arena itself.
- **Unchecked**: the game's window, Windows, a real graphics card. Placing a scene of 5,000 objects takes 3.5 s.
- Not covered: parts of a level that load and unload while playing (the third stage of MkRender's ROADMAP), and scatter layers that move with a placed scene.
