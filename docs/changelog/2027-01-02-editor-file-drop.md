## Files dropped on the editor (2027-01-02)

- **Drag files or folders from the file manager onto MkEditor** (Windows and Linux) and they are copied into `assets/`: models to `models/`, pictures to `textures/`, sounds to `sounds/`, fonts, `.cube` and prefabs to their folders, or the [Assets] folder they were let go on when the layout allows the file there. Until now they were ignored. The originals are never moved.
- Nothing is written over without asking: **Keep Both**, **Replace** or **Skip**. Files the editor doesn't take are named.
- A `.gltf` or `.glb` brings its buffers and pictures and `.import` settings; missing ones are named. Its pictures go to `textures/<folder>/<model>/`, because the layout check refuses pictures in `models/`, and the copy of the model names them there. MkRender's own import still puts them beside the model.
- A `.vrm` or a model with a skeleton leads into MkRender's Character Setup (`MkRender --setup-character`, shown as a dry run first). Without MkRender the editor says so.
- For code: `WindowDesc::acceptFiles`, `Window::takeFileDrop` (WM_DROPFILES, XDND), `platform/UriList.h`, `editor/AssetImport.h`.

Not tried: Windows (not compiled), a real file manager (XDND was tested with a test sender).
