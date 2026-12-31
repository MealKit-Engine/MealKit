## Graphics quality, first group (2026-12-31; MkRender 0.41.0, asset 0.21.0, game 0.2.91; not released)

New project settings, all off by default:

- `physicalShading`: energy-keeping specular highlights, Disney diffuse, specular antialiasing, glTF ambient occlusion maps and clear coat (PBR lighting model).
- `shadowCascades` goes up to 4, with `shadowCascadeBlend`, `shadowSplitLambda` and `shadowSmoothFilter`.
- `autoExposure` with its limits and speeds (not in browsers).
- `proceduralSky`: a sky worked out from the sun that lights a scene without a sky HDRI.
