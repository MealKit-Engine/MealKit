## 2026-12-31 Full test round before the next release

- `tools/check.ps1` runs whole on Linux in a session without a sound card or a graphics card (`xvfb-run`, lavapipe): the co-op capture no longer fails on "no output device", nor the empty template on ALSA's own "error" lines.
- `tools/check_docs.ps1` knows the files that live in MealKit-Contract, MkKit and the tools' own repositories.
