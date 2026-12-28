## UI pictures and sounds load in the background (2026-12-28; ROADMAP Tier 5 #22, the last part; engine 0.9.74, MkUI 0.34.0, MkAudio 0.23.0, MkRender 0.30.1, ui 0.5.0, audio 0.1.18, game 0.2.82; not released)

- **UI pictures**: the job workers read and decode them, and `ui::System` uploads what is finished within `modelStreamBudgetMs` a frame. Opening a screen asks for every picture its file names, hidden parts too. Until one is there its place is empty, with its final size; a picture from a field shows the one before it. `ctx.ui.preload`, `preloadImage` and `imagesLoading` are for loading screens.
- **Sounds**: clips without a bank are decoded by the workers from the start of the game (`bankLoaded("")`, `bankProgress("")`), and the files of music and streams are read there. A sound or track that needs a file that isn't read yet starts a moment later.
- **Packs**: a large file that a worker reads no longer holds up the main thread's lookups, and decompressing holds no lock. `readFileStart` reads the first bytes of a file.
- Project settings `uiImageStreaming` and `soundStreaming` (both on) turn it off. The editor loads at once, as before.
- **MkRender**, web: when the GPU took more than 3 seconds for a frame, its timer buffer was used again while the browser still held it, and the browser refused the whole next frame. What that frame uploaded was lost (letters missing from then on). It takes a new buffer now.

Measured (Linux Release of the co-op sample, software Vulkan on 4 cores, so only the main thread's own time is given; settings off and on, same build):

| What | Off | On |
|---|---|---|
| 24 pictures of 512 x 512 on a part of the HUD that appears during the match: that frame's UI | 236 and 256 ms | 0.6 ms |
| 40 sounds of 4 s without a bank: `audio.init` at the start | 286 and 298 ms | 8 and 10 ms |
| 12 models (20,000 triangles, a 1024 x 1024 texture each) drawn for the first time during the match, `modelStreaming` | 122 ms in one frame | 2.4 to 5.5 ms a frame for 12 frames |

The stutter that is left: loading those pictures takes 1 to 5 ms a frame while it lasts, and about 10 ms in the two frames that add a page to the atlas (a 2048 x 2048 texture). One upload isn't split, so a very large picture or model goes over the budget. SVGs and letters are made when they are first drawn, and the first use of a pipeline is the driver's. The length of a whole frame was not compared: software rendering takes 100 ms for one.

Web (`WebExport` of the co-op sample, Chromium with software WebGPU, Dawn 2dbf4a96 for Tint): title, menu, lobby and a match with the player's model, the chasers and the subtitles of its sounds (nobody listened); 8 pictures on the HUD came one after the other without a thread. The page still has one atlas page: more than about nine pictures of 512 x 512 on the screen at once are loaded again every frame there, as before.

Checked: `mkui_tests`, `mkaudio_tests`, all of `mealkit_tests` (Release). Not checked: Windows and macOS by hand, a real sound device, a real GPU.
