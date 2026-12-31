## Area lights and occluders in scenes (2026-12-31)

- **Area lights**: `point_light` has `areaWidth` and `areaHeight` (module-scene 0.5.0). With both above 0 it is a glowing rectangle facing the object's +z. `render::addSceneLights` (module-render 0.23.0) reads them, so games need no change. No scene format change.
- **Occluders**: new built-in kind `occluder` (area, view only, outside the content hash): a box that hides what is wholly behind it from the camera. `render::addSceneOccluders(scene, list)` in the view's `drawScene`; the empty template and the sandbox call it, older games add the line. The other samples don't yet.
- MkRender places both (**Add > Area light**, **Add > Occluder**) and shows their effect in the scene view.
- **Unchecked**: compiled on Linux only. The tests, DX12 and a real graphics card come at the end.
- The sample level (`level.scene`) moved to the sample-sandbox repo, where it belongs: a sample sync had deleted it from here, and the shots `level_view` and `level_close` need it.
