## Small shader variants: half the frame time on integrated graphics (2027-01-01; MkRender 0.70.1)

- **The cause**: the main pixel shader carried the code of every effect, and that code costs time on every pixel, also where it never runs. Engine 0.7.20 drew the sandbox in 2.2 ms, 0.9.113 in 7.6 ms on the same PC.
- **The fix**: a frame that uses none of the rarer effects draws meshes without special materials with a small shader, about an eighth of the code. The per-material toon look is only in the shader of meshes that have such a material. The renderer chooses by itself, and no setting changes.
- **Scenes that use such an effect** gain less: terrain, water, height fog, physical shading, procedural sky, probe GI, blending reflection probes, many lights (Forward+), area lights, shadows of point and spot lights, soft or smooth sun shadows.

Measured with `--benchmark 15`, average of two runs, alternating: engine 0.9.113, DX12, Intel(R) Graphics (Core Ultra 5 125U), 1280×720, vsync off. In ms:

| Sample | Frame before | Frame after | Opaque pass before | Opaque pass after |
|---|---|---|---|---|
| sandbox | 7.55 | 3.32 | 6.37 | 2.14 |
| coop | 6.53 | 3.32 | 5.62 | 2.20 |
| racing | 5.33 | 2.83 | 4.39 | 1.58 |

One racing run with the fix had a single frame of 250 ms; the cause is unknown. Other graphics cards and Vulkan on Windows are not measured.

For renderer work: a new feature in `PSMain` that reads the frame constants needs `!kPlain` in `Forward.hlsl` and a line in `writeFrameConstants`, or the small shader ignores it.
