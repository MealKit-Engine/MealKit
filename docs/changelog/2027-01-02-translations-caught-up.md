## Translations caught up, and a check for missing text (2027-01-02; not released)

- **New texts in all nine languages** (machine translated): the Rules in Luau template's character and weapon fields, the samples' newest field labels, MkRender 0.70.4 (holding a model in the game) and MkAudio 0.31.3 (a value's speed).
- **`tools/translation_status.ps1 -Check`** fails when a text is missing in any language. It now also looks at the samples' module screens, the New Project names and summaries (`templates/templates.txt`) and at languages that have no file at all. The manual has its own report (MealKit-Docs `tools/build.py status`).
