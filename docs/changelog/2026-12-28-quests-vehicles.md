## Quests and vehicles (2026-12-28; ROADMAP G12 and G15; source modules `quest` 0.1.0 and `vehicle` 0.1.0, engine 0.9)

- **`quest`** (`KingProtea99/module-quest`): quests as table rows with up to four counted objectives, optional ones, a fixed order, time limits, and quests that wait for another one. Progress is simulation state and can be kept between matches (`quest::Saved`, found by row name). System `quest` for module composition, a tracker screen, a demo in the editor.
- **`vehicle`** (`KingProtea99/module-vehicle`): cars on four springs with tire grip, handbrake drifts, front, rear or all wheel drive, jumps, and turning back over by themselves. It uses only the engine's rays and body velocities. A demo in the editor on real physics.
- The tests of `vehicle` drive in a real `PhysicsWorld` at 30 and 60 ticks per second and compare one with three physics threads and a run from a snapshot.
- Not used by a reference sample yet, and nobody has driven a car in a game by hand (`docs/ROADMAP_HUMAN.md`).
