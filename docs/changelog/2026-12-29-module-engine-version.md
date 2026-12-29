## Modules name the exact engine they need (2026-12-29; not released)

- `engine` in a module's `module.txt` can be `0.9.74`: 0.9 engines from 0.9.74 on. `0.9` still means every 0.9 engine.
- `tools/module.ps1`, the editor's Modules window and MkManager offer the newest version that fits the engine. A project's module is never "updated" to an older version.
- The registry lists quest 0.2.0 and dialogue 0.4.0 to 0.6.0 with engine 0.9.74, because they don't build with older ones. Engines up to 0.9.74 (0.9.74 too) keep offering quest 0.1.0 and dialogue 0.3.1; from the next engine on, the newer ones are offered.
