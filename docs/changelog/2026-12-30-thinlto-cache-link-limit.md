## ThinLTO cache, and links that keep to the PC's job limit (2026-12-30; not released)

- **ThinLTO cache** (`cmake/MealKit.cmake`, `MEALKIT_THINLTO_CACHE`, default ON): Linux Release and Export builds with clang and lld keep the results of link-time optimization in `<build tree>/lto-cache` (at most 2 GB, lld prunes it), so a relink optimizes only what changed. Deleting the build tree deletes the cache. ccache doesn't cover this: it stores compiled files, not links.
- **Links keep to `CMAKE_BUILD_PARALLEL_LEVEL`**: each ThinLTO link uses every core, so a build limited to 4 jobs could still run four such links at once. When the variable is set in the environment, these builds link one program at a time with that many ThinLTO threads. Without it nothing changes.
- **lld stays the Linux linker**: mold saved at most about 0.2 s on an Editor link and was no faster with ThinLTO (13.7 s against 12.7 to 12.9 s for `sandbox`).
- **Measured on Linux** (14 threads, `sandbox` Release link by itself): 13 s without the cache, 0.14 s with a filled cache and nothing changed.

Not here: a time for a relink after an edit, the Windows cross build (`WindowsExport`) and MSVC. Checked by configuring with the option on and off; the engine hasn't been built with it yet.
