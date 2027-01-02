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
- **First start with MkRender 0.76.0** (large shaders are built in the background), nothing in the driver's cache, same PC with other programs running: sandbox 8.5 to 2.8 s on DirectX 12 and 42 to 8.9 s on Vulkan, coop 13.3 to 2.7 s and 43.5 to 10 s. On Vulkan one frame of 83 to 143 ms follows in the first 15 s. Later starts take 0.6 to 1.6 s with and without it. Quitting 3 s into the first start ends cleanly, and the normal frame time is unchanged.

## Tests stay off the screen (2027-01-02)

- **MkEditor `--hidden`**: no window on the screen and no sound, also for the player windows of `--play --players n`. It still draws, so `--capture` works. `--mute` is the sound alone. `--portrait` never shows its window.
- **MkRender `--hidden`** (MkRender 0.77.1, MkKit 0.23.3; other tools get it with their next copy of the kit). `--render-golden` never shows its window.
- `tools/check.ps1` and `tools/mp_test.ps1` use them, the performance baseline too: on that PC a hidden window gives the same frame time as a shown one (3.31 ms).
- **`module.ps1 engine status`** no longer reports `game` and `input` as changed on a fresh download: their repositories hold files with the "Vendored copy" line of an older version, and only that line differed. Both sides are compared without it. What is left of its time is asking GitHub for each module's newest tag.
