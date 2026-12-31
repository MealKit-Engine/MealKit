## Global illumination volumes in scenes (2026-12-31)

- New built-in kind `gi_volume` (area, view only, outside the content hash; module-scene 0.6.0) with a strength. The smallest one around the camera, else the nearest, replaces the project's fixed probe GI box (`probeGi*` settings, which still work without a volume).
- `render::applyPostAreas` (module-render 0.24.0) picks it, so games that call it need no change. The samples don't call it yet. MkRender places and shows it.
- MkRender: `FrameParams::giCenter`, `giHalfExtent`, `giIntensity`. When the box changes its probes start empty and fill 8 a frame.
- **Unchecked**: compiled on Linux and seen in MkRender once. Tests, DX12 and a real graphics card come at the end.
