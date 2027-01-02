## Event graph: flow rows as connected boxes (2027-01-02; MkKit 0.23.0, modules data 0.1.27, game 0.2.119)

- **[Data] > Event Graph** shows `tables/flow.table` as events, conditions and actions joined by lines. Right-click adds an event; a line pulled from it offers the actions of the game's modules; a line pulled to another action moves that row; Delete removes, Ctrl+Z brings back. The chosen row's fields are in the Inspector. `--event-graph` opens it in automated runs.
- **Dashed lines** show what an action may lead to (`quest.start first_quest` and `quest.completed` from `first_quest`; a conversation and the events written in its file).
- **During play** events and actions light up for a second when they happen, with the number of runs; a condition that lit up without its action shows that the second event was missing. Edits go into a running solo match like those in [Tables].
- **Module windows** can open the graph at a row, be opened from it at a name, and read and change flow rows through the open table (`ModuleWindowContext`).
- **Saving a table keeps its comments**: the lines starting with `#` above a row stay with it. Before, the first save from the editor deleted every comment of the file.
- Tried in the sandbox on Linux by hand and with tests (`event_graph`, `composition_flow`, `tables`). Not checked: Windows, a co-edit session with the graph open.
