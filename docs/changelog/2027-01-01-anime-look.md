## Anime look: toon colors as painted (2027-01-01; ROADMAP "Anime-style multiplayer games"; MkRender after 0.65.0)

The default tone mapping (AgX, punchy) dulls toon colors and turns near-black hair flat black. Nothing in the engine's or the scene format's defaults changed, so existing projects and scenes look as before.

- **Anime look** button in MkRender's Environment window (also in its right-click menu): tone mapping off, and a sun and sky that add up to about 1, so a lit surface shows its texture's own color. It sets ordinary scene lines; the sun's direction, fog and sky picture stay.
- A toon or VRM model put into a **new, unsaved scene** that has no other model and untouched light gets this look by itself, in the same undo step. In a scene that is a file already, MkRender only says where the button is.
- With tone mapping off the window says what goes with it (exposure, bloom, vignette, grain, LUT, FXAA) and greys those rows out. **Smooth edges** there turns on temporal anti-aliasing (`taa`) for the project, if it is off.
- New projects from the templates **Empty** and **Rules in Luau** start with this look and `taa true`. `upgrade_project.ps1` doesn't touch either in a project made before. The sample games and Empty 2D stay as they were.
- **Known limit**: in a scene without tone mapping the player's brightness, color-blind filter, bloom, FXAA and HDR highlights have no effect, as before. A neutral tone curve that keeps them would fix it.
- Checked on Linux with a software Vulkan driver, with a public sample avatar on this computer only. **Unchecked**: Windows, macOS, a real graphics card, the new templates in the game window. The pictures of the two templates in New Project still show the old colors.
