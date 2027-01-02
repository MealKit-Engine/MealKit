## First drafts of game translations (2027-01-02; user's pick of seven tool ideas, number 7; MealKit-MCP 0.7.0)

- `tools/translate.ps1`: lists a game's new and changed text per language, checks drafts (placeholders, tags, characters no font has, much longer than the source) and writes them. It translates nothing and sends nothing anywhere.
- `art/translations/<language>.txt` records drafts and reviewed lines with a hash of their source. A line a person wrote, approved or edited is never overwritten: a new draft is kept as its suggestion.
- MealKit-MCP: `mealkit_translation_status`, `_todo` and `_write` (preview first, `undo`), so the game maker's own AI agent does the translating. After a write MkUI lists text that doesn't fit its screen. Approving is left to a person.
- `tools/check_translate.ps1` tests the script (in CI, `check.ps1` and `prepush.ps1`).
- Manual: "Drafts in other languages" (English and Korean).
- Not built: a translation service with the game maker's own key.
- Checked on Linux with PowerShell 7, the MCP tools also against a built MkUI. **Unchecked**: Windows PowerShell 5.1, drafts of a real agent session.
