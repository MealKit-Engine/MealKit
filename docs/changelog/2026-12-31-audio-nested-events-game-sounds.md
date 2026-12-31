## Events inside events, the game's own sounds and VCA faders from code (2026-12-31; MkAudio 0.28.0, audio 0.1.21; not released)

- **Events inside events**: a clip called `event:NAME` starts that event, so a random list can pick between events and a timeline can hold them. MkAudio has **Add event**.
- **The game's own sounds**: `ctx.audio.playWith("say", path, position)` (and `play2DWith`) plays an event with a sound file the game chose, such as a player's recording. It takes the place of the part called `slot`, or of every clip that would play.
- **VCA faders from code**: `ctx.audio.setVcaVolume(name, volume)`.
