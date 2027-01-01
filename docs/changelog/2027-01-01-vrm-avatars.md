## VRM avatars, unlit materials (2027-01-01; ROADMAP "Anime-style multiplayer games" 4; modules asset 0.29.0, game 0.2.106, render 0.27.0; MkRender 0.62.0, MealKit-Contract 0.21.3)

- A `.vrm` file (VRM 0.x or 1.0) under `assets/models/` loads, cooks, renames and opens like a `.glb`. What makes it an avatar is the data inside, not the file name. Everything is read after the public specification, and 0.x values are converted the way UniVRM's own migration does it.
- `Model::vrm` (`asset/Vrm.h`): the humanoid bones with their 1.0 names (`asset::humanJoint(model.vrm, "head")`), the expressions, and how the eyes look at something (`asset::lookAt`, with eye bones or expressions).
- **Expressions are shape keys**: each is one morph target with its 1.0 name (`happy`, `blink`, `aa`), what its shape keys do together. So `setMorph`, the lip sync's `setMouth` and the sliders in Look Dev work without changes. 0.x names are translated (`joy` is `happy`, `a` is `aa`). `deform` applies the avatar's own rules: on or off only, and a smile that holds back the blink.
- **A VRM 1.0 is turned half around at import**, because it looks along +z in its file and models here look along -z. Animation files made on such an avatar turn with it.
- `KHR_materials_unlit`: the new material feature `kMaterialUnlit` shows the base color whatever the light. It shares bit 4096 with MkRender's terrain with eight layers, which no host sets.
- The base color's second UV set and texture transform go into the vertices at import, so no vertex or shader grew. Another texture of the material that stands elsewhere is left out with a note.
- MToon materials: `MaterialInfo::mtoon` keeps the values in 1.0's meaning, and the material is drawn with the toon look and outline of items 5 and 6 (`2027-01-01-toon-materials.md`).
- **The cooked model format is now version 10: mods with models must be cooked and packed again.**
- Content that has none of this imports as before: the meshes, skeletons and clips of the sample models have the same bits.
- Checked on Linux: generated 0.x and 1.0 files of the same avatar that must come out the same, damaged files, cook and mod cook, MkRender's golden pictures with a software Vulkan driver, and two public sample avatars (one of each version) on this computer only.
- **Unchecked**: Windows, macOS, browsers, a real graphics card, an avatar from VRoid Studio.
- Left out: spring bones and constraints (item 7), first person flags, the license and author data in the file, `.vrma` animations, expressions that change material colors or move textures, MToon's rim light, moving textures and extra pictures (matcap, rim, uv animation mask), textures with a place of their own beside the base color, and the curves of 0.x's look-at.
