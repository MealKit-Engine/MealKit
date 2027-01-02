# MealKit engine roadmap

**Only work that is left and that an agent can build and check without a person** (anything that needs a person, a device, an account, publishing or a decision only the user can make, including work blocked by one, is in `docs/ROADMAP_HUMAN.md`; when that is resolved, the unblocked work comes back here). A finished item is removed from this document and its details go to a file in `docs/changelog/`, which a release moves to `docs/CHANGELOG.md`; a name quoted elsewhere as ROADMAP "…" for a finished item is found there by the same name. Reasons for decisions and the "Deferred" table are in `docs/DECISIONS.md`. When the order changes, update this document.

## Where it stands (v0.9.54, 2026-12-17)

Stages 0~4 are done (v0.4~v0.8), the contract review and the cookbook are done (v0.9.0, `docs/CONTRACTS.md`), the engine is a kernel plus 22 engine module repos (`docs/ENGINE_MODULES.md`), the game UI runtime and its Designer live in MkUI, the repos are public, and the editor builds and runs on Linux with Vulkan. 2D on the 3D engine (sprites, flipbooks, tilemaps, lit sprites, parallax) voice chat (V1~V5 in code), mods (DLC and mod packs, `--make-mod`, `needs`, model mods, sandboxed view-side WebAssembly scripts), async model streaming, Forward+ (clustered point lights, Auto by default) and D3D12MA are done (`docs/CHANGELOG.md`). **The engine is a 0.x beta until 1.0, the official release** ("Versions"): work is not held back for it, and contracts change only through the rules there.

**Next, in order**:
1. **Deferred features, now planned** (2026-12-02): the rest of the tiers below in their order (#1 packet encryption, #2 Opus and #3 voice chat are done in code; voice chat's device checks are in `docs/ROADMAP_HUMAN.md`).
2. **Module composition** leftovers (section below).
3. **The pool**, picked before work starts (suggested order when nothing above is blocked; it interleaves with the tiers when the user picks): AI agents A5 → visual feedback A/C (decals, soft particles) → opt-in rendering features (1) → engine gaps → the rest of the tool suite rows ("Suite tools at commercial level" has the order between the tools) → optimization #5~#7 only after a measured bottleneck.

Work that needs a person, a device, an account or a decision (the first beta release, multiplayer modes with the lobby browser, stage 5 and the hand checks of items written on Linux) is in `docs/ROADMAP_HUMAN.md`.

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
| Whole frame (GPU) | 8 ms or less (half left as headroom at 60 fps) | about 2.2 ms (arena, shadows/post on: opaque 1.33, shadow 0.39, post 0.45, 2026-10-27 `--benchmark 20`). 2027-01-01, same chip, bigger sandbox, average of two runs: 3.3 ms (opaque 2.14) with MkRender 0.70.1, 7.5 ms (opaque 6.37) in engine 0.9.113 |
| Simulation tick (30 Hz) | 4 ms or less per tick | 0.9~2.5 ms (2,000 bodies) |
| Draw calls | 200 or fewer | 26 (816 instances, arena) |
| Network (4 players, host send) | 10 KB/s or less | about 8 to 10 KB/s (sandbox, 2,000 bodies, Linux, 2026-12-25) |

## Versions

The engine version is `VERSION` at the repo root. **MealKit is a beta on 0.x until 1.0** (`docs/DECISIONS.md` 2027-01-01). Version numbers mark progress and promise nothing beyond the rules below.

**1.0 is the official release.** It waits until the engine and its tools are comparable to a commercial engine, everything is in place and all promotional materials are ready, and it needs the user's own yes. No date is set. What has to be true first is listed in "1.0 checklist" below.

**Release rhythm** (dates in Korea time): a preview on the 1st of each month; on the 15th that preview becomes everyone's release and a new preview goes out. Releases before 1.0 may also go out between these dates (the user, 2027-01-01): an extra one is a preview, and everyone's release stays on the 15th, which takes the newest preview. So no extra preview after the 8th unless it fixes a serious fault. Every release needs green Linux, Windows and Mac tests; 1.0 needs the user's own yes. How to run one: MealKit-Releases `README.md`.

- **PATCH** (0.9.9 → 0.9.10): fixes, additions, and anything that only adds keys or object kinds to existing formats.
- **MINOR** (0.9 → 0.10): a breaking change to a contract in `docs/CONTRACTS.md` (the listed public headers, `GameInstance` `kApiVersion`, file formats), or a finished stage 5 platform. Also bumps `ENGINE_VERSION` in MealKit-Docs.
- **Contracts stay stable by default**: a change prefers additions; a breaking one needs a `docs/DECISIONS.md` row first, an `upgrade_project.ps1` migration, and a CHANGELOG note on what a game must change.
- Simulation results are guaranteed only within one simulation version (unchanged from `docs/DECISIONS.md` 2026-11-03).
- **From 1.0** (not released): MINOR only adds, and a breaking change waits for 2.0, so the MINOR line above is about 0.x (`docs/CONTRACTS.md` "Which versions keep it").

### 1.0 checklist

Written 2027-01-01 against engine 0.9.110. The level aimed at is Godot or Unity for anime-style multiplayer games of niche size or smaller (the user, 2027-01-01); Unreal's level comes later and does not hold up 1.0. Here are the lines an agent can do and check; the lines that need the user are in `docs/ROADMAP_HUMAN.md` "1.0 checklist". 1.0 needs every line of both. **Platforms** (chosen by the user, 2027-01-01): 1.0 calls the editor and games on Windows and Linux finished; macOS, browser, Android and iOS ship labeled experimental, and their faults don't hold 1.0 up. Unlike the rest of this document, a finished line here is ticked (with the version or test that shows it) and stays until 1.0 is out. Tick a line only after running what it says, not because the code is written.

**Multiplayer**
- [x] M1. Three players run both samples with the same per-tick hashes; in the sandbox a late join and a leaving host keep the match going, and a forced desync is caught (`tools/check.ps1`, full round on 0.9.96).
- [x] M2. Four players play for 3 hours: no desync, no crash, and no process uses over 10% more memory at the end than after the first 10 minutes (`tools/soak_test.ps1 -Minutes 180 -Players 4`, coop, 324,000 ticks with bots and without windows, Linux, 2027-01-01: the same final hash, under 1% more memory). Not covered: graphics memory and sound of a three hour match in a window.
- [x] M3. A check plays both samples with three players at 150 ms round trip, 30 ms jitter and 2% loss, and passes (`tools/check.ps1` "Bad network sandbox" and "Bad network coop", also in CI's Linux front end job; `mp_test.ps1 -ClientLink`; Linux, headless, 2027-01-01).
- [ ] M4. Two players in different homes join with a room code or an invite and change no router setting, in a released build of a new project. Now: the user's match with a friend over the internet went through Radmin VPN, a virtual network, so it doesn't count here. By room code through the relay (`tools/relay.py`), a whole match plays between two simulated homes behind routers, also with 5% packet loss (`tools/nat_test.sh`, Linux, 2027-01-02); someone has to host it. **The user chose Epic Online Services** (2027-01-02). A new project with the SDK and `credentials.txt` in its own `third_party/eos` builds with it, and a whole match by room code plays against a stand-in for the SDK (Linux); on Windows a game of engine 0.9.125 logs in to Epic's real service and opens a room with a code (2027-01-02), but nobody has joined from a second PC. Steam stays possible and has never run with real accounts. **Left**: the match between two homes (the user's line U3).

**Making a game**
- [x] G1. The fifteen items of "Anime-style multiplayer games" (engine 0.9.108; pictures checked with a software graphics driver only, and particle effects at attach points are marked in MkRender's preview, not played).
- [x] G2. A small 3D level with terrain, props, lights, an animated character, a cutscene and a navigation mesh is made with MkRender and Blender, without editing text (`samples/level`, picture test `mkrender_level_picture`).
- [x] G3. Saving the state on every tick during editor Play is a setting, off unless turned on. (**Record for rewind** in the play options and the clock button during play, engine 0.9.111 and newer; `mealkit_tests` `game.simulation_shadow_and_rewind` keeps nothing with the default options and reaches back only to the tick it was turned on at, Linux, 2027-01-02. The editor's saved default `playRewind` is off; the buttons were not clicked in this check. Multiplayer matches still keep 3 snapshots for desync dumps.)
- [ ] G4. One tutorial goes from an empty project to a finished anime co-op game, in English and Korean; an agent that follows only its text, with a published release, reaches the end. Now: the manual and six cookbook recipes teach separate pieces.
- [x] G5. Each of the six tools has its own manual page that its Help opens (MkRender `scene_editor`, MkUI `mkui`, MkFx `effects`, MkAudio `mkaudio`, MkManager `manager`, MkQA `qa`; Shift+F1 pressed in each tool on Linux and the pages built, 2027-01-01, with MkUI 0.45.4, MkAudio 0.31.1, MkManager 0.18.3, MkQA 0.19.1, MkFx 0.19.0, and MkRender from a build of that day; the new pages are online once MealKit-Docs is published, and no release has these versions yet).
- [ ] G6. The tools, the New Project templates, the samples' menus, the manual and the website read in Japanese, Simplified and Traditional Chinese, Spanish, French, German and Brazilian Portuguese besides English and Korean, and a check finds no missing text. Now (2027-01-02, machine translated): the editor and the six tools, the New Project names and field labels, and the samples' screens have every text in all nine languages (`tools/translation_status.ps1 -Check` with the samples synced and the tool repositories beside the engine; not yet in a release, and the sample repositories' new lines reach `samples.lock` with their next tags). **Left**: the manual (9 of 79 pages in the seven languages, MealKit-Docs `tools/build.py status`), the website (the nine-language one waits on a branch for the user's yes), and the rules template's own screen text, which `assets/rules/main.luau` writes in English only, Korean included.
- [x] G7. MkFx: width and height of a sprite apart and a mesh particle's orientation; sphere, box and plane colliders that can kill a particle; editing several emitters at once. (MkFx 0.19.0, MkRender 0.70.2, module feedback 0.9.1: `mkfx_tests` `heights`, `meshTurns`, `colliders`; several emitters tried by hand in the window on Linux with a software graphics driver; not yet in a release, and no reference sample uses them.)
- [x] G8. MkAudio: a game value moves a bus (volume, effect, send) or a snapshot's intensity without C++ (MkAudio 0.31.0 `testValueMix` and the engine test `feedback/global_param` read the mixed level, Linux; no sample uses it yet).
- [x] G9. MkQA: a frame hitch of a performance run shows which system took the time (MkQA 0.19.0, module game 0.2.115; checked on Linux with a software graphics driver: a registered system made slow in the coop sample was named by `--run-tests`, the window and the HTML report).
- [x] G10. Gamepad rumble is built (checking it with a pad is U2). Checked on Linux with a fake device; the Windows jobs of CI build it since engine 0.9.117 (2027-01-02).
- [ ] G11. Every point of the feedback from the user's programmer friends (U5) is fixed, planned after 1.0 or answered.

**Quality**
- [ ] Q1. The commit to be released is green on Linux, Windows and macOS in every repository, and `tools/check.ps1` in full has no failure. Now: engine 0.9.110 is green; MkFx 0.18.0 fails its window picture test `mkfx_window_dark` on macOS.
- [ ] Q2. No known fault that crashes, loses work, desyncs or stops a new user's first hour. Known now: nobody has loaded a character made in VRoid Studio.
- [x] Q3. A test takes a project made with the release everyone has (0.9.72) and one made with the newest preview, upgrades each with `upgrade_project.ps1`, builds it and plays its replays (`tools/upgrade_test.ps1`, `check.ps1 -Only upgrade`; 0.9.72 and 0.9.115 to engine 0.9.117, `arena` and `empty` templates, Linux, 2027-01-02: the recordings from before the upgrade replayed with the same hashes. Not run on Windows, and the projects had no code of their own).
- [ ] Q4. `docs/CONTRACTS.md` says what 1.x versions keep compatible, and the manual and reference match the released version. Now: `docs/CONTRACTS.md` has the 1.x rules (2027-01-02, agreed by the user the same day), and the manual and reference were compared with main at 0.9.118. The released version is older than main, so "match the released version" can only be checked against the release that becomes 1.0, with its docs branch `1.0`.
- [x] Q5. Every tool ships the licenses of what it links, generated the way the engine's are (MkRender 0.70.3, MkUI 0.45.5, MkFx 0.19.1, MkAudio 0.31.2, MkManager 0.18.4, MkQA 0.19.2: the `<tool>_notices` tests pass and each Linux package holds `THIRD_PARTY_NOTICES.txt`, 2027-01-02; Windows packages not built, no release has these versions yet).

**Release and promotion**
- [x] R1. Previews and monthly releases run on a schedule with Linux, Windows and macOS as the gate ("Versions").
- [x] R2. The release signing key has a backup outside GitHub (the user, 2027-01-01).
- [x] R3. No software trademark "MealKit" was found (the user's search, 2027-01-01). A common word is harder to register later; this does not block 1.0.
- [ ] R4. The website shows 1.0: home, learn and download pages in the languages of G6, with pictures taken from 1.0, and it, the README and the manual label macOS, browser, Android and iOS experimental. Now: published 2027-01-02 in nine languages (all but English and Korean machine made) with new pictures and the experimental labels; not showing 1.0, which does not exist yet.
- [ ] R5. The tutorial's game is a download for Windows and Linux that two players can play together.
- [ ] R6. Drafts for the user to approve: release announcement, release notes, feature list, and the script and shot list of a 60 to 90 second video.

**Fixes only (the last stretch).** When M, G1 to G10 and R4 to R6 are ticked, no new feature goes into the engine or the tools: only fixes, tests, documents, translations and promotional materials (gameplay modules in their own repositories may go on). The 1.0 candidate is then the preview of a 1st of the month; if two weeks pass with no serious fault and every other line is ticked, the user is asked for the yes.

**Not needed for 1.0** (say so if one should be): lightmap baking, server-authoritative netcode and rollback, a lobby browser and quick match, visual scripting, a sound synthesizer beyond today's generators, consoles, iOS, and everything "Unreal level" in MkRender's roadmap.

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

### [ ] First hour leftovers (found 2026-12-29 by using the 0.9.74 preview as a new user; the fixes are in the changelog "The first hour with an installed engine")

- **Built libraries, what is left** (they ship since the changelog entry "Built engine libraries in the package"): Windows is untried (the release workflow makes them there, MSVC); a project without some engine module, or with Steam or EOS, still compiles the engine; Debug, Profile, browser and Android builds do too.
- The line "Saved tables/..." pushes the table down when it appears; the status corner says the same.

### [ ] External library review follow-ups (reviewed 2026-10-29)
- **SDL source in the tool repos**: the full SDL3 source (33 MB) lives in each: see whether only what the build needs can be kept.
- **Line endings**: pin `third_party/` with `.gitattributes` in the tool repos so diffs are clean when bumping versions (the ImGui backends differ only in LF/CRLF).
- **New version/CVE check tool**: a script (`tools\check_third_party.ps1`, run by hand since it needs the network) that queries upstream tags and OSV vulnerabilities from each `mealkit.txt` `source`/`version`.
- **Standing rule**: stb_image stays on `STBI_ONLY_PNG/JPEG/HDR` (`modules/ui/src/mealkit/ui/StbImpl.cpp`); when adding a format, check that format's CVEs first.

### [ ] Local multiplayer on one PC, leftovers (split screen and shared camera are built: `docs/CHANGELOG.md` "Several players on one PC")
- When a game asks: two players on one keyboard; key bindings and look settings per player; a player joining this PC in the middle of a match (they are taken in the lobby now); the editor starting a match with several players on this PC (now chosen in the lobby, or `--local-players`).
- `game::addEffects` thins effects out by the distance to the first view only, and debug lines are drawn in the first view only. The `camrig` module reads the mouse from the window: a gamepad per player is code in the sample (`GameCamera::controlPad`).

### [ ] Optimization candidates (proposed 2026-10-29) — wait for a measured bottleneck
#1~#4, #7 and #9 are done (#7 with `render::SceneDraw`, 2026-12-31: what the processor does in a frame was measured without a graphics card, changelog "Faster frames"), #8 (PGO) was measured with no gain and moved to the deferred table (where it stays: `docs/DECISIONS.md` 2026-12-25). The rest is done only when a measurement shows the cost it removes (`--benchmark` before and after); one that saves nothing is dropped and moved to the deferred table. On `coop --benchmark 15` (2026-11-02) the frame was 2.29 ms, GPU-bound at 2.26 of 8 ms, shadow pass 0.53 of 1.50 ms, so #5 keeps waiting.

| # | Technique | Where | What it saves | Cost / risk |
|---|---|---|---|---|
| 5 | **Static shadow layer** (the whole-atlas skip is built: `docs/CHANGELOG.md` "Shadow cache") | `Renderer::drawShadows` | Static scene objects drawn into the cascade once and copied each frame while the sun and cascade box don't move; only moving bodies drawn on top, so one moving body no longer redraws the whole atlas | Needs an instance static flag and a GPU depth copy (none in the RHI yet) or a second depth target per cascade. Gain only with many static objects (terrain, scatter) |
| 6 | **Variable rate shading (tier 1)** | RHI + `Renderer` | Per-draw coarse shading (2×2) for the sky, distant LODs and fog-covered objects (DX12 `RSSetShadingRate`, Vulkan `VK_KHR_fragment_shading_rate`) | Toggleable, off where the device lacks it. Golden images with a tolerance. Last |
| 10 | **Merging static meshes in the cook** (FuseTag proposal P10) | `--cook` | Fewer draws: static `decoration` with the same material merged per cell (about 32 m); FuseTag was limited by draws and pixels, not triangles (209-239 draws, 8 ms on an integrated GPU, 2026-12-10) | Coarser culling, bigger pack; editing keeps the originals |

None touches `sim/`.

---

### [ ] Network trust leftovers (found 2026-12-31 while fuzzing the network code; what is fixed: changelog "Damaged multiplayer data" and "places in a room can't be taken")

- A host is trusted: a forged join snapshot with a matching checksum reaches Jolt's readers, which don't check what they read.

## Module composition: designers compose games without code (decided 2026-12-03)

Design: workspace `notes/MODULE_COMPOSITION_PROPOSAL_2026-12-03.md`; decisions in `docs/DECISIONS.md` 2026-12-03 and 2026-12-06; how it works in `docs/MODULES.md` "Composition". Stages 1~5, the feedback loop and the smaller parts are built (`docs/CHANGELOG.md` "Module composition …"; `docs/CHANGELOG.md` "Module composition: games without writing code"). Left:

1. FuseTag, the user's own game outside these repositories, still calls `advanceMatch` itself. The sample `coop` shows the change: `matchflow` in its `game.compose`.
2. A person tries the code-free tasks (`docs/ROADMAP_HUMAN.md`).

---

## Tool suite (runs separately from the stages)

MealKit is a suite with the engine + general-purpose editor at the center, where small tools for workflows that differ per role are built as **separate repos** and tied together by editor shortcuts (`docs/DECISIONS.md` 2026-10-26). All free, code is MIT. Jobs that already have good free external tools stay external tool + engine plugin. Tools are split off one at a time; when to start is the user's call. Done so far (separate repos in `<workspace>/tools`): the contract between tools (MealKit-Contract), the shared kit MkKit, MkManager, MkAudio (runtime + authoring tool), MkQA, MkUI (runtime + Designer), MkRender (scene editing and the render backends), MkFx (particle effect editor) and MealKit-MCP (a Node MCP server).

| Tool (working name) | Role | Now | Direction |
|---|---|---|---|
| Level editing | Level designers | MkRender scene editing | Deeply tied to scenes, Reflect and the content hash, so it shares the engine core. Boundaries are decided when splitting |
| Data management | Designers | editor [Data] window | For the same reason, boundaries are decided when splitting |
| Code work | Programmers | VS Code, Visual Studio | No own IDE. External IDE integration is done (CHANGELOG "External IDE integration") |

Items, in suggested order:
- [ ] **Opt-in rendering features** (`docs/DECISIONS.md` 2026-11-04, one at a time, each with its cost measured with `--benchmark` on the reference PC and shown to the developer; view-side; additions only). Shared first piece: project settings for each feature and the player quality presets with a per-game lock are built (`docs/CHANGELOG.md` "Quality presets"; left there: the editor warning when the enabled features exceed the project GPU budgets already exists for the budget sum, a preset preview in the editor, per-feature preset tables a game can override); still to do: an editor warning when the enabled features exceed the project GPU budgets. Order: (1) glTF occlusion texture applied to ambient light only, UI blur, screen-space outlines → (2) post passes that don't run when off: SMAA, EASU upscaling, depth of field, motion blur → (3) Forward+ and SSAO → (4) real-time GI, technique chosen when started. Deferred rendering only when a game shows a need Forward+ can't meet. Project surface shaders are built (`docs/CHANGELOG.md` "Project surface shaders, first part" and the entries above it).
- [ ] **Real-time co-edit** (built 2026-12-15 to 2026-12-16, recorded 2026-12-19 from the code; `docs/CHANGELOG.md` "Real-time co-edit", `docs/DECISIONS.md` 2026-12-19; design `notes/archive/REALTIME_COEDIT_DESIGN_2026-12-15.md` and `notes/archive/COEDIT_TABLES_SCOPE_2026-12-16.md`; no MkRender window or editor is needed for the unit tests). Several MkRender windows edit one scene through an ordering server, and several MkEditors edit table and tuning files the same way. Parts:
  - [x] Stage 0: edit API (`SceneEdit`), every scene change is a co-edit op, op based undo, `--check-edits` (MkRender `tool/SceneEdit.cpp`, test `mkrender_sceneedit_test`).
  - [x] Stage 1: op format and rules (`mkcontract/Coedit.h`), ordering server (`CoeditSession.h`), TCP transport (`CoeditNet.h`), MkRender host and join (`--coedit-host`, `--coedit-join`, File menu "Host co-edit..." / "Join co-edit...", `tool/CoeditLink.*`, `tool/CoeditApp.cpp`).
  - [x] Stage 2: reconnect with the missed ops, room token, LAN listening (`--coedit-lan`), `move` and prefab placement in a session.
  - [x] Stage 3: other editors' selections, `elem` ops (tile cells, path points), brush strokes as `asset` ops (terrain, splat, scatter), the server without an editor (`mkcoedit_server`).
  - [x] Tables and tuning (Contract v0.12.0 `table` op and `TableDoc`; module-data `TableCoedit.h`; the editor's `TableCoeditHub.h`, Edit > Table Co-edit, `TuningPanel`).
  - [ ] Stage 4: host migration (nothing in the code), play beyond a LAN address (no relay).
  - [ ] Table co-edit leftovers: a hub test inside `mealkit_tests` (the hub was only tested by a throw-away program), showing other editors' rows (tables have no presence), CSV import as one `r` op (now it goes as cell and row ops).
  - [ ] The end-to-end scripts `tools/MkRender/tests/coedit_e2e*.py` are run by hand; they are not in CTest or CI. Checks that need a person (two editor windows side by side, Windows and macOS builds, engine CI) are not recorded in `docs/ROADMAP_HUMAN.md` yet.
- [ ] **UI 3 leftovers**: `--ui-check` (box differences against Penpot) exists in the engine editor's command line only; move it to MkUI when Penpot screens are checked without the engine.
- [ ] **UI features** (one at a time as games need them, each with its cost measured against the default preset's budget): reading the notch and system bars from the device for `System::setSafeArea`, UI cost numbers (quads, layout ms) in the benchmark budget, right-to-left and complex-script shaping.
- [ ] **Audio features**, what is left (A0 to A11 are built and tested, see `docs/CHANGELOG.md`):
  - [ ] **By ear**: the "Listen to" lines in `docs/ROADMAP_HUMAN.md`, also headphones (Steam Audio) on an Android phone and in a browser.
  - [x] **Against FMOD Studio and Wwise** (2026-12-31; event actions, VCA faders, six effects, smooth random, events inside events and game-supplied sounds; see the changelog). A new comparison is needed to pick what comes next.
- [ ] **Suite tools at commercial level** (proposed 2026-12-25 from a read of each tool's code against what commercial tools of its kind offer; **only the lines marked "decided" are decided**: pick the others before work starts). MkAudio has its own list ("Audio features" above). MkRender's list (RD5-RD13 left) is in `tools/MkRender/docs/ROADMAP.md` section 6. "Row first" marks an item whose scope needs a `docs/DECISIONS.md` row decided with the user; "engine" marks lines that also need a change in the engine or a module.
  - **For every line**: a headless library and CLI first, then the UI (`docs/DECISIONS.md` 2026-12-19); older files are read and give the same result; a feature that is off costs nothing; a test covers it, a golden picture where it draws; graphics on DX12 and Vulkan together; new tool text has its Korean; `--check` knows its mistakes; the README and the manual describe it. Judging by eye goes to `docs/ROADMAP_HUMAN.md`.
  - **Suggested order**: MkUI → Manager, Contract and MCP → the rest.
  - **Left out because it is decided** (`docs/DECISIONS.md`): a general sequencer, visual scripting, binary plugins, asset GUIDs, crash report libraries and a collection server, the deferred co-edit steps (host migration, internet relay).
- [ ] **MkQA features** (the Backtrace / TestRail / Gauntlet list).
  - [x] **QA6. Performance tests**: budgets for frame time, tick time, memory and load time on top of `--benchmark`, a chart over builds, a failure on a regression.
  - [x] **QA7. Picture tests**: a game's own shots against approved ones with a difference view and tolerance (together with T10).
  - [x] **QA8. Desyncs**: desync dumps in the list, the first tick and field that differ (`tools/desync_diff.ps1`), the replay opened at a chosen tick.
  - [x] **QA10. Daily use** (MkQA 0.16.0): build before testing, find the commit that broke a test, mute known failures, crash health by version, shards and notifications for CI.
  - [x] **QA11. Deeper tools** (MkQA 0.17.0, module game 0.2.94): search the engine's commits for a breaking change, code coverage of a test run, every frame of a performance run with its hitches.
  - [ ] **QA9. Wider runs**: sanitizer builds, saves of older versions, strings and overflowing text of every language, Android and Steam Deck over the network (devices: `docs/ROADMAP_HUMAN.md`).
- [ ] **MkUI features** (the UMG / NoesisGUI / Coherent list; the runtime and the Designer already cover most of it; adds to "UI features" above).
  - [ ] **MUI1 leftovers**: shaders on nodes (T14) and a 3D model drawn by the renderer into a screen (a render target bound beside the atlas, without a copy through the CPU; with the graphics work, `docs/DECISIONS.md` 2026-12-28 "Screen drawing"), `.fx` particles of MkFx inside a screen. Video, portraits and minimaps come as pictures the game gives (`src live:<name>`), confetti and sparkles as the screen's own `particles`.
  - [x] **MUI8. Text shaping** (= #18): Indic and Thai scripts through HarfBuzz, opt-in (`MKUI_HARFBUZZ`). Thai wraps between clusters; wrapping between words needs a dictionary.
- [ ] **MkFx features** (the Niagara / Unity Particle System / PopcornFX list; templates, built-in pictures, resize/retime, baking and the emitter's offset, arc, shell, speed over life, orbit and radial speed are built, `docs/CHANGELOG.md` and `docs/changelog/`).
  - [x] **Flat particles**: lying on the ground or across a direction (shockwave rings, decal-like marks), engine 0.9.81.
  - [x] **Node graphs**: an emitter's own particle behavior without C++, live in the preview and the game (MkFx 0.20.0, MkRender 0.71.0, module feedback; `docs/changelog/2027-01-02-particle-node-graphs.md`). Left: reading pictures, the camera or other particles; a graph shared by several effects; a try on a real graphics card and DirectX 12.
  - [ ] **The new motion on the graphics card** (today such an emitter is moved by the processor).
  - [ ] Width and height of a sprite apart, more collision shapes. (Size and color by speed, the start angle and the particle count graph: MkFx 0.16.0, engine 0.9.81.)
- [ ] **MkKit features** (shared by every tool; taking MkAudio's own version of a part into the kit waits until its current work is done).
  - [ ] **KIT3, KIT4 and KIT6 leftovers** (built 2026-12-30, `docs/CHANGELOG.md` "Asset picker, themes and help in the tools"): dragging between tools for MkUI and MkQA; golden window pictures of MkRender and MkEditor (they draw with a GPU: a software Vulkan device in CI); a native Wayland window for MkEditor.
  - [ ] **KIT5 leftovers** (language files and the system's language are built, `docs/CHANGELOG.md` "Tool languages from files"; Japanese, Chinese and five Western languages since 2027-01-01, `docs/changelog/2027-01-01-more-languages.md`): Cyrillic and other scripts show what the system's fonts have, checked with the first pack that needs one; a Japanese or Chinese font chosen while a tool runs takes the language's own character forms only after a restart; the manual beyond "Getting started"; the words a screen reader adds (`mkui/Locale.cpp`) in these languages.
- [ ] **Manager features** (the Unity Hub / Epic launcher list; module browsing stays in the editor's modules panel).
  - [ ] **HUB5. Packages**: AppImage or Flatpak, macOS in the install script, a signed Windows installer (certificate: `docs/ROADMAP_HUMAN.md`).
- [ ] **Contract and MCP features**.
  - [ ] **CON1 leftovers**: a check of `view.tuning` against the game's struct (the headless game, which checks `game.tuning`, is built without view code).

---

## Anime-style multiplayer games (ordered 2027-01-01)

The user set the main audience: multiplayer games with a niche ("subculture") following or smaller, read as anime-style games. Build in this order; done items are in `docs/CHANGELOG.md` and keep their numbers here. From a reading of the code; confirm items 1 and 2 with a real VRoid-type character.

1. Done: characters load whole (up to 256 joints, every skin).
2. See-through materials on characters and lit transparency (eyelashes, brows, blush, veils).
3. Done: animation files shared between characters with the same skeleton.
4. Done: VRM avatars (0.x and 1.0) load like `.glb`; unlit materials, second UVs and texture transforms. Their MToon materials are drawn with items 5 and 6; what was left out is in the changelog.
5. Done: toon look per material: shade color, ramp, shadow threshold, receiving shadows.
6. Done: outlines: screen-constant width, width mask, smoothed normals.
7. Done: spring bones for hair, tails and skirts, with sphere and capsule colliders, from VRM or the `.import` file.
8. Done: animation layers (upper-body mask and additive).
9. Done: clips of an animation file are fitted to another skeleton when the model is loaded: bones are recognized by the VRM's list or by common names (Blender/Rigify, Mixamo, Unreal, VRoid, 3ds Max, MMD), `bone` lines in the `.import` file correct them, and MkRender's Animation window shows what was matched (docs/changelog/2027-01-01-retargeting.md).
10. Done: toon look and outline in MkRender's material instances.
11. Done: face shadow picture, matcap, rim light and hair highlight, also on one material of a model alone: `material` lines in the `.import` file, set in MkRender's inspector (docs/changelog/2027-01-01-single-materials.md).
12. Done: editor Play with simulated lag, jitter and loss.
13. Done: dialogue with portraits, expressions, backlog and skip (module `dialogue` 0.7.0).
14. Done: effects and weapon trails at attach points: `effect` and `trail` lines in the `.import` file, switched by animation events, edited and previewed in MkRender's Animation window (docs/changelog/2027-01-01-effects-at-attach-points.md). Open: particle effects are only marked there, not played.
15. Done: a graph view of animation state machines with live parameters, in MkRender (docs/changelog/2027-01-01-animation-graph.md).

## Editor usability (proposed 2026-11-04, 2026-11-09 and 2026-11-25, not scheduled)

Pick items before work starts, and put open design questions in `docs/DECISIONS.md` first. Editor-only, doesn't change the shipping exe, and adds no authoring tools inside the editor (criterion ④). Scene tree, inspector, viewport, gizmo and select-by-kind items belong to MkRender (`../tools/MkRender/docs/ROADMAP.md` 4); game UI items belong to MkUI Designer. Numbers are those of the 2026-11-04 list; done items are in `docs/CHANGELOG.md`.

- **Tables** (`module-data`, `TablesPanel.cpp`; `.table` stays the source, Excel or Google Sheets only for editing): watch the remembered CSV for changes, so a save in the spreadsheet offers the reimport by itself (Reimport, the preview and the Excel trap checks are done, `docs/CHANGELOG.md` "Tables: Reimport"). No formulas in the engine.
- **[Debug] split into windows** (decided 2026-11-25; [Console], [Profiler] and [Simulation State] are already dockable windows and the [Window] menu is grouped): a "Debug" layout preset that docks them as tabs, the "Build" preset putting [Build Profiles] + [Build Output] large (the profiles window floats now), and saved `layout.ini` window names moving to the new names on load if any name changed. Select by condition is deferred.
- **Play timeline** (33): a mark for the tick where a rewind replay differs from the recording (`SimDebug::replayError` is only text, so `Timeline` needs a tick field and `kApiVersion` goes up) and simulation event ticks (solo play only, decided 2026-11-24).
- **Smaller ideas** (from `notes/archive/EDITOR_UX_PROPOSALS_2026-11-25.md`; not found in the code by name on 2026-12-25): recent commands and settings pages in the command palette, a mark on shortcuts that collide, three first-step cards in a new project, a tint while playing, a click on a log line's tick that takes the replay there.

## Technical artist proposals (proposed 2026-11-04, not scheduled)

Aimed at a technical artist (TA) who owns a game's look: writing shaders, checking their cost and keeping the look from breaking. **Nothing here is decided yet**: pick items before work starts, and put open design questions in `docs/DECISIONS.md` first. Sizes are estimates. ★ marks the highest-value items.

**What a TA has today**: style presets, Blender material features, [Look Dev], view modes, GPU capture, `--benchmark`, post values with LUT grading, project surface shaders (`assets/shaders/<name>.surface.hlsl`, with parameters, textures, a vertex offset, errors in Problems and budgets) and the material graph in MkRender (`docs/CHANGELOG.md`, 2026-12-21).

**Principle**: shaders are text edited in an external editor or generated from a MkRender material graph, and looks are checked and tuned in MkEditor.

**Notes**: all are editor or tool work or debug-only shader paths, view-side.
### Checking a look (no project shaders needed)
- [x] T3. **Look Dev references and comparison**, in MkRender (`docs/changelog/2026-12-31-visual-feedback.md`).

### Keeping a look under control
- [x] T10. **Project look tests** (M). `--render-golden` for a game project's own shots (`tests/golden/`, `shots.txt`, an update button in [Debug] > [Tests]) on both backends. Works with style presets alone.

### Later, when a game asks
- T12. Project post effects: one full-screen function in the same form as surface functions, an opt-in pass with no cost when off.
- T13. Shaders in source modules, so a look can be shared between projects.
- T14. Project shaders for `.ui` nodes (those for particles are built, `docs/CHANGELOG.md` "Effects of the MkFx list").

Open: how many surface shader pipelines are acceptable (each shader multiplies the lighting model, skinned, shadow and outline pipelines), and surface files must go through the same stage 5 shader conversion as engine shaders.

## Platform and tool leftovers (found 2026-12-16 by searching the code for stubs, not scheduled)

Stand-ins that were written down only in code comments. None blocks the current game (FuseTag on Windows and Linux); each matters when its platform is shipped. Everything here is code an agent can write, but the macOS and Android parts cannot be built or run on the Linux machine (checks go to `docs/ROADMAP_HUMAN.md`).

- [ ] **macOS file dialogs** (`platform/macos/FileDialog.cpp`): every dialog returns "cancelled". `NSOpenPanel` / `NSSavePanel` (an `.mm` file, ARC) is needed before the macOS editor (stage 5).
- [ ] **macOS text input without IME composition** (`platform/macos/Window.mm`): Korean text arrives only once composed, so the composing syllable isn't shown. Needs `NSTextInputClient` on the view.
- [ ] **macOS and Android have no ImGui platform layer** (`cmake/MealKit.cmake`: "no ImGui platform layer yet"): no debug UI. Android also has no online backend and no live connection; macOS no online backend and no editor.
- [ ] **WebGPU on Windows and macOS**: the surface exists only for X11, Emscripten and the iOS Simulator (`WgpuDevice.cpp`: "WebGPU surfaces aren't implemented on this OS yet"; `MealKit.cmake` stops with `FATAL_ERROR`). WebGPU also has no depth read (`depthTextureIndex` is 0), so soft particles (`kParticleSoftShift`) don't fade there.
- [ ] **iOS, what is left after the first version** (`docs/changelog/2027-01-01-ios.md`; the user asked for iOS on 2027-01-01, the Simulator first; it doesn't hold up 1.0). In this order:
  1. ASTC textures in the pack: a GPU without BC decodes them to RGBA8 at load, which takes 4 to 8 times the memory.
  2. An app for the store: an asset catalog with the icons, a privacy manifest, `.ipa` packing. Signing needs the user's Apple account (`docs/ROADMAP_HUMAN.md`).
  3. A player who leaves the app: iOS stops an app in the background, loading included, and a host who leaves stops the match for everyone. That is G18 below ("Mobile suspend and resume in a match").
  4. No online backend and no debug UI, like Android.
  5. The hints of the samples' HUDs name keys and the mouse ("F8", "left click") on a phone too, and a prompt shows the gamepad's button picture.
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
| 11 | **Real-time GI** | Technique chosen 2026-12-19: a rasterized probe volume (a prototype is built, `docs/CHANGELOG.md` "Probe volume GI"; DDGI needs ray tracing, #13, and voxel GI was the heavier alternative). Done in MkRender 0.73.0 (`docs/changelog/2027-01-02-dynamic-gi.md`): a grid that follows the camera, its own sun shadows, relighting without drawing the scene again, walls between probe and surface. Left: its cost on a real graphics card, the DX12 hand check, characters that throw light, reflections of the bounced light, the editor box gizmo, baked probes as the default path. Default stays baked SH and probes | #9, #13 for ray-traced probes | L |
| 12 | **Mesh shaders** | Meshlet path for static meshes (meshoptimizer is already vendored), DX12 mesh shaders and `VK_EXT_mesh_shader`; off on devices without them | #10 | L |
| 13 | **Ray tracing** | RHI acceleration structures (DXR, `VK_KHR_ray_query`); first user is probe tracing for #11, then shadows and reflections; off without hardware | RHI work, a DXR GPU | L |

### Tier 4: gameplay, animation, UI and audio
| # | Item | Proposed approach | Needs | Size |
|---|---|---|---|---|
| 18 | **Text shaping** | HarfBuzz (MIT) plus a bidi pass as an opt-in module for projects whose languages need it (Arabic, Thai, Hindi); off for Korean, English, Japanese | MkUI font path check | M–L |
| 20 | **MkAnim** | A separate repo: 2D skeletal runtime plus a DragonBones-compatible subset importer; view only | a 2D game that needs it | M–L |

### Tier 5: network, online and content delivery
| # | Item | Proposed approach | Needs | Size |
|---|---|---|---|---|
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
| 31 | **Scripting, the rest** | The view-side part is built (CHANGELOG "Scripting"; mods reach players through the Steam Workshop, CHANGELOG "Steam Workshop for mods"). Left: scripts reading more of the view (a generic way to bind UI values to `script::Runtime::values`; coop does it by hand through one HUD field), sound and camera hooks, a script SDK for languages other than C, for rules in Luau (built, `docs/RULES.md`): completion and type checking in the editor, a debugger, paths on the navigation mesh, menus and screens from rules, Windows/Android/macOS builds of `third_party/wamr` checked, no browser build (no WAMR platform layer for Emscripten) | #23 for mods | L |
| 32 | **Fixed-point gameplay math** | A `Fixed` type in `core/DetMath.h` and a SimCheck rule that lets a project require it in its gameplay code. Jolt stays float. Compare on every CI platform | cross-platform runs (`docs/ROADMAP_HUMAN.md`) | M |

## Gaps against common engine features (proposed 2026-11-25, not scheduled)

From a review of terms in other teams' engine talks (Unreal, Unity, own engines) against MealKit. **Nothing here is decided yet**; pick items before work starts. Everything stays opt-in and keeps the two fixed rules, ECS and determinism (`docs/DECISIONS.md` 2026-11-25). Already present or deliberately left out (OpenGL/DX11, deferred rendering, general ECS, particle editor, own DB/backend) aren't repeated here.

**Suggested order**: G18 before the first mobile or shipped game; G9 when a game asks; G6 only after the genre question is answered.

Re-reviewed 2026-11-25 against a second term list (Unreal 5, Unity 6, GAS, Niagara, MetaHuman, froxel fog, mesh shaders, IOCP, FlatBuffers, StateTree, ONNX, MCP and so on). Most of it was already present or decided: the gameplay ability pieces (`cooldown`, `health`, the combat set), gameplay tags (G8, done as the `tags` source module: hierarchical names with parent matching, `docs/CHANGELOG.md` "Combat framework"), IK, root motion and motion warping, ragdoll, terrain, PCG (`procgen`), `ai` (utility + states; behavior trees only as data if a game finds it too flat), RenderDoc/PIX/Tracy, glTF with FBX through Blender (G5), `--gym` (G7, ONNX left out on purpose), compute (G1), post and outline passes, froxel fog, mesh shaders and ray tracing (later opt-ins under "Visual feedback proposals"), and `--query` / MCP-style asking (A6, `docs/ROADMAP_HUMAN.md`). Left out by design: IOCP for the UDP lockstep path (no MMO server; a TCP server on IOCP is proposed separately, `docs/IOCP_SERVER_DESIGN.md`, `docs/DECISIONS.md` 2026-12-02), FlatBuffers (input-only packets of 8 bytes per player), a DB/cache/message queue backend, StateTree-style graphs, a MetaHuman-class character creator, Substance and modeling tools (criterion ④). What is genuinely missing:

- [ ] G9. **Fracture and destruction, what is left** (S, when a game asks). Built: CHANGELOG "Things that break, mouths that follow the voice, diving", `docs/DECISIONS.md` 2026-12-29. Left: a model that loses only the part that was hit, and paths through what is broken (the navigation grid and mesh keep the unbroken object as an obstacle).

Re-reviewed 2026-12-07 for features common in Unity and Unreal that appear nowhere in this roadmap or in `docs/DECISIONS.md`. Each needs a DECISIONS row decided with the user before code starts. Looked at and left out: level streaming / World Partition (every lockstep peer holds the full simulation state; view-side streaming is planned #22), visual scripting and a general sequencer (decided not to build, "Roles and tools review"; MkRender has a cutscene timeline since 2027-01-02). Occlusion culling is part of planned #10 (Hi-Z, gated).

- [ ] G12. **Vehicles, what is left** (M). Tracks (tanks): each side driven at its own speed. The rest of the source module `vehicle` is written (cars, motorbikes, the composed system `vehicle` for events and boosts: `docs/CHANGELOG.md` "Quests from dialogue, lifts and motorbikes"). Wait for a game that wants a tank.
- [ ] G13. **Water and buoyancy** (M). Built: CHANGELOG "Water material", "Water volumes, buoyancy and swimming", "Water refraction, ripples and the view from below" and "Currents, planar reflection, caustics, wet surfaces, underwater sound"; diving and floating ragdolls in "Things that break, mouths that follow the voice, diving"; left: the DX12 check.
- [ ] G16. **Cloth, what is left** (S). View-side cloth is built (CHANGELOG "Faces, cloth and photo mode", `docs/DECISIONS.md` 2026-12-29). Left, when a game asks: cloth against the level and other characters (now only its own body and the floor height the game gives), cloth against itself, wind from the scene.

Re-reviewed 2026-12-07 for needs that appear nowhere in these documents (a keyword search of ROADMAP, ROADMAP_HUMAN, DECISIONS, CHANGELOG and CODING_MODEL, not a code audit: check the code before starting). Each needs a DECISIONS row decided with the user before code starts.

- [ ] G18. **Mobile suspend and resume in a match** (M). A phone call or app switch stops one peer, and lockstep stops the whole match. Open: pause the match for everyone with a timeout, or drop the peer to an empty slot and let it rejoin through late join (`net` reconnect path); what the host does when it is the one suspended (host migration). No `APP_CMD_PAUSE`/`APP_CMD_STOP` handling was found in `platform/android/`.
- [ ] G19. **Mobile frame cap, heat and battery** (S–M). A project setting and player setting for 30/60 fps on phones, a lower cap on low battery or when the device reports thermal throttling (Android thermal API), shown in the benchmark. Ties into the Android budget table (`docs/ROADMAP_HUMAN.md` "Android on a device"). View side only.
- [ ] G20. **Morph targets, what is left** (S). Shape keys are built (CHANGELOG "Faces, cloth and photo mode", `docs/DECISIONS.md` 2026-12-29). Mouth shapes from a voice line, talking faces in dialogue and weights in Look Dev too (CHANGELOG "Things that break, mouths that follow the voice, diving"). Left: trying the lips with recorded voices in a game (no sample has any), blending on the GPU when a game has more moving vertices than the budget.
- [ ] G21. **HDR display output, what is left** (S). Built for DirectX 12 and Vulkan (changelog "Spoken menus, a safer chat, HDR screens"). Left: a look on a real HDR screen (`docs/ROADMAP_HUMAN.md`), then a calibration picture in the settings when the numbers alone are not enough; macOS (EDR) and browsers.
- [ ] G22. **Spoken menus, what is left** (M). The system's voice reads titles, focus, values and news (changelog "Spoken menus, a safer chat, HDR screens"). Left, when a store or console asks: a bridge from MkUI's `accessTree` to UI Automation, NSAccessibility and TalkBack; asking for the HUD or the player list by a key.
- [ ] G23. **Chat safety, what is left** (S). Word filter, blocking and reports are built (changelog "Spoken menus, a safer chat, HDR screens"). Left: compiling and trying Epic's player reports with the SDK, a list of everyone blocked in the settings, blocks of the platform (Steam, Epic) taken over.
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

**More feedback columns** (accessibility is done: `docs/CHANGELOG.md` "Flashing lights and the photosensitivity guard". A new column that can brighten the whole screen goes through the guard, `admitFlash` in module-feedback, and is scaled by `flashScale`)
- [x] **Object glow pulse** and the **event lights view** (`docs/changelog/2026-12-31-visual-feedback.md`). Left: hit flash colors other than white (instance data size), samples that use the columns.

**Shading techniques** (each a toggle; cost is a guess for the reference PC, measured with `--benchmark` before deciding; ordered by effect per millisecond; overlaps with "Opt-in rendering features" are built there)

| # | Technique | What it gives | Rough cost | Notes |
|---|---|---|---|---|
| A | Decals (projected boxes) | Scorch marks, footprints, blob shadows; events leave traces | 0.05 ms measured | Built 2026-12-19 for feedback decals (`docs/CHANGELOG.md` "Decals"). Decals as scene objects and the [Feedback] panel preview: `docs/changelog/2026-12-31-scene-decals.md`. Left: lighting (they are unlit), the DX12 hand check (`docs/ROADMAP_HUMAN.md`) |
| C | Soft particles | Particles stop cutting lines into surfaces | ~0.1 ms | Renderer and RHI done in MkRender (`docs/CHANGELOG.md` "Soft particles in MkRender"; `.fx` `softness` was only the edge blur). Engine side built 2026-12-17 (`.fx` `softDepth`, project setting `softParticles`, `docs/CHANGELOG.md`). Left: the DX12 hand check, `--benchmark` cost on the reference PC |
| F | Animated emissive (glTF `extras`) | Glowing runes, screens, lava without keys | ~0 | Built 2026-12-19 as the `mealkit_glow` extras (`docs/CHANGELOG.md` "Animated emissive"). Left: DX12 hand check, an emissive map that scrolls, a per-instance phase |
| B | SSAO (half-res, Alchemy style) | Objects sit on the ground | 0.55 ms measured (8 samples) | Built 2026-12-19 as the `ambientOcclusion` project settings (`docs/CHANGELOG.md` "Ambient occlusion"). GTAO method built 2026-12-19 (`ambientOcclusionGtao`, CHANGELOG "GTAO"). Left: a Toon band-darkening mode, depth-aware upsampling, temporal accumulation for GTAO (needs TAA), a bent-normal / multi-bounce term, occlusion in offscreen targets, the DX12 hand check (`docs/ROADMAP_HUMAN.md`) |
| D | Screen distortion (analytic list in the uber pass) | Heat haze, shockwaves | ~0 when unused | Built 2026-12-19 (`docs/CHANGELOG.md` "Screen distortion"): `render::Distortion` rings and discs, used by the feedback `shockwave` column. Left: occlusion by objects, an editor preview, the DX12 hand check |
| E | Height fog + sun light shafts | Atmosphere, depth | height fog was already built; shafts ~0.35 ms measured while the sun is on screen | Shafts built 2026-12-19 as the `lightShafts` project settings (`docs/CHANGELOG.md` "Sun light shafts"). The upsample is depth-aware since 2026-12-19 (`docs/CHANGELOG.md` "Half resolution contact shadows"). Left: shafts through particles and fog density, the DX12 hand check (`docs/ROADMAP_HUMAN.md`) |
| G | Spot lights + cookies | Flashlights, stage lights | light table 48 instead of 32 bytes per light | Built 2026-12-19 (`docs/CHANGELOG.md` "Spot lights and cookies"). The cookie field and the cone handle came with MkRender RD4 (`docs/CHANGELOG.md` 2026-12-28). Shadows for spots and point lights: built 2026-12-19, see CHANGELOG "Spot and point light shadows" |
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
| Animation | State table, animation events, 2D blend spaces, two-bone IK, visual and simulation root motion, motion warping | — |
| Technical art | [Look Dev] [Materials] page, pixel inspector, project surface shaders, material graph | — |
| VFX | Own particle runtime, MkFx | Built (`docs/CHANGELOG.md` "Effects of the MkFx list") |
| UI/UX | MkUI Designer; Penpot optional | Nothing (Figma when designers can only use Figma) |
| Sound and music | DAW → MkAudio | "Audio features" |
| Localization | Per-language string files, font glyph check, pseudo-localization in the engine's `ui` module and the MkUI Designer | R5 |
| Build and release | D1 shared folder, Manager packages | R2 publishing, R6; D1's check on a real PC |
| Data analysis | No telemetry | R7 |
| Marketing | Photo mode (CHANGELOG "Faces, cloth and photo mode") | A free camera along a recorded path (video) |

Gameplay, engine and network programming, concept art, modeling and rigging, cinematics (Blender, plus the cutscene timeline of MkRender), QA and production need nothing from us.

- Later, when a game asks: R5 translation exchange (string files to and from a translation tool's format, missing keys, overflowing text); R6 store upload script around `steamcmd` after Export; R7 analytics module (needs a server, stays outside the engine).
- **Not to build**: scheduling, issue tracking and document tools; modeling, texture painting and composing tools; visual scripting (the module composition event → action table has no branches or loops, `docs/DECISIONS.md` 2026-12-03) and a sequencer with conditions or nested timelines (the cutscene timeline of MkRender covers the rest: `docs/DECISIONS.md` 2027-01-02).
