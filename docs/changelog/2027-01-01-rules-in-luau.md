## Game rules in Luau (2027-01-01; on the user's decision to adopt Luau after a trial; engine module `rules` 0.1.0, game 0.2.107; not released)

- **Rules without C++**: `assets/rules/main.luau` holds the rules of a game, in Luau, run inside the simulation. Guide: `docs/RULES.md`. A project without that file gets nothing of it: no code, no size.
- **In sync by construction**: a script keeps nothing by itself. What lasts is declared in `rules.state`, `rules.player` and `rules.things` and lives in a block of the game's `WorldState`, so the hash, late join, rewind, shadow simulation and replays work unchanged. A script that changes a variable from outside its function is refused when it loads, with the line.
- **Physics, sound and effects**: things can have a body (`push`, `hits`, `ray`), and `emit("Hurt", p)` plays the reaction `Hurt` of `game.feedback` without declaring the event in C++.
- **While playing**: saving a rules file alone changes the running game in under a millisecond and keeps its values. A mistake leaves the old rules running and shows on the screen.
- **Limits**: 2 million steps per tick, 32 MB, no access to files, clock or network. Broken and hostile scripts end with a message.
- **Connecting**: the rules files are in the content hash (`GameData.h` `kSimFileFolders`), so players with other rules are refused. They are always packed.
- **Editor**: `.luau` files open as text, and saving lists the mistakes of all rules files with their lines. Writes through the editor's file checks (AI agents) are checked the same way.
- **New Project**: template **Rules in Luau** (`templates/rules`), a co-op game for 1 to 8 players.
- **Luau 0.751** in `third_party/luau` (VM and compiler, MIT), with a patch for what differed between systems: powers, addresses in text and in the order of tables, numbers outside the range of an integer.

Not here: a debugger, completion and type checking in the editor, rules for AI movement on the navigation mesh, menus from rules.
