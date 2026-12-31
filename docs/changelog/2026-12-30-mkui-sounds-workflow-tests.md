## Widget sounds, languages, the Designer's workflow and click tests (2026-12-30; ROADMAP MUI4 to MUI7; engine 0.9.76; MkUI 0.38.0, modules ui 0.9.0 and game 0.2.87; sample coop 0.1.24; not released)

- **Sounds on widgets**: `sound press|focus|change|open|close|refuse <event>` on a node, in a style or for the whole game in `ui/theme.ui`. The `ui` module reports them (`System::sounds()`), the game frontend plays them. The co-op sample clicks.
- **Languages**: stand-in texts (longer, with accents) in the Designer's preview and checks, and `fonts <language> <file> ...` in the theme.
- **Designer**: find and replace across screens, paste look, rulers and own guides, hide and lock, back and forward, an Assets panel, the modules' screens in Files, unsaved edits shown in a running game, merging with a file changed on disk.
- **Tests and cost**: clicks recorded as a test (`art/ui/tests`, `MkUI --ui-test`), layout time and draw calls in [Runtime], `MkUI --diff` and `--merge`, `MkUI --drive` to test the Designer itself.

Not here: text shaping (#18) and haptics (E2).
