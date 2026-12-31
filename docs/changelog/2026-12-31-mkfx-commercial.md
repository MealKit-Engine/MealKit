## MkFx toward commercial quality: templates, built-in pictures, motion over life, baking (2026-12-31; MkFx 0.14.0; engine 0.9.77, not released)

- **Start from something finished**: 19 templates in New effect (muzzle flash, hit impact, fireball, campfire, rain, portal, firework ...) and 16 built-in particle pictures, two of them flipbooks, written into `assets/textures/mkfx/` when an effect takes one.
- **Emitters**: `offset`, `arc`, `shell`, and over a particle's life `speedScale`, `orbit`, `radial`. The engine plays them (its copy of `mkfx` is updated); old files give the same particles. Emitters that use one are moved by the processor, not the graphics card.
- **Whole effect**: resize or retime in one step; bake into a flipbook with transparency (`--resize`, `--retime`, `--bake`).
- **Left for later**: particles lying flat on the ground (needs the renderer), a graph of the particle count over time, the new controls on the graphics card.

Checked (Linux): MkFx's tests, pictures of every template and baked flipbooks. **Not checked**: Windows, macOS, DX12.
