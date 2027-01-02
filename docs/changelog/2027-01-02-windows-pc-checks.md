## Checked on a Windows PC: 0.9.125, a faster first start and faster checks (2027-01-02)

Engine 0.9.125 on Windows 11 with integrated graphics (Core Ultra 5 125U, Intel(R) Graphics, 1280×720, vsync off). These numbers say nothing about stronger cards.

| Frame, ms | sandbox | coop | racing |
|---|---|---|---|
| DirectX 12 | 3.35 | 3.30 | 2.51 |
| Vulkan | 4.82 | 4.31 | 3.44 |
| DirectX 12, `dynamicGi` on, 0.9.125 | 10.34 | 8.76 | |
| DirectX 12, `dynamicGi` on, MkRender 0.76.0 | 7.43 | 6.48 | |
| Vulkan, `dynamicGi` on, 0.9.125 | 15.51 | 14.30 | |
| Vulkan, `dynamicGi` on, MkRender 0.76.0 | 12.94 | 11.98 | |

- The pictures of both backends look the same. Particle node graphs play in a game, on the processor and on the graphics card. The Event Graph, Story, cutscene, Character Setup, placement rule and particle graph windows open, and the editor's question about unsaved work does what each answer says.
- **`tools/check.ps1`** runs on Windows PowerShell 5.1. What failed was the checks, and is fixed:
  - `sample.ps1 status` and `module.ps1 engine status` started a git process or two per file, about 55 s for the samples. The live connection check's game had ended by then. They now compute git's file ids themselves (1 s on Linux).
  - **MkEditor `--play --frames n`** counts frames only once the match runs. A fast PC was done with 300 frames before two players had connected.
  - `gen_api_index.py --check` no longer calls a file with Windows line endings out of date.
  - The Vulkan editor checks are skipped in an installed engine, which can't build that editor.
