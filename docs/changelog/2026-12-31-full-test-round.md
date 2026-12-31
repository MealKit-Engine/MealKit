## 2026-12-31 Full test round before the next release

- `tools/check.ps1` runs whole on Linux in a session without a sound card or a graphics card (`xvfb-run`, lavapipe): the co-op capture no longer fails on "no output device", nor the empty template on ALSA's own "error" lines.
- `tools/check_docs.ps1` knows the files that live in MealKit-Contract, MkKit and the tools' own repositories.
- Run on Linux for engine 0.9.94: all of `check.ps1` (43 checks, among them the editor, pictures against the references, new projects and exports), the Vulkan validation layer, the browser export, the unit tests, replays and file fuzzing with the memory checkers, and the Windows unit tests under Wine. Faults found were in the tools and modules: MkQA and MkRender on macOS, MkRender's render pass dependencies and its soft sun shadows in a browser, `camrig` and `matchflow` offered to engines they don't build on.
