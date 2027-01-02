## Every tool ships the licenses of what it links (2027-01-02; ROADMAP 1.0 checklist Q5; MkRender 0.70.3, MkUI 0.45.5, MkFx 0.19.1, MkAudio 0.31.2, MkManager 0.18.4, MkQA 0.19.2)

- Each tool's package now has `THIRD_PARTY_NOTICES.txt`: the tool's own license, then the full text for every library, font and icon set in its `third_party/`, for HarfBuzz (MkUI downloads it), and for the code with its own license inside SDL and Dear ImGui (their built-in fonts too).
- Written by each repository's `tools/gen_notices.ps1` from `third_party/<lib>/mealkit.txt` and the libraries' own license files, as the engine's are. Our copied libraries (`third_party/mk*`) need no `mealkit.txt`: their `VERSION.txt` and `LICENSE` say it.
- The test `<tool>_notices` fails when a library has no entry, a license file is gone, CMake downloads or looks for a library that has none, or the file is out of date. Copying another version of a library into a tool means running the script again.
- No shader compiler is shipped: DXC only runs while the tools are built, or from MealKit's download on the user's computer.
- MkManager's package and installer list the new file. A Manager updating itself from 0.18.3 or older copies only the files it knows, so the file arrives with the update after.
- Checked on Linux: each tool's tests and its package. **Unchecked**: Windows and macOS builds and packages, Windows PowerShell 5.1.
- Left as they are: Dear ImGui's Proggy fonts carry only a short MIT line in the source, and HarfBuzz ships no license text for the Unicode data its tables are made from.
