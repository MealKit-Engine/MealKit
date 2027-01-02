## Dynamic global illumination around the camera (2027-01-02; ROADMAP Tier 3 item 11; MkRender 0.72.0, module game 0.2.119)

Off by default, no cost when off, quality High only, not in browsers.

- **New project setting `dynamicGi`** (with `dynamicGiDistance`, `dynamicGiIntensity`): surfaces light and color each other around the camera without placing anything. A closed room is as dark as its windows leave it, a red wall tints the floor, a lamp lights the corners it can't reach. Works with the Pbr and Toon lighting models.
- **How**: four grids of light probes move with the camera. A probe remembers the surfaces it sees (color, normal, distance, own light) and a compute pass lights them again when the sun, a lamp or the sky changes; only probes that see something move, or that are new, are drawn again. The sun gets a shadow map of its own around the grid, so what is behind the camera counts too. A still scene adds no drawing.
- **Less light through walls**: a probe's view of a surface is compared with the distance to the point, and probes inside walls or under the ground are left out. `gi_volume` objects and `probeGi` use the same new probes, now 8 x 6 x 8 in the box, so levels that use them look a little different.
- **Tests** (`mkrender_golden`): a room lit through one window, realistic and toon, and how soon the light follows. On the software renderer, 45 frames after a lamp is switched on or off, a wall moves or a wall goes, the picture is within 1.2 of 255 steps of the settled one on average.

Opened in the coop and sandbox samples on the software renderer: no errors, and the open-air picture hardly changes.

Not checked: a real graphics card (speed and looks), DX12. Characters, water and see-through things are lit by it but throw no light. Colors made by a surface shader are not seen, only the material's.
