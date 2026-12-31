## Terrain holes (RD5)

- A terrain can have holes: they are cut and filled with the Hole brush of MkRender's scene editor and stored in the alpha of the heightmap PNG (gray + alpha, alpha 0 = hole). A hole sample takes away every triangle that uses it: in the view, the collision, raycasts and height queries. Heightmaps without holes are read as before, with the same content hash.
- Module asset: `Heightmap::holes`, `asset::kNoHeight` (what `terrainHeights` gives for a hole; games that pass those heights to `createHeightField` need no change).
- Needs an MkRender with the Hole brush in `third_party/mkrender` only for editing with it; the engine reads the holes itself.
