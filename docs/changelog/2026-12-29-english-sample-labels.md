## English field names in the samples (2026-12-29; engine 0.9.75; module loc 0.2.5; source module `dialogue` 0.6.2; samples sandbox 0.3.29, coop 0.1.23, racing 0.1.2; not released)

- **An English editor shows English**: about 370 field labels, group names and object kind names in the sandbox and coop samples, and those of the two empty templates, were Korean in the code, so [Simulation State], [Tuning] and the inspector mixed both languages. They are English in the code now, with the Korean in `assets/strings/editor.ko.txt` (DECISIONS 2026-11-24). New projects have both. The racing sample was English already and has a Korean table now.
- **The game's own language list** leaves `editor.<code>.txt` out: the settings screen would have offered "editor.ko" as a language. The font check before a build skips these files too, because only the editor shows them.
- **Dialogue box**: it was 300 high whatever was in it, so three answers covered the question. It grows upward now.

MkRender shows object kinds and fields with the names from the code, so they are English there in every language.
