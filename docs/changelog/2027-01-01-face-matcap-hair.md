## Face shadow picture, matcap, rim light and hair highlight (2027-01-01; ROADMAP "Anime-style multiplayer games" 11; module asset 0.31.0; MkRender 0.64.0)

- New values for toon materials (`kMaterialToon`), set per material in MkRender's material window or in `.material` files (`asset/MaterialInstance.h`):
  - **Face shadow picture** (`faceShadowTexture`, `faceShadowCenter`): the shade of a face painted by hand (an SDF face shadow map). Gray is how far the sun may turn from the face's front before a spot goes dark. It is painted for a sun on the right of the picture and mirrored for the left; it turns with the head's joints and with the object. Only the sun uses it, point and spot lights shade by the normals.
  - **Matcap** (`matcapTexture`, `matcapColor`) and **MToon's rim light** (`parametricRim...`, `rimMultiplyTexture`, `rimLightingMix`).
  - **Hair highlight** (`hairHighlight...`): a ring around the head that turns with it and follows the camera a little, with a picture for color and one that makes the line jagged from strand to strand.
- **VRM avatars now show the matcap and rim light their author set**, so avatars that have them look different from before. Other content draws the same pixels: everything is off while its color is black or it has no picture.
- glTF extras and Blender panel: `mealkit_parametricRimColor`, `mealkit_parametricRimFresnelPower`, `mealkit_parametricRimLift`, `mealkit_rimLightingMix`, `mealkit_hairHighlightColor`, `mealkit_hairHighlightPosition`, `mealkit_hairHighlightWidth`, `mealkit_hairHighlightSoftness`. Pictures and the face shadow are set in `.material` files only.
- **Cooked format 12**: mods with models have to be cooked again with this engine's `mealkit_modcook`.
- Limit: a `.material` on an object replaces all materials of its model. To give a face shadow picture to the face alone, the face has to be a model (and object) of its own.
- Left out: moving MToon textures.
- Checked on Linux with a software Vulkan driver, also with a real VRM avatar split into face and hair. **Unchecked**: Windows, macOS, browsers, a real graphics card, the cost, a playing game.
