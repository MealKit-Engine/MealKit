## Upscaling and reflection probe blending (MkRender 0.43.0, module game 0.2.92)

- New project setting `upscaler`: `Bilinear` (default), `Edge` (sharp edges, with TAA) or `Temporal` (the full-size picture built from several frames).
- New project setting `probeBlendDistance`: reflection probes fade into each other and into the sky instead of switching per object (0, the default: as before).
