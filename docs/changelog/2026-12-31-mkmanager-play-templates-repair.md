## 2026-12-31: MkManager 0.17.0 (ROADMAP "Manager features", toward the commercial hubs)

Compared with Unity Hub, the Godot project manager and the Epic launcher:

- **Import a folder of games** (`--import <folder>`): every game inside, not only one project folder.
- **My templates**: [Save as Template...] keeps a copy without builds and history; New Project and `--new --template <Name>` start from it.
- **Play** (`Ctrl+Enter`): builds Release and starts the game without the editor. **Open in Code Editor**: `tools/ide.ps1`, then VS Code.
- A project row names a git branch other than main.
- **Installed engines**: [Check Files] against the list written at install (`.mkfiles`), [Repair] puts back what differs from the package
  (`install.ps1 verifyengine` / `repairengine`). Engine and tool installs stop at once when the disk has too little room.

Checked on Linux only; Windows and macOS wait for the check after the tools work (user's choice, 2026-12-31). Play was tried with an engine
checkout under software Vulkan. Open in Code Editor and Repair against the published index were not tried by hand.
