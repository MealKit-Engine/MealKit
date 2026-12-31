## Stability of the tools (2026-12-31; MkKit 0.20.0, MkRender 0.35.1, MkQA 0.11.1, MkAudio 0.25.1, MkUI 0.39.1, MkFx 0.12.1; not released)

Every suite tool's tests and window commands were run under AddressSanitizer and UndefinedBehaviorSanitizer.

- **Maximizing a panel** (double click on a tab, Shift+Space; every tool and the editor) read freed memory on every frame after it folded a split of the layout, which could crash the app. Fixed in MkKit.
- **Lost graphics device** (a driver update or a hung driver): MkRender writes the unsaved work to its recovery folder at once, says why it closes, and offers the work at the next start. Before, up to ten seconds of work went and the window just vanished.
