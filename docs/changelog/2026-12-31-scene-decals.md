## Decals as scene objects (2026-12-31; ROADMAP "Visual feedback proposals" A; modules scene 0.6.0, render 0.24.0, game 0.2.96; MkRender 0.49.0; not released)

- **A new kind of object, `decal`**: a box that projects a picture onto the surfaces inside it, along its y axis: signs, dirt, road markings, scorch marks. Fields: `image`, `tint`, `opacity`, `order` (which one is on top) and `fadeDistance`. It is view only, so it isn't in the content hash. The scene format stays as it is.
- **Games draw it without code**: the engine adds the decals of the scene (`ctx.scene`) to every view. A scene with decals turns the renderer's decals on by itself; the project setting `decals` is only for the pictures that feedback rows leave.
- **In MkRender**: Add > Decal, with a picture picker, drawn as in the game.
- **In the editor**: decal objects show while editing and playing, and the pictures of feedback rows too, which only the game itself drew before.

Untested so far: everything compiles on Linux (Vulkan); nothing was run. Try by eye: a decal on a floor and across a wall corner, two overlapping ones with different `order`, the fade distance, split screen, and a scene with no decals next to it.
