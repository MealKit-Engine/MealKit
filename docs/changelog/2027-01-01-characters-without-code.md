## Characters and held weapons without code (2027-01-01; modules asset 0.36.0, render 0.29.0, game 0.2.114, script and rules 0.1.3; MkRender 0.70.0; not released)

Found by making an anime co-op game as a new user: with the rules in Luau every player was a box, a thing with a VRM model stood in its T-pose, and a weapon in the hand needed C++.

- **The template Rules in Luau draws characters**: players and things whose model has a skeleton stand, run, turn to where they go, swing their hair and clothes, and show the trails and effects of their `.import` file. The model, its animation states, a weapon and where it is held are set in [Tuning] (`character.*` in `assets/view.tuning`). A new project starts with a small figure and `assets/animation/character.anim`.
- **Rules play animations**: `emit("Attack", p)` is also a trigger for the `.anim` file of that player or thing, and the fields the rules declare are its parameters (`-> down if down`). A kind of thing can have its own file: `animation = "slime"`. In C++: `rules.playerValues()`, `thingValues()`, and `Event::thingKind`, `thingSlot`, `thingGeneration`.
- **`hold` in the `.import` file**: `hold models/weapons/sword.glb grip on Draw off Sheathe` keeps a model at an attach point wherever `render::addDeformed`, `addModel` with `DeformStates` or a scene draws the character, with the held model's own trails. Without `on` it is always held. A model held by a held model is left out.
- **MkRender: Hold it in the game**, in [View] > Animation > **Hold a model at a joint**, writes that line for the weapon in the preview. Held models are listed below with their attach point and events.
- **Export packs held models**, and also pictures that only a `trail` line names, which were missing in an exported game.

Projects made from the template before keep their boxes: copy `source/view/Characters.*` and the changes in `Draw.cpp`, `ViewTuning.h` and `GameSession.cpp` to get this.
