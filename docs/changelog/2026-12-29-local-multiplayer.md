## Several players on one PC (2026-12-29; ROADMAP "Local multiplayer on one PC", A8 leftover; engine 0.9.74, session 0.1.8, net 0.1.15, audio 0.1.19, render 0.22.0, ui 0.7.0, game 0.2.84 with `kApiVersion` 34; MkRender 0.32.0, MkUI 0.36.0; source module `screens` 0.4.0; sample coop 0.1.19; not released)

- **Up to four players on one PC**, each with a view (split screen) or all in one (a shared camera), solo and in online rooms. One peer takes several player slots; the tick input stays 8 bytes per player and the simulation doesn't know who sits where.
- **Session and net**: `setLocalPlayers`, `localPlayerAt(i)`, `localPlayerCount()`, `isLocalPlayer(player)`, `submitLocalInputs`. The players of one peer join, leave, are removed and migrate to a new host together.
- **Several views in a frame**: `GameInstance::viewCount` and `viewArea`; `buildFrame` is called for each with `ctx.view`. The shipping exe and editor play share `game::FrameViews`. MkRender draws up to 4 views into one picture (`Renderer::nextView`), each with its own history for the temporal effects.
- **Devices**: the first player has keyboard and mouse, the others a gamepad each (`game::assignPads`); `ctx.actionsOf(i)` reads them. Screens can belong to a player and a part of the window (`ui::System::setPlayer`), with their own focus; menus listen to everyone. Name tags are drawn per view.
- **Sound**: a listener per view (the nearest one counts). Headphone directions are off while there are several.
- **Lobby** (`screens` 0.4.0): "On this PC" for games that set `FlowGame::localPlayers`, and a note when gamepads are missing.
- **Sample coop** (0.1.19): 1 to 4 players on one PC with a camera, prediction and a smaller HUD each.
- **Testing**: `--local-players <n>` in the game and headless exes; `tools/mp_test.ps1 -LocalPlayers <n>`, also run by CI.
- **Fixed**: joining a running match of the sandbox sample went out of sync since it has a lift (0.3.25): the lift's body is state now. CI joins a running match with two players on each peer.
- **For existing games**: nothing changes with one player; `sample(tick)` with one argument still works. Game libraries are rebuilt (`kApiVersion` 34).

Not here: two players on one keyboard, bindings, look settings and a lobby choice (the body in the samples) per player, a player joining this PC in the middle of a match. Effects are thinned out by their distance to the first view, and debug lines are drawn in the first view only. No one has tried it with real gamepads yet.
