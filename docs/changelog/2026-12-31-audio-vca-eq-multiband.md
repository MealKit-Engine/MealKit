## VCA faders, parametric EQ, multiband compressor and smooth random (2026-12-31; MkAudio 0.27.0; not released)

- **VCA faders**: one volume over several buses, wherever they are in the tree (`vca NAME VOLUME`, and `vca NAME` on a bus). Game code can't turn them yet: `ctx.audio` has no call for it.
- **Effects**: a four-band parametric EQ, its curve drawn in MkAudio (also for the filter and the EQ), and a three-band compressor.
- **Smooth random**: a new LFO shape that glides from one random value to the next.
