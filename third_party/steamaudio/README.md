# Steam Audio (only the HRTF)

Directions for headphones, for games that link `mealkit_hrtf`. Everything else of Steam Audio (reflections, occlusion by ray tracing, baking) is compiled in the library because its files need each other, but MealKit doesn't use it and the linker drops it.

"Steam Audio" is a trademark of Valve Corporation. The name is here only to say where the source is from.

## What is here

| Folder | From | Notes |
|---|---|---|
| `core/` | Steam Audio 4.8.1, `core/src/core` | unchanged files. Left out: IPP, FFTS, vDSP, Embree, OpenCL, Radeon Rays, TrueAudio Next, AVX, tests, tools, `library.cpp` (looks for a `phonon.dll`; nothing calls it) and `hrtf.cpp` with the built-in table |
| `generated/` | `flatc` run on `core/*.fbs`, and the version header | no code generator runs in a build |
| `deps/pffft` | PFFFT e0bf595c98ded55cc457a371c1b29c8cab552628 | float only |
| `deps/libmysofa` | libmysofa 1.3.3, dd315a8ec1fee7193d40e4a59b12c5590a4a918c | reads the SOFA file |
| `deps/zlib` | zlib 1.3.1, 51b7f2abdade71cd9bb0e7a373ef2610ec6f9daf | only unpacking, names prefixed with `z_` |
| `deps/flatbuffers` | FlatBuffers 1.12.0, 6df40a2471737b27271bdd9b900ab5f3aec746c7 | three headers, one line changed: `TableKeyComparator::operator=` is deleted, because newer clang refuses its body (`tools/update_steamaudio.ps1` does it) |
| `data/cipic_124.sofa` | CIPIC database, as shipped with Steam Audio | copy it to a game's `assets/hrtf/`. It isn't packed from here |
| `ours/`, `CMakeLists.txt`, `mealkit.txt`, this file | MealKit | |

The commits of the libraries are the ones `core/build/dependencies.json` of Steam Audio names.

## Updating

Source: `https://github.com/ValveSoftware/steam-audio`, tag `v4.8.1`. SHA-256 of the archive GitHub made of the tag: `a685cc0eedc45a58aa2a994b6597387babdc67cb1e31d9a5d3ba298238ab08d5` (GitHub may pack it differently later; the files count).

```
pwsh -NoProfile -File tools/update_steamaudio.ps1 -From <steam-audio folder> -Deps <folder with pffft, mysofa, zlib, fb> -Flatc <flatc>
pwsh -NoProfile -File tools/gen_notices.ps1
```

## Rules for its user

- Load a SOFA file (`IPL_HRTFTYPE_SOFA`). The built-in table is a stand-in of one byte, so `IPL_HRTFTYPE_DEFAULT` must not be used.
- Only `<phonon.h>` is in the include path.
- On the web, an error inside the library ends the program unless the build turns C++ exceptions on.

## What was tried

MkAudio's CI (`.github/workflows/ci.yml`, job "Opus and Steam Audio") builds this folder on Windows, Linux, macOS, Android arm64 and the web, and plays a sound through it on all of them except Android. It prints how much a program grows; the numbers of 2026-12-27 are in `docs/CHANGELOG.md`. Reading the table takes a few hundred ms.
