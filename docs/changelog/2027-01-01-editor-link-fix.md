## Fixed: the sandbox did not link in the Windows editor (2027-01-01; module ui 0.10.2, dialogue 0.7.1, sample-sandbox 0.3.34)

- In the editor on Windows, a game's library can only call what `mealkit.dll` exports, and mkui's own functions aren't among it. Dialogue 0.7.0 called one through `ui::System::runtime()`, so 0.9.103 failed there. `ui::System::scrollTo` is the engine's name for it, and dialogue 0.7.1 uses it (it needs engine 0.9.104).
- Linux exports everything and doesn't show such a call. After an Editor build, `nm -DC --undefined-only build/linux/Editor/bin/<game>_game.so | grep ' mkui::'` lists them; nothing should come out.
