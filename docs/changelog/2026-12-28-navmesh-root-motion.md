## Baked navigation meshes and movement from animations (2026-12-28; ROADMAP #15 and #16; engine 0.9.74, physics 0.4.0, scene 0.4.1, sim 0.7.0, asset 0.18.0, game 0.2.81, editor 0.2.83; not released)

- **[Scene] > Bake Navigation Mesh** works out where characters can walk in the open scene and writes `assets/navmesh/<scene>.navmesh`. It starts the game's headless exe, so the mesh is made of the collision a real match has. A button in the viewport toolbar shows the mesh over the scene. Command line: `--bake-navmesh`, `--check-navmesh` (exit code 2 when the file is old), both with `--scene`.
- **In a match**: `asset::loadSceneNavMesh(scene, physics, navMesh)` in `World::reset`; false without a file, so a game can keep to the grid. The file is in the content hash and ships with its scene. Dev builds say in the console when the scene changed after the bake. Settings: `navmesh.*` in `mealkit.project`.
- **Hills**: the mesh follows the floor to within `navmesh.maxHeightError`, and slopes up to `maxSlope` are no longer dropped.
- **Root motion in the simulation**: a row of `assets/tables/motion.table` (model, clip, joint, speed, scale, vertical) becomes whole millimeters per tick; `MoveIntent::driven` moves the character by it, with walls, steps and slopes as usual. `rootMotion <joint> sim` in the `.anim` state takes the same travel out of the picture.
- **Co-op sample** (0.1.17): chasers find their way on the baked mesh of the hills and lunge at a player in reach. Its recording and one scenario were made again. The sandbox sample is unchanged and its recording still plays back.
- `Scene::name`, `PhysicsWorld::staticTriangles`. `GameInstance` API version 32: game code has to be built again.

Not here: dynamic obstacles, jump links between two parts of a mesh, crowds.
