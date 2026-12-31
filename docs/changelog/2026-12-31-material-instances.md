## Material instances (2026-12-31; ROADMAP RD6 of MkRender; asset 0.27.0; not released; compiled, not tested)

- **The file**: `assets/materials/<name>.material` (`@format material 1`) names a base glTF material (`base <model file>.glb#<material name>`) and may override `baseColor r g b a`, `metallic`, `roughness` and `emissive r g b` (linear). No tiling: the renderer has none per material.
- **Choosing it**: an object's `field material materials/<name>.material`. View only like before: not in the content hash, no scene version bump.
- **Drawing**: `ModelCache::withMaterial` makes a renderer material of its own for the instance; `reloadChanged` updates it in place when the file or its base model changes.
- **Shipping and renames**: the cook step reaches the `.material` file from the scene and the base model from the file's text; asset renames rewrite both.
- **Editor**: `materials/` is an asset kind folder for the layout check, and `.material` files open in the [Text] window.
- MkRender makes and edits them from the Material Library.
