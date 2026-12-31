## Event actions and four new audio effects (2026-12-31; MkAudio 0.26.0; not released)

- **Actions**: an event can play or stop other events, set a snapshot or a global parameter, or change the music when it starts or ends, after a delay if wanted (`do` lines in `sounds.events`). A played event can stay with its parent. MkAudio has an Actions section and checks them.
- **Effects**: a filter with resonance (low-pass, high-pass, band-pass, notch, peak), a noise gate, a phaser and a bit crusher, on buses and events.
