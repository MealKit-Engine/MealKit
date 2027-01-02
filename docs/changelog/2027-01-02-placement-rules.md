## Placement rules fill a level (2027-01-02; ROADMAP RD5; scene 0.13.0, MkRender 0.72.0)
- A scatter layer in MkRender can place its model by rules: slope, height, painted ground layers, distance to paths, objects, spawn points,
  water and other layers, groups. The same rules always give the same places.
- Running the rules again keeps what was painted, moved, changed or erased by hand. Everything is one undo step and works in a co-edit session.
- The rules place plain instances (grass) or scene objects with or without collision (trees, rocks), up to 100 000 and 2 000 per layer.
- module-scene 0.13.0 knows the two new fields of a scatter layer, `rules` and `placed`. The game doesn't use them: it draws what is in `file`.
- Not checked: Windows, macOS, DirectX 12, a game playing such a scene. Not covered: prefabs by rules, tilting to the ground.
