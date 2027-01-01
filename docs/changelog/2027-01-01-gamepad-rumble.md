## Gamepad rumble (2027-01-01; ROADMAP "1.0 checklist" G10; modules feedback 0.9.2, settings 0.3.2, game 0.2.116)

- A reaction of `game.feedback` has the new keys `rumble` (heavy motor, 0 to 1), `rumbleHigh` (light motor), `rumbleSeconds` and `rumbleFrom`, so a Luau rule's `emit` or a C++ tick event rumbles a pad with no code. The pad is that of the player the event names (on a split screen each player's own); an event without a player, a row played by name and `rumbleFrom all` rumble every pad on the PC.
- Players set **Gamepad rumble** (0 is off) on the settings screen's Controls tab. The row is there when the game's feedback table rumbles or it has the text `settings.controls.padRumble`.
- It stops without window focus, in photo mode, in replays and while time stands still. It is view only: the simulation and its hashes don't see it.
- Platform layer: `Gamepads::rumble`. Windows uses XInput, Linux an evdev `FF_RUMBLE` effect (the device is opened for writing when it may be). macOS, Android and the browser do nothing yet.
- `sandbox` 0.3.38 and `coop` 0.1.31 rumble on being pushed, falling and (coop) being caught.
- Checked on Linux with no pad: unit tests `feedback/gamepad_rumble` and `settings/settings_pad_rumble`; a fake force feedback device under the built `sandbox` was written to during a bot match (and not with the setting at 0), with the same tick hashes as headless.
- **Unchecked**: any real pad; Windows (not compiled with the real SDK here), macOS and Android builds.

## Both samples on a bad connection (2027-01-01; ROADMAP "1.0 checklist" M3)

- `mp_test.ps1 -ClientLink` gives `-Lag`, `-Jitter` and `-Loss` to the clients only, so they are what the link between a client and the host has. Without it every process adds them, as before.
- `check.ps1` (determinism group) and CI (the Linux front end job) play `sandbox` (900 ticks) and `coop` (1800 ticks) with three players at 150 ms round trip, 30 ms jitter and 2% loss. Both pass; no fix was needed.
