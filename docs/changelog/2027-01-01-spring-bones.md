## Spring bones, thin outlines (2027-01-01; ROADMAP "Anime-style multiplayer games" 7; modules asset 0.30.0, render 0.27.1; MkRender 0.62.1)

- Hair, tails and skirts swing (`asset/SpringBone.h`). A VRM avatar's own spring bones are read, 0.x (`secondaryAnimation`) and 1.0 (`VRMC_springBone`), with their sphere and capsule colliders and the center joint. Any other model with a skeleton gets them from `spring` and `springcollider` lines in `<model>.import`; `springs off` leaves out a VRM's.
- They run in `asset::deform` on the finished palette, so `render::addDeformed`, `addModel` with `DeformStates` and `SceneDraw` with `options.deforms` have them without changes, the editor too. `Model::deforms()` is now also true for a model with spring bones.
- **Only drawn**: by view time, not in the simulation, replays or the content hash.
- The motion is the specification's reference algorithm, at most 1/60 s a step with the forces scaled to the time, so it looks about the same at every frame rate.
- **Differs from the specification**: the faster a character travels, the less of its speed swings its strands (half at 4 m/s). VRM files are tuned for standing and walking; at running speed their hair flew level. The target is the animated pose, not the rest pose, so a clip may move hair as well.
- **Thin outlines** (MkRender): an outline under 1.5 pixels wide is drawn that wide and fades into the surface's color. A character far away no longer has black dots around it.
- **The cooked model format is now version 11: mods with models must be cooked and packed again.**
- Checked on Linux: unit tests (frame rates of 30, 60 and 240, length, colliders, center, respawn, the same hair in a 0.x and a 1.0 file, the `.import` lines, cooked files), two public sample avatars in the editor on this computer only (3 to 7 microseconds per character and frame), MkRender's golden pictures with a software Vulkan driver.
- **Unchecked**: Windows, DirectX 12, macOS, browsers, a real graphics card, an avatar from VRoid Studio.
- Left out: wind on spring bones, settings for them in MkRender's window, a preview in MkRender, and the extensions `VRMC_springBone_extended_collider` (planes, insides) and `VRMC_springBone_limit`.
