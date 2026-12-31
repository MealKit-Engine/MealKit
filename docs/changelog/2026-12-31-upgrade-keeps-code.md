## Upgrading a project keeps your game code

- `tools/upgrade_project.ps1 -Source` no longer overwrites game code you edited or deletes files you added. Files you didn't touch move to the new sample; for one that both you and the sample changed, the sample's version is left beside it as `<file>.new`. `-Force` does what `-Source` did before (with a backup). A project made before this has no record of its game code, so there every file that differs counts as edited.
- The upgrade says when engine modules in the project's `modules/` are older than the engine's, and the command that updates them. A fix in a module (such as the keyboard menus of 0.9.87) reaches a project only that way.
- `tools/rename_project.ps1` keeps the record of the sample a project came from; it was lost before.

Checked on Linux with a co-op project: clean, edited, renamed and forced. Not checked: Windows PowerShell 5.1.
