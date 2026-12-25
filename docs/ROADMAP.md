# MealKit engine roadmap

**Only work that is left and that an agent can build and check without a person** (anything that needs a person, a device, an account, publishing or a decision only the user can make, including work blocked by one, is in `docs/ROADMAP_HUMAN.md`; when that is resolved, the unblocked work comes back here). A finished item is removed from this document and its details go to `docs/CHANGELOG.md`; a name quoted elsewhere as ROADMAP "…" for a finished item is found there by the same name. Reasons for decisions and the "Deferred" table are in `docs/DECISIONS.md`. When the order changes, update this document.

## Where it stands (v0.9.54, 2026-12-17)

Stages 0~4 are done (v0.4~v0.8), the contract review and the cookbook are done (v0.9.0, `docs/CONTRACTS.md`), the engine is a kernel plus 22 engine module repos (`docs/ENGINE_MODULES.md`), the game UI runtime and its Designer live in MkUI, the repos are public, and the editor builds and runs on Linux with Vulkan. 2D on the 3D engine (sprites, flipbooks, tilemaps, lit sprites, parallax) voice chat (V1~V5 in code), mods (DLC and mod packs, `--make-mod`, `needs`, model mods, sandboxed view-side WebAssembly scripts), async model streaming, Forward+ (clustered point lights, Auto by default) and D3D12MA are done (`docs/CHANGELOG.md`). **The engine stays a 0.x beta with no planned 1.0** (`docs/DECISIONS.md` 2026-11-23 "MealKit stays 0.x beta"): work is not held back for a release, and contracts change only through the rules in "Versions".

**Next, in order**:
1. **Deferred features, now planned** (2026-12-02): the rest of the tiers below in their order (#1 packet encryption, #2 Opus and #3 voice chat are done in code; voice chat's device checks are in `docs/ROADMAP_HUMAN.md`).
2. **Module composition** leftovers (section below).
3. **The pool**, picked before work starts (suggested order when nothing above is blocked; it interleaves with the tiers when the user picks): AI agents A5 → visual feedback A/C (decals, soft particles) → opt-in rendering features (1) → engine gaps → the rest of the tool suite rows ("Suite tools at commercial level" has the order between the tools) → optimization #5~#7 only after a measured bottleneck.

Work that needs a person, a device, an account or a decision (the first beta release, gamepad rumble, multiplayer modes with the lobby browser, stage 5 and the hand checks of items written on Linux) is in `docs/ROADMAP_HUMAN.md`.

## Decision criteria

Every feature is weighed in the order below to decide whether it goes in.

1. **Does it not hurt 3D + multiplayer?** Features touching the simulation must keep lockstep determinism (`docs/CODING_MODEL.md` "Determinism rules").
2. **A light default, everything else opt-in.** There is **no minimum spec** (`docs/DECISIONS.md` 2026-11-25): the target hardware is the game developer's choice. The default preset stays light (budgets below, a cost reference, not a guarantee); every heavier feature is opt-in (off by default, no cost when off, turned on per project, player-toggleable through quality presets unless the game locks them; `docs/DECISIONS.md` 2026-11-04), and a feature a device lacks is turned off on that device rather than left out of the engine. **The only rules a game must keep are the ECS structure and determinism** (criterion 1; `docs/CODING_MODEL.md` "Game object composition" and "Determinism rules").
3. **Multiple platforms, DX12 as reference.** OS APIs are called only behind the platform layer, graphics APIs only behind the thin RHI.
   New rendering features are designed on the DX12 backend first, and **the Vulkan backend is built together within the same item**. Metal, WebGPU, and console backends (stage 5) follow. Features aren't lowered to fit other APIs; features a backend can't do are turned off in that platform's preset.
   The editor runs on Windows and Linux; macOS comes in stage 5. The goal is crossplay between all platforms.
4. **Use finished things instead of building them.** The engine repo handles only the deterministic simulation (+ physics glue), lockstep networking, renderer, and editor (placement, import, checks, debugging, tool shortcuts).
   - **External authoring tools** (Blender, Penpot, VS Code, DaVinci, etc.) are used actively. They don't go into the game exe, so they cost nothing. The engine builds only import, checks, previews, and plugins for the tools.
   - **MealKit tools**: built only when no free tool fits a role's workflow. Separate repos outside the engine repo, MIT, one contract between tools ("Tool suite" below, `docs/DECISIONS.md` 2026-10-26).
   - **Runtime libraries** (linked into the exe) are also preferred over building our own. With conditions:
     freely if used only on the view side, only determinism-verified ones if they touch the simulation (like Jolt). Source included, version pinned (`third_party/`), permissive license (MIT/BSD/zlib/public domain, etc.).
     Libraries that run on every target platform are looked at first. One platform's native APIs are used only inside that platform's implementation in the platform layer.

**Networking model** (fixed): host-client lockstep over UDP with input-only exchange (8 bytes per player per tick), host relay, state hashes for desync detection, host migration. Suits co-op, party, RTS, physics games and small versus with 8 or fewer players; doesn't suit competitive FPS or large player counts (every peer holds the full state, input delay 60~270 ms by ping).

### Performance targets of the default preset (reference PC, 1280×720, 60 fps)

"Current" values were measured on the reference PC, a Core Ultra 5 125U (Xe-LPG integrated graphics). The table tells developers what the default preset costs; it isn't a hardware guarantee (no minimum spec, `docs/DECISIONS.md` 2026-11-25). Opt-in features report their cost on the same PC.
This table is for Windows. Targets for other platforms are set in a table of the same shape when that platform is started (stage 5).

| Item | Default target (reference value, not a limit) | Current |
|---|---|---|
| Whole frame (GPU) | 8 ms or less (half left as headroom at 60 fps) | about 2.2 ms (arena, shadows/post on: opaque 1.33, shadow 0.39, post 0.45, 2026-10-27 `--benchmark 20`) |
| Simulation tick (30 Hz) | 4 ms or less per tick | 0.9~2.5 ms (2,000 bodies) |
| Draw calls | 200 or fewer | 26 (816 instances, arena) |
| Network (4 players, host send) | 10 KB/s or less | about 8 to 10 KB/s (sandbox, 2,000 bodies, Linux, 2026-12-25) |

## Versions

The engine version is `VERSION` at the repo root. **MealKit is a beta and stays on 0.x; no 1.0 is planned** (`docs/DECISIONS.md` 2026-11-23). Version numbers mark progress and promise nothing beyond the rules below.

- **PATCH** (0.9.9 → 0.9.10): fixes, additions, and anything that only adds keys or object kinds to existing formats.
- **MINOR** (0.9 → 0.10): a breaking change to a contract in `docs/CONTRACTS.md` (the listed public headers, `GameInstance` `kApiVersion`, file formats), or a finished stage 5 platform. Also bumps `ENGINE_VERSION` in MealKit-Docs.
- **Contracts stay stable by default**: a change prefers additions; a breaking one needs a `docs/DECISIONS.md` row first, an `upgrade_project.ps1` migration, and a CHANGELOG note on what a game must change.
- Simulation results are guaranteed only within one simulation version (unchanged from `docs/DECISIONS.md` 2026-11-03).

## Rules for every item

- **Reference samples** (`samples/sandbox` physics party versus, `samples/coop` co-op third person; 4 or fewer samples): an engine item is done only when actually used in at least one reference sample, not by unit tests alone. If a sample gets blocked by a missing engine feature, pull that item forward instead of writing workaround code in the sample. Every sample passes `check.ps1` and Export (from stage 5, on each platform). Samples aren't games: art, content and balance only as much as needed to show features.
- **When finishing**: no Release build warnings, `mp_test.ps1 -Clients 3 -Ticks 900` PASS, the default preset within budget (opt-in features: no GPU cost when off, cost measured when on), no OS/graphics API calls outside the platform layer/RHI, per-tick hashes match in every CI build, the same image on the Vulkan backend, the docs repo updated in English and Korean (`tools/build.py check` passes). New external libraries get `LICENSE` and `mealkit.txt` in `third_party/<lib>/`, then `tools\gen_notices.ps1`.
- **Format and API changes** follow "Versions": additions need nothing more; a breaking change needs its `docs/DECISIONS.md` row and upgrade migration in the same item.

---

## Smaller engine items

### [ ] Small leftovers
- Kernel memory: miniaudio allocation hooks and per-tag budgets.
- `audio` stays in the engine until its glue moves into MkAudio.
- Docs repo: `--dump-reference` reference generation and Weblate (agents already have `API.txt`, CHANGELOG "API index for agents").
- Point lights above 4,096 per frame (`forwardPlusMaxLights` default): shared-memory light chunks in `LightCull.hlsl`, only when a game needs it (`notes/archive/LIGHT_LIMITS_DESIGN_2026-12-17.md` section 7). The 2-pass compaction was decided against (`docs/CHANGELOG.md` "Point light limits"); the rest of that design (settings, Auto, measurement, WebGPU compute) is built.
- From FuseTag's look overhaul (`notes/archive/ENGINE_PROPOSALS_FROM_FUSETAG_2026-12-10.md`, not decided): a `sound_emitter` scene object that repeats a sound event at its place (P9; now only `reverb_zone`, so ambience is played by game code); `--capture-views <folder>`, one picture per saved viewpoint for before and after comparisons (P5; the editor has camera bookmarks, the game has no such option); terrain and mesh materials with a baked texture per chunk plus a detail normal, or two layers blended by vertex color (P11).
- 2D, when a game asks: 2D shadows (occluders) and sprite normal maps. Sprites stay view only (`docs/DECISIONS.md` "2D games run on the 3D engine").

### [ ] External library review follow-ups (reviewed 2026-10-29)
- **Tool repo library rules**: MkAudio, MkUI and Manager have only a README table. Align them with the engine's `mealkit.txt` + generated notices. The full SDL3 source (33 MB) lives in two repos: see whether only what the build needs can be kept.
- **Line endings**: pin `third_party/` with `.gitattributes` in the tool repos so diffs are clean when bumping versions (the ImGui backends differ only in LF/CRLF).
- **New version/CVE check tool**: a script (`tools\check_third_party.ps1`, run by hand since it needs the network) that queries upstream tags and OSV vulnerabilities from each `mealkit.txt` `source`/`version`.
- **Standing rule**: stb_image stays on `STBI_ONLY_PNG/JPEG/HDR` (`modules/ui/src/mealkit/ui/StbImpl.cpp`); when adding a format, check that format's CVEs first.

### [ ] Local multiplayer on one PC (shared screen/split screen) — when the first game genre fits
- One peer provides several player slots (tick input stays 8 bytes per player); it can mix with online. Shared camera or split screen (several viewports, `buildFrame` per player), per-player UI focus, input actions assign devices to local players.
- **Determinism**: only the slot count changes. A "two players on one peer" scenario in `mp_test`. **Cost**: medium to large.

### [ ] Optimization candidates (proposed 2026-10-29) — wait for a measured bottleneck
#1~#4 and #9 are done, #8 (PGO) was measured with no gain and moved to the deferred table (where it stays: `docs/DECISIONS.md` 2026-12-25). The rest is done only when a measurement shows the cost it removes (`--benchmark` before and after); one that saves nothing is dropped and moved to the deferred table. On `coop --benchmark 15` (2026-11-02) the frame was 2.29 ms, GPU-bound at 2.26 of 8 ms, shadow pass 0.53 of 1.50 ms, so #5 and #7 keep waiting.

| # | Technique | Where | What it saves | Cost / risk |
|---|---|---|---|---|
| 5 | **Static shadow layer** (the whole-atlas skip is built: `docs/CHANGELOG.md` "Shadow cache") | `Renderer::drawShadows` | Static scene objects drawn into the cascade once and copied each frame while the sun and cascade box don't move; only moving bodies drawn on top, so one moving body no longer redraws the whole atlas | Needs an instance static flag and a GPU depth copy (none in the RHI yet) or a second depth target per cascade. Gain only with many static objects (terrain, scatter) |
| 7 | **Animation LOD** | view-side pose update (`samplePose`, `skinPalette`) | Distant or small characters update their pose every 2nd/4th frame, off-screen ones not at all (the simulation pose path is untouched) | Visible stepping up close; driven by the same screen size as mesh LOD |
| 6 | **Variable rate shading (tier 1)** | RHI + `Renderer` | Per-draw coarse shading (2×2) for the sky, distant LODs and fog-covered objects (DX12 `RSSetShadingRate`, Vulkan `VK_KHR_fragment_shading_rate`) | Toggleable, off where the device lacks it. Golden images with a tolerance. Last |
| 10 | **Merging static meshes in the cook** (FuseTag proposal P10) | `--cook` | Fewer draws: static `decoration` with the same material merged per cell (about 32 m); FuseTag was limited by draws and pixels, not triangles (209-239 draws, 8 ms on an integrated GPU, 2026-12-10) | Coarser culling, bigger pack; editing keeps the originals |

None touches `sim/`.

---

## Module composition: designers compose games without code (decided 2026-12-03)

Design: workspace `notes/MODULE_COMPOSITION_PROPOSAL_2026-12-03.md`; decisions in `docs/DECISIONS.md` 2026-12-03 and 2026-12-06; how it works in `docs/MODULES.md` "Composition". Stages 1~4 and most of stage 5 are done (`docs/CHANGELOG.md` "Module composition …"). Left, in order:

1. Leftovers of stages 3 and 4: none (MkRender's system offers, the `screens` copies and flow `also` are done).
2. Stage 5: the `dialogue` kit (the `dialogue` source module 0.2.0 is published and in the registry, but it registers no system yet, so composition cannot use it); tagging (`matchflow`, `screens`, `camrig` and `effects` have 0.2.0 in `module.txt` and the commits are pushed, but only `v0.1.x` tags exist, so the registry still lists `matchflow` 0.1.0, `screens` 0.1.2, `camrig` 0.1.0, `effects` 0.1.1; the registry list is rebuilt by CI from the tags); adding a kit from the editor or MkRender; a health bar and speed wired without game code; a game or sample that runs `matchflow` through composition (FuseTag calls `advanceMatch` itself).
3. Designer feedback loop: data hot reload, balance runs, and errors with fix buttons beyond the two order mistakes (the other messages only say what to change); the code-free task tests (a designer starter guide exists: manual "Composing a game from modules").

---

## Tool suite (runs separately from the stages)

MealKit is a suite with the engine + general-purpose editor at the center, where small tools for workflows that differ per role are built as **separate repos** and tied together by editor shortcuts (`docs/DECISIONS.md` 2026-10-26). All free, code is MIT. Jobs that already have good free external tools stay external tool + engine plugin. Tools are split off one at a time; when to start is the user's call. Done so far (separate repos in `<workspace>/tools`): the contract between tools (MealKit-Contract), the shared kit MkKit, MealKit-Manager, MkAudio (runtime + authoring tool), MkQA, MkUI (runtime + Designer), MkRender (scene editing and the render backends), MkFx (particle effect editor) and MealKit-MCP (a Node MCP server).

| Tool (working name) | Role | Now | Direction |
|---|---|---|---|
| Level editing | Level designers | MkRender scene editing | Deeply tied to scenes, Reflect and the content hash, so it shares the engine core. Boundaries are decided when splitting |
| Data management | Designers | editor [Data] window | For the same reason, boundaries are decided when splitting |
| Code work | Programmers | VS Code, Visual Studio | No own IDE. External IDE integration is done (CHANGELOG "External IDE integration") |

Items, in suggested order:
- [ ] **Opt-in rendering features** (`docs/DECISIONS.md` 2026-11-04, one at a time, each with its cost measured with `--benchmark` on the reference PC and shown to the developer; view-side; additions only). Shared first piece: project settings for each feature and the player quality presets with a per-game lock are built (`docs/CHANGELOG.md` "Quality presets"; left there: the editor warning when the enabled features exceed the project GPU budgets already exists for the budget sum, a preset preview in the editor, per-feature preset tables a game can override); still to do: an editor warning when the enabled features exceed the project GPU budgets. Order: (1) glTF occlusion texture applied to ambient light only, UI blur, screen-space outlines, mesh particles → (2) post passes that don't run when off: SMAA, EASU upscaling, depth of field, motion blur → (3) Forward+, SSAO and GPU particles (RHI compute is in, G1) → (4) real-time GI, technique chosen when started. Deferred rendering only when a game shows a need Forward+ can't meet. Project surface shaders are built (`docs/CHANGELOG.md` "Project surface shaders, first part" and the entries above it).
- [ ] **Real-time co-edit** (built 2026-12-15 to 2026-12-16, recorded 2026-12-19 from the code; `docs/CHANGELOG.md` "Real-time co-edit", `docs/DECISIONS.md` 2026-12-19; design `notes/archive/REALTIME_COEDIT_DESIGN_2026-12-15.md` and `notes/archive/COEDIT_TABLES_SCOPE_2026-12-16.md`; no MkRender window or editor is needed for the unit tests). Several MkRender windows edit one scene through an ordering server, and several MealKit editors edit table and tuning files the same way. Parts:
  - [x] Stage 0: edit API (`SceneEdit`), every scene change is a co-edit op, op based undo, `--check-edits` (MkRender `tool/SceneEdit.cpp`, test `mkrender_sceneedit_test`).
  - [x] Stage 1: op format and rules (`mkcontract/Coedit.h`), ordering server (`CoeditSession.h`), TCP transport (`CoeditNet.h`), MkRender host and join (`--coedit-host`, `--coedit-join`, File menu "Host co-edit..." / "Join co-edit...", `tool/CoeditLink.*`, `tool/CoeditApp.cpp`).
  - [x] Stage 2: reconnect with the missed ops, room token, LAN listening (`--coedit-lan`), `move` and prefab placement in a session.
  - [x] Stage 3: other editors' selections, `elem` ops (tile cells, path points), brush strokes as `asset` ops (terrain, splat, scatter), the server without an editor (`mkcoedit_server`).
  - [x] Tables and tuning (Contract v0.12.0 `table` op and `TableDoc`; module-data `TableCoedit.h`; module-editor `TableCoeditHub.h`, Edit > Table Co-edit, `TuningPanel`).
  - [ ] Stage 4: host migration (nothing in the code), play beyond a LAN address (no relay).
  - [ ] Table co-edit leftovers: a hub test inside `mealkit_tests` (the hub was only tested by a throw-away program), showing other editors' rows (tables have no presence), CSV import as one `r` op (now it goes as cell and row ops).
  - [ ] The end-to-end scripts `tools/MkRender/tests/coedit_e2e*.py` are run by hand; they are not in CTest or CI. Checks that need a person (two editor windows side by side, Windows and macOS builds, engine CI) are not recorded in `docs/ROADMAP_HUMAN.md` yet.
- [ ] **UI 3 leftovers**: `--ui-check` (box differences against Penpot) exists in the engine editor's command line only; move it to MkUI when Penpot screens are checked without the engine.
- [ ] **UI features** (one at a time as games need them, each with its cost measured against the default preset's budget): reading the notch and system bars from the device for `System::setSafeArea`, UI cost numbers (quads, layout ms) in the benchmark budget, per-player focus for local multiplayer, right-to-left and complex-script shaping.
- [ ] **Audio features** (the FMOD/Wwise wish list, all of it asked for by the user 2026-12-25; in MkAudio, runtime + tool together, one line at a time in this order; "engine" marks lines that also need the glue in `modules/audio`). For every line: files of format 2 read and sound the same, a feature that is off costs nothing, a deviceless mixer test (`Desc::noDevice` + `render`) and a golden render cover it, new tool text has its Korean, `--check` knows its mistakes, the README and manual describe it. Judging by ear goes to `docs/ROADMAP_HUMAN.md`.
  - [ ] **A0. The engine gets 0.7.0** (engine): vendor mkaudio 0.7.0 (limiter, bus effects, lines, banks: CHANGELOG "Bus effects, dialogue lines, banks and a profiler in MkAudio"; the engine has 0.5.1) and describe it in the manual; in the glue, `say` for games, banks loaded and unloaded per scene, dropped sounds with their reason in the live `audio/` state so the Profiler shows them for a running game.
  - [ ] **A1. Event format 3, designed as one** (a `docs/DECISIONS.md` row first; A2 and A3 fill it): room for several parameters, curves with points, tracks and nested containers in the text file, still readable and mergeable by hand, with migration from 2.
  - [ ] **A2. Parameters and modulation**: several parameters per event, curves with any number of points and a shape per segment, named states (`surface=wood`), a speed a parameter moves at, built-in parameters (distance, angle to the listener, speed), modulators (LFO, ADSR envelope, follower of a bus's level).
  - [ ] **A3. Event structure**: a multitrack timeline (clips at times on tracks, each with its own container), nested containers (a random inside a switch), start-sustain-end events (the end plays on `stop`), scatter (random positions around the emitter), per-clip volume, pitch, trim and fades, play chance, shuffle, no repeat of the last N, event presets with inheritance.
  - [ ] **A4. Tool workflow**: edits heard in the running game without saving (engine), editing several events at once, folders, tags and colors, files dropped on the list become an event (`hit_1..5.wav` = one random event), mute and solo per event and bus, A/B comparison, change history per event, a soundboard that plays many events together, a top view to drag the sound and the listener in, a non-destructive trim, fade and loop point editor on the waveform, a spectrum analyzer, reload when a DAW renders over a clip, markers and loop points read from WAV.
  - [ ] **A5. Mixing**: send and return buses, effects per event and in a free order, a mixer view with faders, more effects (distortion, chorus, flanger, pitch shifter, tremolo, a radio preset), convolution reverb (IR files), HDR audio (loud sounds push quiet ones down), snapshots that also set effect values, with a priority and an intensity, output presets (headphones, TV, night).
  - [ ] **A6. Callbacks and game glue** (engine): event callbacks (started, ended, marker reached) and music callbacks (beat, bar, marker), delivered on the main thread and view-side only (the simulation never reads them), a generated header of event name constants, sounds from animation events, footsteps by surface material. Gamepad vibration authored with the sound waits for rumble (E2, `docs/ROADMAP_HUMAN.md` "A real gamepad").
  - [ ] **A7. Music**: sections and markers (intro, A, B, end) with conditional jumps, a transition table (from, to, fill, where it lands), a parameter and curve per stem, random stem combinations, tempo and time signature changes inside a track, transitions that keep the position, playlists, automatic ducking under stingers.
  - [ ] **A8. Spatial**: Steam Audio HRTF (planned #19), rooms and portals (sound comes around through the door), partial occlusion from several rays and transmission per material (now one ray, blocked or not; engine), sound size and direction cones, distance curves for low-pass, reverb send and 2D/3D blend, several listeners (split screen), 5.1/7.1 mixing (now stereo).
  - [ ] **A9. Dialogue and languages**: a voice folder per language with a list of missing recordings, dialogue tables from CSV, placeholder voices from a local text-to-speech program (tool only), lines picked by conditions (speaker, situation, health), a mouth value from loudness for lip movement, timed subtitles for long lines.
  - [ ] **A10. Profiling and memory**: recording a game's audio session and scrubbing back through it, CPU per bus and effect and the audio thread's load, `loadBank` without waiting, compression settings per platform, Opus for voice and event clips (decided: `docs/DECISIONS.md` 2026-12-25; music stays Ogg), checks for event names the code plays but nobody defined and events nothing plays.
  - [ ] **A11. Procedural sounds**: wind, engine and UI sounds synthesized without clip files, as a clip source any container can use.
- [ ] **Suite tools at commercial level** (proposed 2026-12-25 from a read of each tool's code against what commercial tools of its kind offer; **only the lines marked "decided" are decided**: pick the others before work starts). MkAudio has its own list ("Audio features" above) and is being worked on, so nothing below touches it. MkRender's list (RD0-RD13) is in `tools/MkRender/docs/ROADMAP.md` section 6. "Row first" marks an item whose scope needs a `docs/DECISIONS.md` row decided with the user; "engine" marks lines that also need a change in the engine or a module.
  - **For every line**: a headless library and CLI first, then the UI (`docs/DECISIONS.md` 2026-12-19); older files are read and give the same result; a feature that is off costs nothing; a test covers it, a golden picture where it draws; graphics on DX12 and Vulkan together; new tool text has its Korean; `--check` knows its mistakes; the README and the manual describe it. Judging by eye goes to `docs/ROADMAP_HUMAN.md`.
  - **Suggested order**: the fixes (FX0, QA0, MUI0, RD0, HUB0, MCP0, CON0) → KIT0-KIT2, which the other tools build on → MkFx (the widest gap: one burst of round sparks per effect) → MkQA QA1-QA5 → MkRender RD1-RD4 → MkUI → Manager, Contract and MCP → the rest.
  - **Left out because it is decided** (`docs/DECISIONS.md`): a general sequencer, visual scripting, binary plugins, asset GUIDs, crash report libraries and a collection server, the deferred co-edit steps (host migration, internet relay).
- [ ] **MkFx features** (the Niagara / VFX Graph / PopcornFX list; the runtime is `module-feedback`, the drawing is MkRender, so most lines are "engine"). Today an effect is one instant burst of camera-facing round sparks with gravity, drag, and size and color keys.
  - [ ] **FX0. Fixes**: renaming an effect also changes the `.feedback` lines that use it (now only a warning); `--check` reports values out of range; a test that the tool's `Sim.cpp` and the runtime step give the same particles (two hand-kept copies).
  - [ ] **FX1. Effect format 2, designed as one** (decided: `docs/DECISIONS.md` 2026-12-25; FX2-FX4 fill it): several emitters in one effect, curves with free points and easing, a random value between two curves, named parameters, timing; still text that merges by hand, with migration from 1.
  - [ ] **FX2. Emission and motion** (engine): a continuous rate, timed bursts, emission per distance moved; duration, loop, delay and prewarm; shapes (cone, box, ring, edge, mesh surface); local or world space, inherited velocity; sub-emitters on birth, death and collision; wind, vortex, attractor and curl noise; collision with planes and the depth buffer (view only).
  - [ ] **FX3. Effects a game can hold** (engine): a handle to move, turn, stop and follow an object with (now `spawn(name, position, strength)` and no way back to it), parameters set by name, a priority per effect. Sparks above 16,384 are dropped silently now: report it.
  - [ ] **FX4. Looks** (engine): textures and flipbooks with frame blending, stretched sparks, ribbons and trails, beams, mesh particles ("Opt-in rendering features" (1)), lit and distortion particles, multiply blending, sorting, a light per particle, surface shaders (T14).
  - [ ] **FX5. Scale** (engine): fewer particles by distance and quality preset, culling bounds, a cap per effect, GPU particles ("Opt-in rendering features" (3)).
  - [ ] **FX6. Tool workflow**: a timeline with scrubbing, mute and solo per emitter, copy and paste between effects and projects, own presets and effects that inherit from another, shape and direction handles in the view, unsaved edits shown in the running game (CON3), A/B comparison, folders and tags, texture import and flipbook packing.
  - [ ] **FX7. Preview and checks** (decided: MkFx links the mkrender library, `docs/DECISIONS.md` 2026-12-25): the preview drawn by the game's renderer with fog, tone mapping, soft fade and a model or scene behind it; an overdraw heat map; golden pictures of effects; the reaction's sound, light and shake played with the effect.
- [ ] **MkQA features** (the Backtrace / TestRail / Gauntlet list).
  - [ ] **QA0. Fixes**: `--file` opens a `.rec` as its manifest promises; reports read off the UI thread; compressed zips read; a warning or a build when the exe is older than the code; JUnit export from the window.
  - [ ] **QA1. Call stacks** (engine): the crash handler writes the stack (now code, address and thread only), symbols kept per build, MkQA shows function and line, groups the same crash by stack and across builds, opens the dump in a debugger.
  - [ ] **QA2. Triage**: status, note, owner and "fixed in" per report, reports of several PCs from a shared folder, a GitHub issue made or linked from a report (now the clipboard), files and a short video attached to a report, delete to the trash.
  - [ ] **QA3. Writing tests**: scenario steps and assertions edited in the window (now read-only), parameters, suites and tags, manual checklists with who checked what in which build.
  - [ ] **QA4. Runs**: several at once, retry and a flaky mark, repeat and soak runs, random input, a matrix of player count and lag, jitter and loss (`tools/mp_test.ps1` takes them, MkQA does not pass them); nightly runs through the CLI and CI, no scheduler of our own.
  - [ ] **QA5. History**: results kept per build in text (now lost when the project changes), what broke since the last build, trends, an HTML report.
  - [ ] **QA6. Performance tests**: budgets for frame time, tick time, memory and load time on top of `--benchmark`, a chart over builds, a failure on a regression.
  - [ ] **QA7. Picture tests**: a game's own shots against approved ones with a difference view and tolerance (together with T10).
  - [ ] **QA8. Desyncs**: desync dumps in the list, the first tick and field that differ (`tools/desync_diff.ps1`), the replay opened at a chosen tick.
  - [ ] **QA9. Wider runs**: sanitizer builds, saves of older versions, strings and overflowing text of every language, Android and Steam Deck over the network (devices: `docs/ROADMAP_HUMAN.md`).
- [ ] **MkUI features** (the UMG / NoesisGUI / Coherent list; the runtime and the Designer already cover most of it; adds to "UI features" above).
  - [ ] **MUI0. Fixes**: click areas that follow animated transforms; the Designer reads JPEG like the engine and undoes a theme rename; its preview matches the engine's shadow falloff, image brightness and blur; lists inside rows taken from a running game; a migration path before `.ui` leaves format 1.
  - [ ] **MUI1. Drawing**: more than one 2048 atlas page for glyphs and for images, sharp large text (multi-channel distance fields), layer blur, shaders on nodes (T14), a 3D model, a video and `.fx` particles inside a screen.
  - [ ] **MUI2. Layout and widgets**: locked aspect ratio, conditions on width, DPI and device class (now shape only), named slots, a tree that folds, a table with resizable columns, virtual lists with rows of different heights, a minimap, focus groups, several touches at once.
  - [ ] **MUI3. Motion**: a timeline over several nodes that also edits `delay`, `event`, `onEnd` and `path` (now kept but not shown), animations shared between screens.
  - [ ] **MUI4. Sound on widgets** (engine): a sound event on press, focus and open written in the `.ui`, a default in the theme. Haptics wait for rumble (E2, `docs/ROADMAP_HUMAN.md`).
  - [ ] **MUI5. Languages**: pseudo-localization in the Designer (only the engine's `ui` module has it), a font order per language, text shaping (planned #18).
  - [ ] **MUI6. Designer workflow**: autosave and recovery (KIT1), find and replace across screens, copy and paste of a style, own guides and rulers, hide and lock in the tree, forward and back, an asset browser with thumbnails, unsaved edits shown in the running game (CON3).
  - [ ] **MUI7. Tests and cost**: clicks recorded and replayed as a test, layout time and real draw calls in [Runtime], a diff and merge that understand `.ui` nodes, tests that drive the Designer itself.
- [ ] **MkKit features** (shared by every tool; taking MkAudio's own version of a part into the kit waits until its current work is done).
  - [ ] **KIT0. Background jobs**: one job type with progress, output, cancel and a queue (Manager and MkQA each have their own, without cancel).
  - [ ] **KIT1. Nothing lost**: autosave and recovery after a crash in every editor (only MkRender autosaves), a crash report of the tool itself that MkQA can open (no tool writes one), an undo history panel.
  - [ ] **KIT2. Shared editors**: curve, gradient, timeline and node graph (MkFx, MkUI and MkRender each have a part of their own), a property grid that edits several objects and resets to the default.
  - [ ] **KIT3. Assets**: a picker with thumbnails, file dialogs, large tables and trees that draw only what is visible, assets dragged from one tool to another.
  - [ ] **KIT4. Look and access** (row first: the suite has one dark theme): a UI scale setting and a scale per monitor (now read once at start), text size, light and high contrast themes, named panel layouts, native Wayland windows.
  - [ ] **KIT5. Languages** (decided: `docs/DECISIONS.md` 2026-12-25): language files loaded at start (now two languages compiled in), the system's language at first start.
  - [ ] **KIT6. Tests and help**: golden pictures of the tools' windows in CTest, the kit's tests without a MkAudio checkout beside it, one settings window, help pages opened from the tool.
- [ ] **Manager features** (the Unity Hub / Epic launcher list; module browsing stays in the editor's modules panel).
  - [ ] **HUB0. Jobs and fixes**: progress in bytes, cancel and resume for every install, clone and sync (on KIT0); PowerShell required by the Linux package that needs it, and the package at the current version; a project folder dragged into the window to import it, an engine taken off the list (its folder stays), a UI scale setting, the last finished jobs with their output.
  - [ ] **HUB1. Releases**: release notes, a choice of older engine patches, removing an engine, going back to a tool's previous version, stable and preview channels (row first), a signed index (now SHA-256 from the same index as the address).
  - [ ] **HUB2. Projects**: the pinned engine version changed from the list, a preview of what an upgrade changes, duplicate and archive, tags, a last opened column, size on disk and clearing build folders, uncommitted and unpushed work in the row.
  - [ ] **HUB3. Build and export** from the project row through the engine's scripts, a check of the Android and web toolchains, fix buttons on Linux.
  - [ ] **HUB4. New project**: a module picker (the template's module list is read but no screen shows it).
  - [ ] **HUB5. Packages**: AppImage or Flatpak, macOS in the install script, a signed Windows installer (certificate: `docs/ROADMAP_HUMAN.md`).
  - [ ] **HUB6. Support**: a diagnostics zip, settings export and import, a proxy setting, a page with samples, news and tutorials, tests of the install script.
- [ ] **Contract and MCP features**.
  - [ ] **CON0. Fixes**: `mkcoedit_server` replaces its file without deleting it first (a crash in between leaves only the `.tmp`) and saves painted files and tables too (now the scene only); a periodic snapshot, so a long session doesn't turn newcomers away (at 100,000 painting ops now; decided: `docs/DECISIONS.md` 2026-12-25); a longer room token and a limit on wrong tries for LAN sessions.
  - [ ] **CON1. Formats written down**: `.fx`, `.ui`, `.scenario`, `.rec`, sound events, tables and the report zips in the contract, one `check` command for all of them, fuzzing of every parser.
  - [ ] **CON2. References**: find every use of an asset and rename it across scenes, tables, screens, effects and sounds, by path, as one library call every tool uses.
  - [ ] **CON3. Live link**: reconnecting, a client for the event stream, and one way to send unsaved edits to a running game (MkFx, MkUI; engine).
  - [ ] **MCP0. Packaging**: a manifest so the Manager installs it, CI.
  - [ ] **MCP1. Protocol**: pictures returned as images, read-only and destructive marks, required fields, progress and cancel, the manual and `API.txt` as searchable resources.
  - [ ] **MCP2. Writing** (decided: `docs/DECISIONS.md` 2026-12-25; now reading, running and tuning in memory only): scenes, screens, tables, effects and sound events edited only through each tool's CLI and its checks, with a dry run and undo.
  - [ ] **MCP3. QA**: scenarios written and run, reports and replays opened, `mp_test` with network conditions.

---

## Editor usability (proposed 2026-11-04, 2026-11-09 and 2026-11-25, not scheduled)

Pick items before work starts, and put open design questions in `docs/DECISIONS.md` first. Editor-only, doesn't change the shipping exe, and adds no authoring tools inside the editor (criterion ④). Scene tree, inspector, viewport, gizmo and select-by-kind items belong to MkRender (`../tools/MkRender/docs/ROADMAP.md` 4); game UI items belong to MkUI Designer. Numbers are those of the 2026-11-04 list; done items are in `docs/CHANGELOG.md`.

- **Tables** (`module-data`, `TablesPanel.cpp`; `.table` stays the source, Excel or Google Sheets only for editing): watch the remembered CSV for changes, so a save in the spreadsheet offers the reimport by itself (Reimport, the preview and the Excel trap checks are done, `docs/CHANGELOG.md` "Tables: Reimport"). No formulas in the engine.
- **[Debug] split into windows** (decided 2026-11-25; [Console], [Profiler] and [Simulation State] are already dockable windows and the [Window] menu is grouped): a "Debug" layout preset that docks them as tabs, the "Build" preset putting [Build Profiles] + [Build Output] large (the profiles window floats now), and saved `layout.ini` window names moving to the new names on load if any name changed. Select by condition is deferred.
- **Play timeline** (33): a mark for the tick where a rewind replay differs from the recording (`SimDebug::replayError` is only text, so `Timeline` needs a tick field and `kApiVersion` goes up) and simulation event ticks (solo play only, decided 2026-11-24).
- **Smaller ideas** (from `notes/archive/EDITOR_UX_PROPOSALS_2026-11-25.md`; not found in the code by name on 2026-12-25): recent commands and settings pages in the command palette, a mark on shortcuts that collide, three first-step cards in a new project, a tint while playing, a click on a log line's tick that takes the replay there.

## Technical artist proposals (proposed 2026-11-04, not scheduled)

Aimed at a technical artist (TA) who owns a game's look: writing shaders, checking their cost and keeping the look from breaking. **Nothing here is decided yet**: pick items before work starts, and put open design questions in `docs/DECISIONS.md` first. Sizes are estimates. ★ marks the highest-value items.

**What a TA has today**: style presets, Blender material features, [Look Dev], view modes, GPU capture, `--benchmark`, post values with LUT grading, project surface shaders (`assets/shaders/<name>.surface.hlsl`, with parameters, textures, a vertex offset, errors in Problems and budgets) and the material graph in MkRender (`docs/CHANGELOG.md`, 2026-12-21).

**Principle**: shaders are text edited in an external editor or generated from a MkRender material graph, and looks are checked and tuned in the MealKit editor.

**Suggested order**: T3 when a TA is comparing looks (T10 if an engine upgrade breaks a game's look). All are editor or tool work or debug-only shader paths, view-side.
### Checking a look (no project shaders needed)
- [ ] T3. **[Look Dev] references and comparison** (M). A grey ball, a chrome ball and a color chart beside the model; a split view of two states (lighting model, HDRI, LUT or a saved image).

### Keeping a look under control
- [ ] T10. **Project look tests** (M). `--render-golden` for a game project's own shots (`tests/golden/`, `shots.txt`, an update button in [Debug] > [Tests]) on both backends. Works with style presets alone.

### Later, when a game asks
- T12. Project post effects: one full-screen function in the same form as surface functions, an opt-in pass with no cost when off.
- T13. Shaders in source modules, so a look can be shared between projects.
- T14. Project shaders for particles (`.fx`) and `.ui` nodes.

Open: how many surface shader pipelines are acceptable (each shader multiplies the lighting model, skinned, shadow and outline pipelines), and surface files must go through the same stage 5 shader conversion as engine shaders.

## Platform and tool leftovers (found 2026-12-16 by searching the code for stubs, not scheduled)

Stand-ins that were written down only in code comments. None blocks the current game (FuseTag on Windows and Linux); each matters when its platform is shipped. Everything here is code an agent can write, but the macOS and Android parts cannot be built or run on the Linux machine (checks go to `docs/ROADMAP_HUMAN.md`).

- [ ] **macOS file dialogs** (`platform/macos/FileDialog.cpp`): every dialog returns "cancelled". `NSOpenPanel` / `NSSavePanel` (an `.mm` file, ARC) is needed before the macOS editor (stage 5).
- [ ] **macOS text input without IME composition** (`platform/macos/Window.mm`): Korean text arrives only once composed, so the composing syllable isn't shown. Needs `NSTextInputClient` on the view.
- [ ] **macOS and Android have no ImGui platform layer** (`cmake/MealKit.cmake`: "no ImGui platform layer yet"): no debug UI. Android also has no online backend and no live connection; macOS no online backend and no editor.
- [ ] **WebGPU on Windows and macOS**: the surface exists only for X11 and Emscripten (`WgpuDevice.cpp`: "WebGPU surfaces aren't implemented on this OS yet"; `MealKit.cmake` stops with `FATAL_ERROR`). WebGPU also has no depth read (`depthTextureIndex` is 0), so soft particles (`kParticleSoftShift`) don't fade there.
- [ ] **Android store release** (`cmake/AndroidApk.cmake`): the APK is signed with a debug-style key; a store release needs an app bundle (AAB) and its own signing key.
- [ ] **Android gamepad limits** (`platform/android/Gamepad.cpp`): one pad; no connect or disconnect (the NDK has no event for it, `InputManager.InputDeviceListener` through JNI would give one); buttons held at a focus loss stay down.

## Deferred features, now planned (decided 2026-12-02, order and approaches proposed)

Every row that was "Deferred" in `docs/DECISIONS.md` is now planned (`docs/DECISIONS.md` 2026-12-02), in the order below; the row's `#N` is its place here. **Voice chat comes first** (after the two items it needs). The approaches are proposals: before an item starts, its design questions become a `docs/DECISIONS.md` row decided with the user (CLAUDE.md "design questions"). Everything stays opt-in with no cost when off, view-side unless a row says otherwise, and keeps the two fixed rules (ECS structure, determinism). Items needing a person, a device or an account have their line in `docs/ROADMAP_HUMAN.md` "Deferred features". Sizes: S ≤ 1 day, M a few days, L a week or more. Done items are removed here and described in `docs/CHANGELOG.md`.

**Gates** (finished only if the measurement says so; otherwise the row goes back to "Not included" with the numbers): #10 GPU-driven rendering (`--benchmark` shows CPU render preparation as the bottleneck), #24 rollback netcode (8 ticks of re-simulation fit the 4 ms tick budget). #14 deferred rendering, #30 PGO, #33 general ECS and #34 engine DLLs left the plan on 2026-12-25 (`docs/DECISIONS.md`); the numbers of the others stay.

### Tier 1: voice chat
#1 packet encryption, #2 Opus and #3 voice chat V1~V5 are done (`docs/CHANGELOG.md` "Packet encryption for direct UDP", "Opus and the stb_vorbis review", "Voice chat V1" … "Voice chat V5"; design in "Voice chat V1"). Left for agents:
- [ ] **Browser voice, what is left**: the worklet build of `coop` runs (CHANGELOG "Browser voice and the relay"). Left: the microphone and a second player (a person with a microphone, `docs/ROADMAP_HUMAN.md`), and building the other samples for the web after the flag change.
- [ ] **Android APK with the `RECORD_AUDIO` Java methods**: this machine has no Android SDK, NDK or Java, so an agent cannot build it here (the device try is in `docs/ROADMAP_HUMAN.md`).

### Tier 2: small library and format items
| # | Item | Proposed approach | Needs | Size |
|---|---|---|---|---|
| 7 | **Basis Universal / KTX2** | Measure two ways on the Android test phone and pick one: (a) the cook writes ASTC per platform (astc-encoder), (b) one KTX2 UASTC file transcoded at load to BC7, ASTC or ETC (transcoder only in the exe). Replaces the CPU BC decode (`docs/DECISIONS.md` 2026-12-01) | Android phone (see `docs/ROADMAP_HUMAN.md`) | M |

### Tier 3: rendering opt-ins (continues "Opt-in rendering features" above; each measured with `--benchmark`, DX12 and Vulkan together)
| # | Item | Proposed approach | Needs | Size |
|---|---|---|---|---|
| 9 | **Forward+** (built 2026-12-17, `docs/CHANGELOG.md` "Forward+ and the soft particle engine side") | Cost measured 2026-12-17 (about 0.1 ms per light of average overlap at 720p, culling 0.4 ms at 1024 lights, `docs/CHANGELOG.md`). Done criteria decided (`docs/DECISIONS.md` 2026-12-17). Left: the DX12 hand check, the off-path check against a build from before Forward+, a tighter cell test, tags for MkRender / feedback / game and the game copies' `GameMain.cpp` budget list | RHI compute (done) | L |
| 10 | **GPU-driven rendering** (gated) | Compute frustum + Hi-Z culling, then `ExecuteIndirect` / `vkCmdDrawIndexedIndirectCount`; first cull in compute only, indirect draws after | #9 | L |
| 11 | **Real-time GI** | Technique chosen 2026-12-19: a rasterized probe volume (a prototype is built, `docs/CHANGELOG.md` "Probe volume GI"; DDGI needs ray tracing, #13, and voxel GI was the heavier alternative). Left: sun shadows beyond the main view's cascades (the faces use the main view's shadow map only), a cheaper update (one pass cube target, a lower face size), a volume that follows the camera, occlusion between probe and surface (chebyshev), baked probes as the default path, the editor box gizmo, the DX12 hand check. Default stays baked SH and probes | #9, #13 for ray-traced probes | L |
| 12 | **Mesh shaders** | Meshlet path for static meshes (meshoptimizer is already vendored), DX12 mesh shaders and `VK_EXT_mesh_shader`; off on devices without them | #10 | L |
| 13 | **Ray tracing** | RHI acceleration structures (DXR, `VK_KHR_ray_query`); first user is probe tracing for #11, then shadows and reflections; off without hardware | RHI work, a DXR GPU | L |

### Tier 4: gameplay, animation, UI and audio
| # | Item | Proposed approach | Needs | Size |
|---|---|---|---|---|
| 15 | **Sim-side root motion** | A per-clip curve baked into whole millimeters per tick (like `path`), sampled by the animation state's tick; per-clip flag, so existing clips keep the visual-offset path. Changes the simulation version: regenerate replays | none | M |
| 16 | **Recast navmesh** | Runtime, bake function and `ai` route built (`docs/CHANGELOG.md` "Recast navmesh"). Left: collect the scene's static triangles, an editor command that bakes and writes the mesh into the project, loading it at match start; compare the baked mesh and paths on all CI platforms | none | S–M |
| 18 | **Text shaping** | HarfBuzz (MIT) plus a bidi pass as an opt-in module for projects whose languages need it (Arabic, Thai, Hindi); off for Korean, English, Japanese | MkUI font path check | M–L |
| 19 | **Steam Audio** | An opt-in MkAudio spatializer: HRTF first, then occlusion from scene geometry; recheck the Apache-2.0 license and report the exe size | none | L |
| 20 | **MkAnim** | A separate repo: 2D skeletal runtime plus a DragonBones-compatible subset importer; view only | a 2D game that needs it | M–L |
| 21 | **Genre templates** (racing) | A `sample-racing` repo and a genre list in "New Project", after the samples settle (the cost is upkeep) | #15 helps | M |

### Tier 5: network, online and content delivery
| # | Item | Proposed approach | Needs | Size |
|---|---|---|---|---|
| 22 | **Async asset streaming** | Models and sprites are built (`docs/CHANGELOG.md` "Async model streaming", "Sprite images load ahead"); left: UI images and sound, the hitch measurement, the web check. Design 2026-12-16 (`docs/DECISIONS.md`). On the shared Job System: pack reads and decompression on workers, GPU upload within a frame budget, a placeholder until ready. View assets only; tables and scenes the simulation reads still load at match start | #8 (done) | L |
| 24 | **Rollback netcode** (gated) | An opt-in `net.mode = rollback` for 2~4 players and few objects, built on the existing snapshot and rewind (`--rewind-test`): small input delay, re-simulate up to N ticks. A small versus sample proves it | a versus sample | L |
| 25 | **Server verification** | Determinism makes it cheap: the client uploads its input replay and claimed result, a headless verifier re-simulates and compares the final hash; progress files are signed with a server key | #1, #26 | M–L |
| 26 | **Account servers and game DB** | No own backend: a backend-agnostic interface in `online` (sign-in, storage, leaderboard) with a self-hosted Nakama adapter first, PlayFab later, as game modules | a server to host (`docs/ROADMAP_HUMAN.md`) | M–L |
| 27 | **Module upload server and market** | Keep the registry repo as the source; add a submission flow (GitHub sign-in, release zips on GitHub Releases, ratings through stars and Discussions) before any server of our own | publishing accounts | L |

### Tier 6: tools
| # | Item | Proposed approach | Needs | Size |
|---|---|---|---|---|
| 29 | **Figma integration** | A Figma plugin (runs inside Figma, so no REST rate limit) that exports frames to the `.ui` intermediate format. A smaller first step: a script that reports where Figma variables and `theme.ui` differ, writing nothing | a Figma account | M |

### Tier 7: changes that touch the two fixed rules (last; the DECISIONS row must say how the ECS structure and determinism are kept)
| # | Item | Proposed approach | Needs | Size |
|---|---|---|---|---|
| 31 | **Scripting, the rest** | The view-side part is built (CHANGELOG "Scripting"; mods reach players through the Steam Workshop, CHANGELOG "Steam Workshop for mods"). Left: scripts reading more of the view (a generic way to bind UI values to `script::Runtime::values`; coop does it by hand through one HUD field), sound and camera hooks, a script SDK for languages other than C, **simulation scripts** as an integer-only subset with a fuel limit per tick and their state inside the hashed `WorldState` (SimCheck learns the wasm imports; its own DECISIONS row first), Windows/Android/macOS builds of `third_party/wamr` checked, no browser build (no WAMR platform layer for Emscripten) | #23 for mods | L |
| 32 | **Fixed-point gameplay math** | A `Fixed` type in `core/DetMath.h` and a SimCheck rule that lets a project require it in its gameplay code. Jolt stays float. Compare on every CI platform | cross-platform runs (`docs/ROADMAP_HUMAN.md`) | M |

## Gaps against common engine features (proposed 2026-11-25, not scheduled)

From a review of terms in other teams' engine talks (Unreal, Unity, own engines) against MealKit. **Nothing here is decided yet**; pick items before work starts. Everything stays opt-in and keeps the two fixed rules, ECS and determinism (`docs/DECISIONS.md` 2026-11-25). Already present or deliberately left out (OpenGL/DX11, deferred rendering, general ECS, particle editor, own DB/backend) aren't repeated here.

**Suggested order**: G12 for designers; G18 before the first mobile or shipped game; G9 when a game asks; G6 only after the genre question is answered.

Re-reviewed 2026-11-25 against a second term list (Unreal 5, Unity 6, GAS, Niagara, MetaHuman, froxel fog, mesh shaders, IOCP, FlatBuffers, StateTree, ONNX, MCP and so on). Most of it was already present or decided: the gameplay ability pieces (`cooldown`, `health`, the combat set), gameplay tags (G8, done as the `tags` source module: hierarchical names with parent matching, `docs/CHANGELOG.md` "Combat framework"), IK, root motion and motion warping, ragdoll, terrain, PCG (`procgen`), `ai` (utility + states; behavior trees only as data if a game finds it too flat), RenderDoc/PIX/Tracy, glTF with FBX through Blender (G5), `--gym` (G7, ONNX left out on purpose), compute (G1), post and outline passes, froxel fog, mesh shaders and ray tracing (later opt-ins under "Visual feedback proposals"), and `--query` / MCP-style asking (A6, `docs/ROADMAP_HUMAN.md`). Left out by design: IOCP for the UDP lockstep path (no MMO server; a TCP server on IOCP is proposed separately, `docs/IOCP_SERVER_DESIGN.md`, `docs/DECISIONS.md` 2026-12-02), FlatBuffers (input-only packets of 8 bytes per player), a DB/cache/message queue backend, StateTree-style graphs, a MetaHuman-class character creator, Substance and modeling tools (criterion ④). What is genuinely missing:

- [ ] G9. **Fracture and destruction** (M~L; DECISIONS row first). A pre-fractured model (pieces cut in Blender) that is swapped for rigid bodies on a hit, with pieces created in a fixed order and removed after a tick budget so the simulation stays bounded and deterministic. Not Chaos-style runtime fracturing. Open: sim-side bodies (hashed) or view-side debris only; the piece cap.

Re-reviewed 2026-12-07 for features common in Unity and Unreal that appear nowhere in this roadmap or in `docs/DECISIONS.md`. Each needs a DECISIONS row decided with the user before code starts. Looked at and left out: level streaming / World Partition (every lockstep peer holds the full simulation state; view-side streaming is planned #22), visual scripting and a general sequencer (decided not to build, "Roles and tools review"; a small cutscene timeline is planned, MkRender RD13). Occlusion culling is part of planned #10 (Hi-Z, gated).

- [ ] G12. **Vehicle physics** (M). Jolt's `VehicleConstraint` (wheeled, inside Jolt, so the cross-platform determinism build covers it) as a scene kind or a source module; suits physics party games and is the base for the racing template (planned #21). Open: a built-in scene kind like `joint` or a source module; input mapping to the 8-byte tick input.
- [ ] G13. **Water and buoyancy** (M). Built: CHANGELOG "Water material", "Water volumes, buoyancy and swimming", "Water refraction, ripples and the view from below" and "Currents, planar reflection, caustics, wet surfaces, underwater sound"; left: diving, ragdoll parts floating, and the DX12 check.
- [ ] G14. **`objects` platforms following a path** (S). What is left of "Splines for `path`" (smooth paths and the camera Rail are done: `docs/CHANGELOG.md` "Splines for `path`"): moving platforms that walk a `path` object by its integer-millimeter distance, with the distance in `WorldState`. Wait for a game or sample that has a moving platform.
- [ ] G15. **Quest and objective source module** (M). Objectives with counters and states driven by the module composition event → action table, shown by `screens`; designer-facing like `dialogue`. Open: simulation or view state (same question as R4 for dialogue), saving progress through `SaveData`.
- [ ] G16. **Cloth, view-side** (M). Capes, flags and banners as view-only Verlet or Jolt soft bodies outside the simulation world, so nothing is hashed. Open: Jolt soft body versus our own Verlet (size and cost), how the cloth is authored in Blender.
- [ ] G17. **Photo mode** (S). Free camera, hidden UI, paused or stepped time and a high-resolution capture; mostly R3 (free camera in replays, waiting on its decision in `docs/ROADMAP_HUMAN.md`) shipped to players.

Re-reviewed 2026-12-07 for needs that appear nowhere in these documents (a keyword search of ROADMAP, ROADMAP_HUMAN, DECISIONS, CHANGELOG and CODING_MODEL, not a code audit: check the code before starting). Each needs a DECISIONS row decided with the user before code starts.

- [ ] G18. **Mobile suspend and resume in a match** (M). A phone call or app switch stops one peer, and lockstep stops the whole match. Open: pause the match for everyone with a timeout, or drop the peer to an empty slot and let it rejoin through late join (`net` reconnect path); what the host does when it is the one suspended (host migration). No `APP_CMD_PAUSE`/`APP_CMD_STOP` handling was found in `platform/android/`.
- [ ] G19. **Mobile frame cap, heat and battery** (S–M). A project setting and player setting for 30/60 fps on phones, a lower cap on low battery or when the device reports thermal throttling (Android thermal API), shown in the benchmark. Ties into the Android budget table (`docs/ROADMAP_HUMAN.md` "Android on a device"). View side only.
- [ ] G20. **Morph targets (blend shapes)** (M). glTF morph targets for faces and lip sync, view side only, weights from animation clips or game code; pairs with `dialogue`. Open: GPU path (a delta buffer per mesh in the bindless shape, DX12 and Vulkan) and the vertex budget; whether the Blender add-on checks them.
- [ ] G21. **HDR display output** (M). HDR10 / scRGB swap chains as an opt-in where the display supports it; the scene is already rendered in HDR, so the work is the output transform, a paper-white setting and the UI brightness. DX12 and Vulkan together; off by default.
- [ ] G22. **Screen reader and text-to-speech for menus** (M). Reading focused MkUI widgets aloud through the platform's accessibility API, alongside the existing color-blind setting and subtitles. Open: one engine interface with per-OS backends in `platform/`, which widgets carry a spoken label. Console certification and some stores ask for it.
- [ ] G23. **Chat filtering and reporting** (S–M). A word filter for lobby chat and player names (per-language lists in the project), block and report actions that call `online::Service` where the backend has them. Store and console review items; today chat has none.
- [ ] G24. **Crowds: skinned instancing** (M–L). Many copies of one skinned character drawn with shared animation data (baked pose textures or one palette per animation frame), beyond animation LOD (optimization #7). View only. Wait for a game with crowds.

- [ ] G6. **Server-authoritative networking** (snapshot interpolation, dead reckoning, client prediction, dedicated server): "Not included" in the deferred table. Only if the target genre needs competitive PvP with many players or MO/MMO; the dedicated server questions are answered and the dedicated server is built (`docs/CHANGELOG.md` "Dedicated server"), so what is left is only the genre question. Network relevance filtering (was G10) belongs here too: lockstep doesn't need it, since every peer holds the full state.

## AI agents and game developer ease (proposed 2026-11-18, not scheduled)

A review of how well an AI agent (and a developer new to MealKit) can read the engine and make a game with it. **Nothing here is decided yet**; pick items before work starts. A1 and A2 became the first beta release (code side done, `docs/CHANGELOG.md` "First beta release"; publishing is in `docs/ROADMAP_HUMAN.md`); A4 is done (`docs/CHANGELOG.md` "Shorter project agent notes").

**Already strong**: one answer per problem (`docs/CODING_MODEL.md`, the template CLAUDE.md and the cookbook teach the same patterns); mistakes caught by tools at build time with what to use instead (SimCheck `SIMnnn`, STR001, `check_layout`); every piece of game data is text (`.table`, `.tuning`, `.ui`, `.events`), so an agent edits data as well as code; self-checks without a person (`--bot`, `--capture`, `tests/*.scenario`, `mp_test`, replays); one `MEALKIT_FIELD` declaration reaches the hash, snapshots and editor panels.

**Suggested order**: A5.

- [ ] A5. **More cookbook recipes** (S each). Done: "A new kind from a table row" (`docs/CHANGELOG.md` "Cookbook: a new kind from a table row") and "A map gimmick with scene objects" (`docs/CHANGELOG.md` "Cookbook: a map gimmick"). Left: add a weapon and add an enemy kind (the samples have no weapon or enemy table yet, so the recipes wait for a sample that has one: the check compares code with sample files), add a game mode (the samples have one mode only, so it waits for a sample with two). Each one is also the pattern an agent copies. English and Korean together.
- Higher-level building blocks (source modules: `health`, `ai`, `inventory` and `minimap` exist; more are written when a game asks) help game developers and agents the most.

## Visual feedback proposals (drafted 2026-10-29, not scheduled)

Goal: **a designer adds light and glow to an event with one `game.feedback` reaction**, like shake. Same rules as the existing columns: strength from `strengthFrom`/`strengthFull`, position from `positionFrom`, view side only, scaled by player settings, previewed in the [Feedback] panel. Event lights, glow kicks and hit flash are done (designer independence D2, `docs/CHANGELOG.md` "Feedback table: lights, kicks, hit flash"); nothing below is decided. The open questions become `docs/DECISIONS.md` rows when an item is picked.

**More feedback columns** (accessibility first: it guards every column that follows)
- [ ] **Accessibility**: one "flashing lights" setting multiplying `light`, `hitFlash`, `bloomKick`, `exposureKick` and `flash` (open: one slider or two), and a photosensitivity guard limiting large whole-screen brightness changes to 3 per second.
- [ ] **Object glow pulse** (`emissivePulse`, `emissivePulseSeconds`, target from `targetFrom`): the hit or activated object's emissive and rim light up and fade. Open: where the per-instance emissive scale lives (share the flash byte or add a word to the 64-byte instance).
- [ ] **Editor**: View Mode > Event Lights (each active event light as a wire sphere with its range); the preview fires `hitFlash`/`emissivePulse` at the look dev object. Open: hit flash colors other than white (instance data size).

**Shading techniques** (each a toggle; cost is a guess for the reference PC, measured with `--benchmark` before deciding; ordered by effect per millisecond; overlaps with "Opt-in rendering features" are built there)

| # | Technique | What it gives | Rough cost | Notes |
|---|---|---|---|---|
| A | Decals (projected boxes) | Scorch marks, footprints, blob shadows; events leave traces | 0.05 ms measured | Built 2026-12-19 for feedback decals (`docs/CHANGELOG.md` "Decals"). Left: decals placed as scene objects, lighting (they are unlit), the [Feedback] panel preview, the DX12 hand check (`docs/ROADMAP_HUMAN.md`) |
| C | Soft particles | Particles stop cutting lines into surfaces | ~0.1 ms | Renderer and RHI done in MkRender (`docs/CHANGELOG.md` "Soft particles in MkRender"; `.fx` `softness` was only the edge blur). Engine side built 2026-12-17 (`.fx` `softDepth`, project setting `softParticles`, `docs/CHANGELOG.md`). Left: the DX12 hand check, `--benchmark` cost on the reference PC |
| F | Animated emissive (glTF `extras`) | Glowing runes, screens, lava without keys | ~0 | Built 2026-12-19 as the `mealkit_glow` extras (`docs/CHANGELOG.md` "Animated emissive"). Left: DX12 hand check, an emissive map that scrolls, a per-instance phase |
| B | SSAO (half-res, Alchemy style) | Objects sit on the ground | 0.55 ms measured (8 samples) | Built 2026-12-19 as the `ambientOcclusion` project settings (`docs/CHANGELOG.md` "Ambient occlusion"). GTAO method built 2026-12-19 (`ambientOcclusionGtao`, CHANGELOG "GTAO"). Left: a Toon band-darkening mode, depth-aware upsampling, temporal accumulation for GTAO (needs TAA), a bent-normal / multi-bounce term, occlusion in offscreen targets, the DX12 hand check (`docs/ROADMAP_HUMAN.md`) |
| D | Screen distortion (analytic list in the uber pass) | Heat haze, shockwaves | ~0 when unused | Built 2026-12-19 (`docs/CHANGELOG.md` "Screen distortion"): `render::Distortion` rings and discs, used by the feedback `shockwave` column. Left: occlusion by objects, an editor preview, the DX12 hand check |
| E | Height fog + sun light shafts | Atmosphere, depth | height fog was already built; shafts ~0.35 ms measured while the sun is on screen | Shafts built 2026-12-19 as the `lightShafts` project settings (`docs/CHANGELOG.md` "Sun light shafts"). The upsample is depth-aware since 2026-12-19 (`docs/CHANGELOG.md` "Half resolution contact shadows"). Left: shafts through particles and fog density, the DX12 hand check (`docs/ROADMAP_HUMAN.md`) |
| G | Spot lights + cookies | Flashlights, stage lights | light table 48 instead of 32 bytes per light | Built 2026-12-19 (`docs/CHANGELOG.md` "Spot lights and cookies"). Left: a cookie field on the scene object (needs an asset texture reference), spot gizmo in the editor. Shadows for spots and point lights: built 2026-12-19, see CHANGELOG "Spot and point light shadows" |
| H | Edge-detect outline (post) | Cleaner Toon outlines with inner lines | measured +0.25 ms at 1280x720 | Built 2026-12-19 as the `edgeOutline` project settings (`docs/CHANGELOG.md` "Edge outline"). Left: a color setting, normal/id based edges for flat creases the depth does not bend, a Toon preset that turns it on |
| I | Screen space contact shadows | Small sharp shadows near the camera | measured +0.4 ms at 1280x720 since the half resolution version (sun facing floor everywhere) | Built 2026-12-19 as the `contactShadows` project settings (`docs/CHANGELOG.md` "Contact shadows", "Half resolution contact shadows"). Left: telling sun light from ambient (it darkens both), a quality preset |
| J | Subsurface wrap | Softer skin and wax | ~0 (one term in the sun lighting; the material table grew from 128 to 144 bytes per material) | Built 2026-12-19 as the `mealkit_subsurface` extras (`docs/CHANGELOG.md` "Subsurface wrap"). Left: wrap through point lights, a back-lit transmission term for thin things (leaves, ears), a Blender add-on panel |
| K | Hatching | Drawn look for Toon shadows | ~0 (not measured: a few instructions in the Toon pixel shader) | Built 2026-12-19 as the `hatching` project settings (`docs/CHANGELOG.md` "Hatching"). Left: object or UV space lines that do not swim with the camera, hatching for PBR, a per material switch |

Suggested order: A and C → F and B → D, then the shockwave column → the rest when a game needs them. TAA, depth of field, camera motion blur, volumetric fog and screen space reflections are built (`docs/CHANGELOG.md` "TAA", "Depth of field", "Camera motion blur", "Volumetric fog", "Screen space reflections"). Later opt-ins, not ruled out (no minimum spec, `docs/DECISIONS.md` 2026-11-25): froxel volumetric fog, ray tracing, mesh shaders, deferred shading.

## Roles and tools review (proposed 2026-11-04, not scheduled)

A pass over every game development role, applying criterion ④ role by role. **Nothing here is decided yet**. It comes from documents and code searches, not from running each feature, so check an item's "now" before building on it. R1 and R2 became the first beta release (code side done; publishing is in `docs/ROADMAP_HUMAN.md`).

**Conclusion**: most roles work in external tools and need only a connection from us. The real gaps are in the work roles share: collaboration setup, installing the tools, and capture for trailers.

**How to sort a job**: judged away from our runtime → external tool (modeling, composing, scheduling); judged only inside the real game → external, and we build import, preview and checks (textures, materials, animation); tied to our data formats or determinism rules → the editor or a MealKit tool (tuning, scenes, rule data, replays).

| Role | Now | What we'd add |
|---|---|---|
| Systems and balance design | [Data], [Balance], [Tests] | (none left) |
| Level design | Scenes, terrain brushes, prefabs, D9 triggers, platforms, timers, `path` objects for AI patrols, `joint` objects | |
| Narrative | `dialogue` source module 0.2.0 (`.dialogue` scripts, choices, flags, typewriter reveal, a dialogue box; its state is in the simulation) | R4 (a DECISIONS row for where dialogue state lives), the composition system |
| Texture art | Texture cache, [Look Dev] [Materials] page | — |
| Animation | State table, animation events, 2D blend spaces, two-bone IK, visual root motion, motion warping | Sim-side root motion (planned #15) |
| Technical art | [Look Dev] [Materials] page, pixel inspector, project surface shaders, material graph | T3, T10 |
| VFX | Own particle runtime, MkFx | "MkFx features" |
| UI/UX | MkUI Designer; Penpot optional | Nothing (Figma when designers can only use Figma) |
| Sound and music | DAW → MkAudio | "Audio features" |
| Localization | Per-language string files, font glyph check, pseudo-localization in the engine's `ui` module (not in MkUI Designer yet, MUI5) | R5 |
| Build and release | D1 shared folder, Manager packages | R2 publishing, R6; D1's check on a real PC |
| Data analysis | No telemetry | R7 |
| Marketing | No capture mode | R3 |

Gameplay, engine and network programming, concept art, modeling and rigging, cinematics (Blender, plus the small cutscene timeline of MkRender RD13), QA and production need nothing from us.

- Later, when a game asks: R5 translation exchange (string files to and from a translation tool's format, missing keys, overflowing text); R6 store upload script around `steamcmd` after Export; R7 analytics module (needs a server, stays outside the engine).
- **Not to build**: scheduling, issue tracking and document tools; modeling, texture painting and composing tools; visual scripting (the module composition event → action table has no branches or loops, `docs/DECISIONS.md` 2026-12-03) and a general sequencer (the cutscene timeline, MkRender RD13, only places events in time: `docs/DECISIONS.md` 2026-12-25).
