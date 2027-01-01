## Game values move buses and snapshots (2027-01-01; ROADMAP "1.0 checklist" G8; MkAudio 0.31.0, modules feedback 0.9.1, audio 0.1.22)

- A `mixbus` or `snapshot` block of `sounds.events` takes the `parameter` and `curve` lines of an event. A bus curve turns `volume`, `lowpass`, `send.<bus>`, a value of an effect or a number of the bus; a snapshot curve turns `intensity` (the snapshot is then on by itself). The value is the global parameter of that name.
- MkAudio authors them under **Mix > Game values**, with a slider to hear them; renaming or removing an effect or send takes its curves along.
- A reaction of `game.feedback` has the new key `globalParam`: the event's strength field becomes the global parameter, so a Luau rule's `emit` or a C++ tick event moves the mix without sound code. `ctx.audio.setGlobalParam` and a `do ... set` line do the same.
- `resetMatch` forgets the values that bus and snapshot curves go by. Global parameters set by number now also survive the audio device being opened again.
- Files without these lines read, write and sound as before; a file with them is a format 3, and an older reader plays it without them and warns. A project without curves does no extra mixing work.
- Checked on Linux without an audio device: the mixed level follows the value (MkAudio `testValueMix`, engine `feedback/global_param`), the MkAudio window pictures, and the manual's build.
- **Unchecked**: Windows, macOS, browsers, Android, iOS, listening on a real device. No reference sample uses it yet.
