## Toon look and outlines per material (2027-01-01; ROADMAP "Anime-style multiplayer games" 5, 6 and 10; modules asset 0.29.0, game 0.2.106, render 0.27.0; MkRender 0.62.0)

- `kMaterialToon`: one material is shaded like VRM's MToon (shade color, shift, hard or soft edge, ramp, received shadows, even ambient light) while the rest of the scene stays physically lit.
- Outlines (`kMaterialOutline`) can keep their width on screen, take a width picture and the surface's light, and follow smoothed normals so hard edges don't tear them open. The renderer makes those normals with the mesh: when a material instance turns them on, its meshes are made again.
- **VRM avatars are drawn this way without setup**: shade color and picture, shift, outline and its color come from their MToon materials, in the game, the editor and MkRender.
- `.material` files have the new lines (`asset/MaterialInstance.h`), with pictures of their own. Cooking compresses those pictures; `mealkit_modcook` does it for a mod. Older engines take a file with the new lines as broken.
- glTF extras and Blender panel: `mealkit_toon`, `mealkit_shadeColor`, `mealkit_shadingShift`, `mealkit_receiveShadow`, `mealkit_giEqualization`, `mealkit_outlineWidthMode`, `mealkit_outlineSmoothNormals`, `mealkit_outlineLightingMix`.
- Fixed in MkRender: a model that is loaded in the middle of a frame (the editor's Look Dev does it) made the graphics card read materials that were not there yet. With the software driver the editor crashed.
- All of it is off by default: scenes without it draw the same pixels.
- Left out: MToon's rim light, matcap and moving textures (item 11). Outlines thinner than a pixel look dotted from far away.
- Checked on Linux with a software Vulkan driver. **Unchecked**: Windows, macOS, browsers, a real graphics card.
