## MkQA says which part of the game a hitch went into (2027-01-01; ROADMAP G9; MkQA 0.19.0, module game 0.2.115; not released)

- **Hitches have a name.** A performance test's hitches now show what took the time: a registered system (`game.compose`) by its name, a `MEALKIT_ZONE` of the game's code, or a part of the engine ("Physics step", "Draw list", "Present"), with its milliseconds beside what it takes in a normal frame. MkQA shows it in the window, in `--run-tests`, in the HTML report and in the kept results; a missed `hitches` budget names the worst one. Results kept before load as they did. Rebuild the game for it.
- `--benchmark` writes `<report>.zones` beside `<report>.frames`: a line of zone names, then each measured frame's milliseconds (each zone without the zones inside it).
- The benchmark now records the real time between two frames. Before, a frame over 250 ms counted as 250 ms (the limit the game itself steps by).
- For engine code: `MEALKIT_ZONE` also times on a thread that turned `profile::setZoneTiming` on (`mealkit/core/Profile.h`); `MEALKIT_ZONE_NAMED` takes a name that isn't a literal.
