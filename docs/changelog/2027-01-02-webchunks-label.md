## A project setting's label in the editor's languages (2027-01-02; ROADMAP "First hour leftovers")

- **Fixed**: the label of the project setting "Browser build: asset folders downloaded after the game starts, ..." (`webChunks`) stayed English in the Korean editor and the other languages: its English text is written as two joined literals, which `tools/check_strings.ps1` did not see.
- `check_strings.ps1` joins such literals when the text holds a `;`, so the translation line counts as used.
