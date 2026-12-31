## The first hour with an installed engine (2026-12-29; engine 0.9.75; modules render 0.22.1, settings 0.3.1, game 0.2.86; not released)

Found by going through the 0.9.74 preview as a new user: installed with MkManager, a project from every template, opened and played.

- **Project shaders show in an installed editor**: materials with a `.surface.hlsl` and effects with a `.particle.hlsl` drew without it, and saving one changed nothing, because the editor looked for the shader compiler in the folders of the PC that built the package. It now uses the compiler that the first game code build downloads, and picks it up while the editor runs.
- **A game starts in the player's language**: the first of the system's languages that `assets/strings` has, else the project's `language` as before (it was always that one: Korean for every game from a sample). `platform/System.h` `systemLanguages()`, `game::startLanguage`. The language chosen in the settings and `--lang` come first.
- **New Project is faster**: one git process copies all files of a sample instead of one for each. The Manager's strip says which step it is at.
- **A new project opens without warnings**: a missing folder under `assets/` is no longer one (`voices/`, `hrtf/`; seven of them in a 2D project).
- **No flat brown picture while the first game code build runs**: kinds of objects that only the game knows were drawn as solid boxes, and the zone around the arena filled the view. They show as edges until the code is loaded.
- Smaller: the commands that `new_project.ps1` prints work in a folder with a space in its name, the project's README has the commands for Linux too, and the hint in [Simulation State] wraps.
- A game without a git commit says `v0.1.0 (local)` on its title, not `(unknown)`. [Bake Navigation Mesh] says that it builds the test program first, which takes minutes the first time. Some Korean lines are politer and name the [에셋] window as it is called.
