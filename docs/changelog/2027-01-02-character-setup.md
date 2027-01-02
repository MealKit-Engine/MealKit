## Drop in a character and play it (2027-01-02)

- **MkRender 0.73.0, Character Setup**: drop a `.vrm` avatar (or a `.glb` with a skeleton) into the scene editor, press **Set up**, and it has animations, its toon look, swinging hair, a collision capsule and its place in the game. The window lists what is left to do by hand, and **Undo setup** takes it back. Without a window: `MkRender --setup-character <model> --project <folder>`.
- **Starter clips**: `models/animations/starter_clips.glb` also has `jump`, `fall` and `land`.
- **Template Empty**: draws the players with the model under **Character > Character model** (empty, as before: boxes) and plays `assets/animation/character.anim`. New files: `source/view/Characters.h` and `.cpp`.
- **Template Rules in Luau**: its characters walk, jump, fall and land, not only stand and run.
- **Sample sandbox**: hair and clothes of a character model swing and it blinks. A model with textures keeps its own colors instead of being painted in the player's (**Player color on the model**, `tint`).
- **Module asset 0.36.2**: two animation files with a clip of the same name are information in the log, not a warning.
- Tried on Linux with Seed-san (VirtualCast, Inc.) in Empty, Rules, Co-op and Arena, and with a VRoid-built avatar (pixiv Inc.'s VRM1_Constraint_Twist_Sample) in Empty and Rules. Not tried: a VRM 0.x file exported from VRoid Studio, Windows and macOS, dropping a file with a real mouse from a file manager.
