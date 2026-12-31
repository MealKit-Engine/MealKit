## Cutscenes without code and camera keys (2026-12-31; modules camrig 0.4.0, matchflow 0.3.2; MkRender; not released)

- **Cutscenes from rules** (`camrig` 0.4.0): the flow action `camrig.cutscene.play` plays a cutscene when something happens. `matchflow.roundEnd` is now named `won` or `lost` (0.3.2), so a row can tell them apart. The co-op sample's views play them.
- **Camera keys** (MkRender, Cutscene window): fly the view, pick a time and press **Key from view**. The move is saved as a glTF with an animated camera, so the engine plays it like one from Blender.

Not tested: compiled on Linux only.
