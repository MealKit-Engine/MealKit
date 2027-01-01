## Animation layers (2027-01-01; ROADMAP "Anime-style multiplayer games" 8; module asset 0.30.0, MkRender 0.63.0)

- `.anim` files have layers: `layer <name>` after the character's states, with `mask <joint> [weight]`, `additive [clip]` and `weight <parameter or number>`, then states of its own. An `empty` state shows what is under the layer. The format stays `anim 1`; an older engine reports the new lines.
- `asset::updateAnim`, `animPose` and `animMorphs` play them, so games need no code change. All layers see the same parameters and triggers. `AnimInstance::layers` holds their playback.
- Going back while a layer is still fading goes on from where it is, so a tapped fire button doesn't make the arms jump. The other states fade as before.
- View side only, like the states: nothing enters the simulation or the content hash. The same parameters, clips and time steps give the same pose bits on one build.
- MkRender's **State preview** plays the layers, and an event added to the last state before a layer goes to the right place.
- Checked on Linux: unit tests, replays (also with a layered file in the sandbox), scenarios, 4-peer multiplayer, MkRender's tests and golden pictures with a software Vulkan driver, and by eye in MkRender and the sandbox.
- **Unchecked**: Windows, macOS, browsers, a real graphics card, real characters and additive clips made in Blender, the frame time with many layered characters.
- Not covered: layers in step with the states' cycle, masks that keep the upper body level in world space while the hips turn.
