## MkUI: Indic and Thai text is shaped (2026-12-31; ROADMAP "MUI8. Text shaping"; engine 0.9.79; MkUI 0.43.0; not released)

The Designer shapes Indic scripts, Thai, Lao, Tibetan, Burmese and Khmer with HarfBuzz. A game gets the same when the engine is configured with `-DMKUI_HARFBUZZ=ON` (off by default; it downloads HarfBuzz 15.1.0, and the game then ships HarfBuzz's license).

Checked on Linux only; Windows and Mac wait for the end of the tool work.
