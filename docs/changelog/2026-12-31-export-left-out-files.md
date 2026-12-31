## Export says which files it left out, and the downloads are easier to find (2026-12-31; not released)

- **`build.ps1 Export` ends with the files that are not in it**: a file only the game's code names (like a player model) stays out of the pack unless `packInclude` lists it. That was one warning among hundreds of build lines above "Export OK"; now the warnings are repeated below it, with what to do.
- **The README and the manual start with the ready-made builds**: Windows and Linux packages of the engine and the tools have been in every release, but the README didn't mention them and "Getting started" began with building the engine, so a new user on Linux built everything from source.

Checked on Linux: a new co-op project exports with its player model, and with the model taken out of `packInclude` the export names it at the end. Not checked: Windows PowerShell 5.1.
