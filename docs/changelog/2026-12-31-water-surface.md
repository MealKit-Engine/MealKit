## Water surfaces in scenes, and one glowing object (2026-12-31)

- A `water` object draws its own surface when its new field `surface` is on (module-scene 0.9.0, view only, outside the content hash; off by default so scenes with a water model stay as they are, on in objects MkRender adds). Colors, clearness, waves, foam, caustics, wet shore and mirroring are fields too.
- The engine draws it (`render::SceneWater`, module-render 0.25.0, called by module-game 0.2.101 and the editor), so games need no code. MkRender 0.54.0: `WaterSurface.h`, one sheet per object with its vertices dense near the camera, for a pond or a sea to the horizon, and murky fog under water.
- `render::instanceEmissive(flags, strength)`: one instance shines in its own color (up to 7.75 times), for lanterns, windows and lit buttons.
- **Unchecked**: compiled on Linux (Editor), looked at in MkRender and in the sandbox's play view; MkRender's golden pictures pass on Vulkan. Module tests, Headless, DX12, WebGPU and a real graphics card come at the end.
