## Quests from dialogue, lifts and motorbikes (2026-12-29; ROADMAP G12, G14, G15 and #21; engine 0.9.74, sim 0.8.0; source modules `quest` 0.2.0, `dialogue` 0.5.0, `objects` 0.6.0, `vehicle` 0.2.0; MkManager 0.15.0; not released)

- **Quests without code**: the composed system `quest` reads `assets/quest/*.quest`. A conversation gives a quest (`when dialogue.event` → `run quest.start`, `with gather_wood`), any event counts for it (`quest.count`, `with gather_wood.2` for the second objective), and its end can open the next conversation or set a story flag (`dialogue.set`, `dialogue.clear`). Names are checked like the names of systems.
- **Kit `quest`** (`tools/kit.ps1 add quest`, or the button on the Composition page): a first quest that a guide offers and thanks for.
- **Platforms and lifts** (`objects.platform`): a scene object with a `path` travels there and back, around, or once per call; `go`, `stop` and `turn` are actions, `arrived` and `left` are events. The distance is whole millimeters in the state.
- **Standing on something that moves** (`sim/Movement.h`): `standsOn` says which platform a character is on, and `MoveIntent::rides` and `ride` carry it in all four movement modes. Without them nothing changes, so recordings of games without platforms still play back.
- **Flow rows**: `to` sends an action to the objects with a tag instead of the one that reported the event. A row whose action only the match has is for the match, so a zone can count for a shared quest. `Runner::act` takes the name of what an action is about.
- **Vehicles**: motorbikes (two wheels that lean into the turn), and a composed system `vehicle` with events (`landed`, `drift`, `driftEnd`, `recovered`) and a `boost` that rows can give. `rearGrip` keeps a car from spinning around when it brakes in a turn.
- **Sandbox sample** (0.3.24): a lift to a lookout, a quest the host gives in the conversation, and an engine boost for landing a jump. Its recordings were made again.
- **Racing sample** (`sample-racing` 0.1.0): three laps against computer drivers in a sports car, a buggy or a motorbike, with boost pads, places, lap times and a track drawn from a scene path. For now it isn't in `samples.lock`: its repo has to be public first.
- **Genres in New Project**: `templates/templates.txt` lists the engine's templates with their genre, texts and sample. MkManager 0.15.0 reads it and filters the sample games by genre.
- **Fixed**: a project made with `-Template coop` came without the sample's source modules and didn't build.

Not here: tanks, platforms that rotate, quests per player in the sample.
