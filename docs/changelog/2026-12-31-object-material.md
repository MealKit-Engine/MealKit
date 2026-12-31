## A material chosen per object (2026-12-31; ROADMAP RD6 of MkRender; engine 0.9.86, scene 0.5.1, asset 0.24.0, render 0.23.1; not released)

- **The `material` field**: any object may have `field material <model file>.glb#<material name>`. That material replaces all materials of the object's model (and of a scatter layer's model). It is view only like `anim`: not in the content hash, and the scene format is unchanged. A game kind that declares its own `material` field keeps it, as with `surface`.
- **Drawing**: `models.withMaterial(e.model, scene::materialField(e))` instead of `models.get(e.model)`; both empty templates and MkEditor's scene view do. Mesh data isn't kept after upload, so the first request reads the model's file again and uploads a second set of meshes, which are kept. A changed model or material file rebuilds them.
- A missing file or name draws the model with its own materials and warns once. Shipping packs need the material's model, which the cook includes like any other.
- MkRender picks the material in the Inspector.

Not here: games made before this and the samples still call `get` (they show the model's own materials); one material per model, not one per material slot.

Released as module-scene 0.5.1, module-asset 0.24.0 (also terrain holes) and module-render 0.23.1. The engine lock already holds later versions of all three that include them.
