## Joints that follow others, avatar fixes (2027-01-01; ROADMAP "Anime-style multiplayer games" 4; module asset 0.32.0, MkRender 0.64.1)

Found with the VRM consortium's sample avatar Seed-san (VRM 1.0, by VirtualCast, Inc.; not in the repository), on this computer only.

- **Node constraints** (`VRMC_node_constraint`, in any glTF file): a joint turns with another one (`rotation`), only around one axis (`roll`: twist helpers), or points at it (`aim`). Before, such joints stood still: the avatar's mechanical arm stayed out to the side while its own arm moved. `asset::jointMatrices` and `skinPalette` apply them by themselves (`Skeleton::constraints`, `constrainPose`), whatever a clip says for those joints, in the game, the editor and MkRender. `jointPosition`, IK and `lookAt` see the pose without them.
- **Fixed: clips of an animation file played mirrored on a VRM 1.0 avatar in the game** (arms up instead of down) until the model was loaded again; MkRender had them right.
- **Fixed: the layout check refused `<model>.import` and `<picture>.import`**, so a project with import settings got a notice in the editor and could not be built for release. It now only warns when the file they belong to is gone.
- **The cooked model format is now version 13: mods with models must be cooked and packed again.**
- An anime look needs the scene's tone mapping off (it is on by default and dulls the colors), sun and sky together about as bright as white, and temporal anti-aliasing on in the project settings (thin outlines look dotted without it).
- Checked on Linux with a software Vulkan driver: all engine tests, MkRender's tests and golden pictures, the avatar in the editor's Play. An exported game loads it cooked and runs; its picture was not looked at.
- **Unchecked**: Windows, DirectX 12, macOS, browsers, a real graphics card. `roll` and `aim` only on generated files.
