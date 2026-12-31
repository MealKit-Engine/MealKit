## 2026-12-31 Navigation meshes baked on a Mac

- Baking a navigation mesh on an ARM Mac gives the same file as on a PC. The Mac's compiler merged multiplications and additions in Recast, so the sandbox's level came out with 215 polygons instead of 257 and the check of baked files failed there.
