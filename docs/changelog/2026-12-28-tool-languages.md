## Tool languages from files (2026-12-28; ROADMAP KIT5; engine 0.9.70, MkKit 0.17.0, MkManager 0.12.0, MkQA 0.8.0, MkFx 0.9.0, MkUI 0.32.0, MkAudio 0.21.0, MkRender 0.29.0; not released)

- **Language files**: the Korean of MkManager, MkQA, MkAudio, MkUI, MkRender and MkFx moved from their code to `strings/ko.txt`, that of the kit to MkKit's `strings/ko.txt`. The build puts both beside the program (`mkkit_app_strings`). A new file there is a new language; no code lists them. The format is the engine's (`English = translation`).
- **Language packs** installed in MkManager (Settings > General > Language packs) now also work in the tools. A line whose printf formats differ from the English is left out.
- **First start**: the editor and the tools take the system's language, English when there is no file for it. Before, everyone started in Korean. A language already chosen stays.
- **Translation tests**: each tool's strings test checks every language file for missing lines, lines written twice and other printf formats.
- **MkManager** carries Korean inside too, because an older Manager updates it without the new folder.
