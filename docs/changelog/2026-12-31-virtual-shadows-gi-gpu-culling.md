## Virtual sun shadows, screen space global illumination, GPU culling (MkRender 0.57.0, module game 0.2.102)

All off by default, not in browsers.

- New project setting `virtualShadows` (with `virtualShadowTexel`, `virtualShadowLevels`, `virtualShadowPages`): sun shadows stay sharp near the camera and far away. With `shadowSunSoftness` the edges widen away from the contact.
- New project setting `screenSpaceGi` (with `screenSpaceGiIntensity`, `screenSpaceGiRadius`, `screenSpaceGiRays`): lit surfaces color what is around them, without placing a volume. High quality only.
- New project setting `gpuCulling` (with `gpuOcclusionCulling`, on): the graphics card leaves out objects outside the view and objects hidden behind others. The picture stays the same. Helps scenes with thousands of objects; no occluder boxes needed.
