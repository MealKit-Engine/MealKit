# MealKit engine roadmap

**Only work that is left and that an agent can build and check without a person** (anything that needs a person, a device, an account, publishing or a decision only the user can make, including work blocked by one, is in `docs/ROADMAP_HUMAN.md`; when that is resolved, the unblocked work comes back here). A finished item is removed from this document and its details go to `docs/CHANGELOG.md`; a name quoted elsewhere as ROADMAP "…" for a finished item is found there by the same name. Reasons for decisions and the "Deferred" table are in `docs/DECISIONS.md`. When the order changes, update this document.

## Where it stands (v0.9.12, 2026-11-24)

Stages 0~4 are done (v0.4~v0.8), the contract review and the cookbook are done (v0.9.0, `docs/CONTRACTS.md`), the engine is a kernel plus 20 engine module repos (`docs/ENGINE_MODULES.md`), the game UI runtime and its Designer live in MkUI (UI 2a), the repos are public (first green public CI on Linux x64 and macOS ARM64 2026-11-03), and the editor builds and runs on Linux with Vulkan (2026-11-22). **The engine stays a 0.x beta with no planned 1.0** (`docs/DECISIONS.md` 2026-11-23 "MealKit stays 0.x beta"): work is not held back for a release, and contracts change only through the rules in "Versions".

**Next, in order** (reordered 2026-11-23; the Linux editor and editor reinforcement, the 2026-11-22 decision that came first, is done: `docs/CHANGELOG.md` "check.ps1 on Linux" and "Linux editor", so game work such as FuseTag M5/M6 can resume):
1. **2D on the 3D engine**: done (`docs/CHANGELOG.md` "2D lights and parallax"); only 2D shadows and normal maps stay out until a game asks.
2. **Game-facing gaps that FuseTag hits when game work resumes**: none left (designer independence D4 is done).
3. **UI 2**: MkUI's XAML-like layer, one piece at a time. Named styles, the theme resource dictionary and transitions with easing, delay and per-property times are done (`docs/CHANGELOG.md` "UI 2: named styles", "UI 2: resource dictionary", "UI 2: transitions", "UI 2: show and hide"); left: triggers and animations in the piece D `animate`/`play` (A, B and C are done: "UI 2: transitions", "UI 2: show and hide", "UI 2: when") (decided 2026-12-07, draft `notes/UI2_TRIGGERS_ANIMATION_PROPOSAL_2026-12-07.md`), then each with its syntax decided first: converters and two-way binding (against the DECISIONS row "Two-way UI binding ... Not included": decide that first) and control templates.
4. **Deferred features, now planned** (2026-12-02): voice chat first (#3 `voice`; #1 packet encryption and #2 Opus are done: `docs/CHANGELOG.md` "Packet encryption for direct UDP", "Opus and the stb_vorbis review"), then the rest in the order of "Deferred features, now planned" below.
5. **The pool** below, picked before work starts.

Moved to `docs/ROADMAP_HUMAN.md` because they need a person, a device, an account or a decision (2026-11-24): the first beta release (its code side is done), shipped sound size and streaming (Ogg encoder choice), gamepad rumble E2 (a pad), multiplayer modes with the lobby browser, quick match and spectator slots (EOS, two PCs, Dedicated design questions), E6 (dev console vs `--query`), and stage 5.

**Pool, picked before work starts** (suggested order when nothing above is blocked; the "Deferred features" tiers 2~7 are worked in their own order and interleave with this pool when the user picks): technical artist T2 → AI agents A5 → visual feedback A/C (decals, soft particles) → opt-in rendering features (1) → engine gaps (proposed 2026-11-25) → the rest of the tool suite rows → optimization #5~#7 only after a measured bottleneck.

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
     freely if used only on the view side, only determinism-verified ones if they touch the simulation (like Jolt). Source included, version pinned (`third_party/`), permissive license (MIT/BSD/zlib/public domain, etc.), within the shipping exe budget (5 MB).
     Libraries that run on every target platform are looked at first. One platform's native APIs are used only inside that platform's implementation in the platform layer.

**Networking model** (fixed): host-client lockstep over UDP with input-only exchange (8 bytes per player per tick), host relay, state hashes for desync detection, host migration. Suits co-op, party, RTS, physics games and small versus with 8 or fewer players; doesn't suit competitive FPS or large player counts (every peer holds the full state, input delay 60~270 ms by ping).

### Performance budget of the default preset (reference PC, 1280×720, 60 fps)

"Current" values were measured on the reference PC, a Core Ultra 5 125U (Xe-LPG integrated graphics). The table tells developers what the default preset costs; it isn't a hardware guarantee (no minimum spec, `docs/DECISIONS.md` 2026-11-25). Opt-in features report their cost on the same PC.
This table is for Windows. Budgets for other platforms are set in a table of the same shape when that platform is started (stage 5). The 5 MB executable is the same on all platforms.

| Item | Budget | Current |
|---|---|---|
| Whole frame (GPU) | 8 ms or less (half left as headroom at 60 fps) | about 2.2 ms (arena, shadows/post on: opaque 1.33, shadow 0.39, post 0.45, 2026-10-27 `--benchmark 20`) |
| Simulation tick (30 Hz) | 4 ms or less per tick | 0.9~2.5 ms (2,000 bodies) |
| Draw calls | 200 or fewer | 26 (816 instances, arena) |
| Network (4 players, host send) | 10 KB/s or less | about 5 KB/s |
| Game executable | 5 MB or less for the default preset (excluding assets; opt-ins that add size show it) | about 3.6 MB (Export build, including audio, Jolt, post, 2026-11-03) |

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

## In progress

### [ ] 2. 2D on the 3D engine: sprite rendering + editor sprite object (decided 2026-11-10, `docs/DECISIONS.md` "2D games run on the 3D engine")
- **Done** (`docs/CHANGELOG.md` "2D projects and template cards", "Sprites on the 3D engine", "Flipbook clips"): 2D empty template (`templates/empty2d`), `view2d` front view, `PhysicsWorld::setPlane2D`, the sprite pass on DX12 and Vulkan, the `sprite` scene object (sheet cells, pivot, layer, flip, point sampling) drawn in the editor and the 2D template, sprite editing in MkRender (image picker, sheet slicer, pivot presets, the `view2d` front view; `docs/CHANGELOG.md` "Scene editing in MkRender, leftovers") and flipbook clips (`sprite_clips.table`, the sprite object's `clip` field) with their MkRender preview, and the `sprites_front` golden shot.
- **Left, in order**:
  (nothing left in the ordered list: tilemaps are done, `docs/CHANGELOG.md` "Tilemaps")
- **Rules kept**: view only, nothing enters the simulation (collision stays solid objects, or a solid flag that makes a box of the sprite's size and then enters the content hash). Budget: a few hundred sprites in one or two draws. Lit sprites are an opt-in per sprite (`lit`).
- **Later, when a game asks**: 2D shadows (occluders), sprite normal maps. Lit sprites and `parallax` are done (`docs/CHANGELOG.md` "2D lights and parallax").
- **Checks**: render golden on DX12/Vulkan (`sprites_front` exists), an MkRender capture of a sprite scene in its 2D front view, the 2D template built from scratch.

## Smaller engine items

### [ ] Small leftovers
- Kernel memory: miniaudio allocation hooks and per-tag budgets.
- `audio` stays in the engine until its glue moves into MkAudio.
- Docs repo: `--dump-reference` reference generation and Weblate (agents already have `API.txt`, CHANGELOG "API index for agents").

### [ ] External library review follow-ups (reviewed 2026-10-29)
- **Tool repo library rules**: MkAudio, MkUI and Manager have only a README table. Align them with the engine's `mealkit.txt` + generated notices. The full SDL3 source (33 MB) lives in two repos: see whether only what the build needs can be kept.
- **Line endings**: pin `third_party/` with `.gitattributes` in the tool repos so diffs are clean when bumping versions (the ImGui backends differ only in LF/CRLF).
- **New version/CVE check tool**: a script (`tools\check_third_party.ps1`, run by hand since it needs the network) that queries upstream tags and OSV vulnerabilities from each `mealkit.txt` `source`/`version`.
- **Standing rule**: stb_image stays on `STBI_ONLY_PNG/JPEG/HDR` (`ui/StbImpl.cpp`); when adding a format, check that format's CVEs first.

### [ ] Local multiplayer on one PC (shared screen/split screen) — when the first game genre fits
- One peer provides several player slots (tick input stays 8 bytes per player); it can mix with online. Shared camera or split screen (several viewports, `buildFrame` per player), per-player UI focus, input actions assign devices to local players.
- **Determinism**: only the slot count changes. A "two players on one peer" scenario in `mp_test`. **Cost**: medium to large.

### [ ] Optimization candidates (proposed 2026-10-29) — wait for a measured bottleneck
#1~#4 and #9 are done, #8 (PGO) was measured with no gain and moved to the deferred table (now planned #30, gated). The rest is done only when a measurement shows the cost it removes (`--benchmark` before and after); one that saves nothing is dropped and moved to the deferred table. On `coop --benchmark 15` (2026-11-02) the frame was 2.29 ms, GPU-bound at 2.26 of 8 ms, shadow pass 0.53 of 1.50 ms, so #5 and #7 keep waiting.

| # | Technique | Where | What it saves | Cost / risk |
|---|---|---|---|---|
| 5 | **Static shadow caching** | `Renderer::drawShadows` | Static scene objects drawn into the cascade once and copied each frame while the sun and cascade box don't move; only moving bodies drawn on top | One more depth target per cascade. Gain only with many static objects (terrain, scatter) |
| 7 | **Animation LOD** | view-side pose update (`samplePose`, `skinPalette`) | Distant or small characters update their pose every 2nd/4th frame, off-screen ones not at all (the simulation pose path is untouched) | Visible stepping up close; driven by the same screen size as mesh LOD |
| 6 | **Variable rate shading (tier 1)** | RHI + `Renderer` | Per-draw coarse shading (2×2) for the sky, distant LODs and fog-covered objects (DX12 `RSSetShadingRate`, Vulkan `VK_KHR_fragment_shading_rate`) | Toggleable, off where the device lacks it. Golden images with a tolerance. Last |

None touches `sim/`.

---

## Module composition: designers compose games without code (decided 2026-12-03)

Design: workspace `notes/MODULE_COMPOSITION_PROPOSAL_2026-12-03.md`; decisions in `docs/DECISIONS.md` 2026-12-03. Done: round-reset fields (stage 1), `MEALKIT_SYSTEM` with `health`, `cooldown` and `objects` (stage 2), the runner and `assets/game.compose` with sandbox's push cooldown on it (stage 3; `docs/MODULES.md` "Composition"), the event → action table with FuseTag's rule rows on it (stage 4; `docs/MODULES.md` "Flow rows"), the editor's Composition page and event/action lists, and MkRender's Composition window and zone `rule` list (stage 5; designers keep the shared folder for game code, tried on Linux with a composed game). Left from stage 3: MkRender offering only systems that may attach to the kind, the user manual. The samples' `screens` copies need `screens` 0.1.2 to name a composition mismatch. Left from stage 4: AND conditions. Stage 5 added match and view systems and the `match` kit (`docs/CHANGELOG.md` "Module composition: match and view systems"). In order:

5. Left: the `dialogue` kit, which first needs `dialogue` registered as a system; publishing (tags `matchflow`/`screens`/`camrig` 0.2.0 and `effects` 0.2.0 exist locally, nothing is pushed; the registry list is rebuilt by CI from the tags); adding a kit from the editor or MkRender; a health bar and speed wired without game code; a game or sample that runs `matchflow` through composition (FuseTag calls `advanceMatch` itself).
6. Designer feedback loop: data hot reload, balance runs, and errors with fix buttons beyond the two order mistakes (the other messages only say what to change); the code-free task tests (a designer starter guide exists: manual "Composing a game from modules").

---

## Tool suite (runs separately from the stages)

MealKit is a suite with the engine + general-purpose editor at the center, where small tools for workflows that differ per role are built as **separate repos** and tied together by editor shortcuts (`docs/DECISIONS.md` 2026-10-26). All free, code is MIT. Jobs that already have good free external tools stay external tool + engine plugin. Tools are split off one at a time; when to start is the user's call. Done so far: the contract between tools (MealKit-Contract), MkAudio (runtime + authoring tool), MkQA, MkUI (runtime + Designer).

| Tool (working name) | Role | Now | Direction |
|---|---|---|---|
| Level editing | Level designers | MkRender scene editing | Deeply tied to scenes, Reflect and the content hash, so it shares the engine core. Boundaries are decided when splitting |
| Data management | Designers | editor [Data] window | For the same reason, boundaries are decided when splitting |
| Code work | Programmers | VS Code, Visual Studio | An own IDE is deferred. External IDE integration first |

Items, in suggested order:
- [ ] **Opt-in rendering features** (`docs/DECISIONS.md` 2026-11-04, one at a time, each with its cost measured with `--benchmark` on the reference PC and shown to the developer; view-side; additions only). Shared first piece: project settings for each feature, player quality presets (Low, Medium, High) with a per-game lock, and an editor warning when the enabled features exceed the project GPU budgets. Order: (1) glTF occlusion texture applied to ambient light only, point light shadows on chosen lights (shadow atlas), UI blur, screen-space outlines, mesh particles → (2) post passes that don't run when off: SMAA, EASU upscaling, depth of field, motion blur, SSR → (3) Forward+, SSAO and GPU particles (RHI compute is in, G1) → (4) real-time GI, technique chosen when started. Deferred rendering only when a game shows a need Forward+ can't meet. Project surface shaders wait on the surface API decision (`docs/ROADMAP_HUMAN.md` "Blocked on a decision").
- [ ] **Design refresh for the rest of the suite** (planned 2026-11-05; theme, widgets, commands and feedback come from the shared kit MkKit since `docs/DECISIONS.md` 2026-11-30). State per app is `docs/TOOL_DESIGN.md` section 7; each tool is done when the checklist in section 6 holds. App icons and the theme, icon font, icon buttons and title bar of every tool are done (CHANGELOG). Left:
  - **Tools**: a right-click item for each icon action (TOOL_DESIGN section 1; MkRender done), the Fluent icon font in place of Segoe (`docs/DECISIONS.md` 2026-11-22).
  - **Editor**: tree and table arrows, still ImGui's triangles.
  - **Tokens and text (2026-11-13, `docs/DECISIONS.md` "Suite look follows public design systems")**: the TOOL_DESIGN 3.1 colors, ramp and spacing in MkAudio, MkUI, MkRender and QA (Tokens column of section 7); QA and each tool's first screen to icon + label buttons with one primary button (MkRender done).
  - **Manager screens**: a left navigation instead of the top tabs; a project details pane (module summary with `Update all`, engine and folder under a collapsed "Details"), so the Modules tab is not the only place to see updates.
- [ ] **MkQA next candidates**: running `tests/*.scenario` with results, turning a report's recording into a scenario, `mp_test` runs.
- [ ] **UI 3 leftovers**: the old preview-tool proposal is covered by MkUI Designer; check whether it still lacks a gamepad focus walk and `--ui-check` box differences, and add them to MkUI if so.
- [ ] **UI features** (one at a time as games need them, each with its cost measured against the default preset's budget): virtualized long lists, UI cost numbers (quads, layout ms) in the benchmark budget, keyframe timeline animation (planned #17), per-player focus for local multiplayer, right-to-left and complex-script shaping.
- [ ] **Audio features** (in MkAudio, runtime + tool together, one at a time): master limiter + loudness meter (LUFS), bus effect chains (EQ, compressor/limiter, delay) and sidechain compression in place of volume-only ducking, clip sets loaded/unloaded per scene with a memory budget warning, a voice/profiler timeline over the live `audio/` state, dialogue lines (queue, priority, tied to subtitles), Steam Audio HRTF (planned #19).

---

## Editor usability (proposed 2026-11-04 and 2026-11-09, not scheduled)

Every ★ item of the 2026-11-04 review is done; what is left isn't decided. Pick items before work starts, and put open design questions in `docs/DECISIONS.md` first. Editor-only, doesn't change the shipping exe, and adds no authoring tools inside the editor (criterion ④). Game UI editing moved to MkUI Designer, so its items are MkUI's. Numbers are those of the 2026-11-04 list.

**Suggested order** (item 1 C is done): the rest of 33 → the rest when someone asks. The scene tree (19~23), inspector (10) and viewport (29~31) items moved to MkRender on 2026-11-22 (its `docs/ROADMAP.md` 4): the editor keeps only a read-only preview, so they are not editor work.

- **Inspector** (scene object inspector: MkRender's, `../MkRender/docs/ROADMAP.md` 4): item 10 and its left-over parts (tabs in field groups 2, asset/event picker drag and drop and preview 4, `validate` rules 6) moved there.
- **Scene tree** (MkRender's hierarchy, `../MkRender/docs/ROADMAP.md` 4): items 19~23, separators (18) and the prefab badge (20) moved there.
- **Asset browser** (25 and 27 done, `docs/CHANGELOG.md`): nothing left. E5's "used by" / "uses" lines are done (`docs/CHANGELOG.md` "Asset preview: Used by and Uses").
- **Tables and spreadsheets (proposed 2026-11-18)**: `.table` stays the source (text: git diff and merge, RowRef checks, content hash); Excel or Google Sheets is only for editing, as Unreal teams do with DataTable + CSV reimport, but without a binary asset. In `module-data` (`TablesPanel.cpp`, `Tables.cpp`), in this order (39 to 43 are done: `docs/CHANGELOG.md` "Tables: copy and paste of cell ranges", "Tables: CSV import preview", "Tables: Reimport", "Tables: field ranges", "Tables: Scale Selected"; left over from them: watching the file for changes, so a save in the spreadsheet offers the reimport by itself): Known Excel traps the import checks should cover: CSV is saved as cells are formatted (`0.125` shown with 2 decimals is written as `0.13`), automatic conversion of ids and values (`1-2` to a date, `1.10` to `1.1`, leading zeros), plain "CSV" saved as CP949 on Korean Windows instead of UTF-8, and the file locked while Excel has it open. No formulas in the engine: they stay in a spreadsheet.
- **Shared UI and workflow**: 37 and 38 done (`docs/CHANGELOG.md`). Left from done items: icons with tooltips on the viewport toolbar (35); status-bar hints for menu items (`commandMenuItem` has no description yet) and for the play tool.
- **From the 2026-11-09 feedback review** (build profiles are done: `docs/CHANGELOG.md` "Build profiles"; other OSes get their profiles with stage 5): Own move/scale gizmo drawing (round ends, outline, hover growth) while rotation and the axis cube stay ImGuizmo, so `third_party/imguizmo` isn't patched (now MkRender's viewport).
- **From the 2026-11-25 editor UX review** (decided 2026-11-25, `docs/DECISIONS.md`; `../EDITOR_UX_PROPOSALS_2026-11-25.md`): (a) **play changes stay**: values changed in [Tuning] and inspectors during play are kept as unsaved changes as today; the changed fields get a mark, and stopping play shows "N values changed during play: Save / Revert". Nothing reverts by itself. (b) **[Debug] split into windows**: [Console] (problems over log lines), [Profiler] and [Simulation State] become dockable windows of their own, [Window] menu grouped (Edit / Debug / Data / Preview), and a "Debug" layout preset docks them as tabs in one place for those who liked the pages, plus a "Build" preset ([Build Profiles] + [Build Output] large). Saved `layout.ini` window names move to the new names on load. Select by kind went to MkRender (`../MkRender/docs/ROADMAP.md` 4, with FuseTag M6); select by condition is deferred. Done the same day: field right-click "Find in Code", `TypeInfo::validate` checks, "Watch as Graph" on [State] rows, the [Build Profiles] and [Build Output] windows (`docs/CHANGELOG.md`).
- **Visual tools**: 33. left from the play timeline markers (shadow divergence is marked, `docs/CHANGELOG.md` "Play timeline: shadow divergence mark"): a mark for the tick where a rewind replay differs from the recording (`SimDebug::replayError` is only text, so `Timeline` needs a tick field and `kApiVersion` goes up) and simulation event ticks (decided 2026-11-24: solo play only). 30 (viewport icons and labels per kind), 31 (small preview of the selected virtual camera) and `gizmo=point` (29) moved to MkRender's view (`../MkRender/docs/ROADMAP.md` 4).

## Technical artist proposals (proposed 2026-11-04, not scheduled)

Aimed at a technical artist (TA) who owns a game's look: writing shaders, checking their cost and keeping the look from breaking. **Nothing here is decided yet**: pick items before work starts, and put open design questions in `docs/DECISIONS.md` first. Sizes are estimates. ★ marks the highest-value items.

**What a TA has today**: style presets, Blender material features, [Look Dev], view modes, GPU capture, `--benchmark` and post values with LUT grading. A TA can't write a shader for a game: `render::ShaderReloader` watches only MkRender's `shaders/`.

**Principle**: shaders are text edited in an external editor, and looks are checked and tuned in the MealKit editor. A node graph is reviewed only if surface functions have been used and TAs who don't write code are blocked by them.

**Suggested order**: T2 (small, useful with the current presets) → T5, T3 when a TA is comparing looks (T10 if an engine upgrade breaks a game's look). All are editor or tool work or debug-only shader paths, view-side. T6~T9 and T11~T14 build on project surface shaders, whose API shape is the user's decision: they are in `docs/ROADMAP_HUMAN.md` "Blocked on a decision".

### Checking a look (no project shaders needed)
- [ ] T2. ★ **Pixel inspector** (S, part). Done in MkRender and in the MealKit editor (scene view and [Look Dev], `docs/CHANGELOG.md` "Pixel inspector" and "Pixel inspector in the editor"). Left: the DX12 hand check (the DX12 readback code was written on Linux and has not been built or run).
- [ ] T5. ★ **Cost comparison** (M). A page like [Debug] > [Balance] that runs `--benchmark` on a scene twice (before and after a change, or with a project setting flipped) and shows the difference per `render::GpuPass`, saying which GPU the numbers came from.
- [ ] T3. **[Look Dev] references and comparison** (M). A grey ball, a chrome ball and a color chart beside the model; a split view of two states (lighting model, HDRI, LUT or a saved image).

### Keeping a look under control
- [ ] T10. **Project look tests** (M). `--render-golden` for a game project's own shots (`tests/golden/`, `shots.txt`, an update button in [Debug] > [Tests]) on both backends. Works with style presets alone.

## Deferred features, now planned (decided 2026-12-02, order and approaches proposed)

Every row that was "Deferred" in `docs/DECISIONS.md` is now planned (`docs/DECISIONS.md` 2026-12-02), in the order below; the row's `#N` is its place here. **Voice chat comes first** (after the two items it needs). The approaches are proposals: before an item starts, its design questions become a `docs/DECISIONS.md` row decided with the user (CLAUDE.md "design questions"). Everything stays opt-in with no cost when off, view-side unless a row says otherwise, and keeps the two fixed rules (ECS structure, determinism). Items needing a person, a device or an account have their line in `docs/ROADMAP_HUMAN.md` "Deferred features". Sizes: S ≤ 1 day, M a few days, L a week or more. Done items are removed here and described in `docs/CHANGELOG.md`.

**Gates** (finished only if the measurement says so; otherwise the row goes back to "Not included" with the numbers): #10 GPU-driven rendering (`--benchmark` shows CPU render preparation as the bottleneck), #24 rollback netcode (8 ticks of re-simulation fit the 4 ms tick budget), #30 PGO (a CPU-bound case gains).

### Tier 1: voice chat and what it needs
| # | Item | Proposed approach | Needs | Size |
|---|---|---|---|---|
| 3 | **Voice chat** | New engine module `voice` (own repo `module-voice`). Design below | #1, #2 | L (V1, V2 done 2026-12-02, V3, V4 done; V5: the Android microphone permission is written, not built or run on a phone; the browser microphone is not built) |

#### Voice chat design (#3)
- **Where it lives**: view/net side only. Nothing enters `sim/`, the state hash, snapshots or the tick; a lost or late voice packet never touches the match. Opt-in module: a game without it pays nothing in size or bandwidth.
- **Pipeline**: miniaudio capture (48 kHz mono, 20 ms frames) → noise gate and energy VAD → Opus (about 24 kbps, in-band FEC and DTX, so silence costs nearly nothing) → packet (slot u8, seq u16, 1–3 frames, 60–90 bytes) → adaptive jitter buffer (about 3 frames) → decode with loss concealment → the audio `voice` bus (music ducks under it). RNNoise (BSD-3) noise suppression is a later option.
- **Transport**: a separate unreliable channel beside the input channel, with its own queue so input packets always go first. Direct UDP: the same socket, packet type `voice`, encrypted by #1. Steam: `ISteamNetworkingMessages` unreliable, not `ISteamUser` voice (one codec for every backend). EOS: unreliable P2P socket "voice" (EOS RTC voice is not used). Browser: the relay server forwards `voice` packets (later step). Topology: full mesh up to 4 players; above that the host forwards (each peer uploads one stream).
- **Bandwidth**: about 3 KB/s per active talker. Reported as its own budget row ("voice, per active talker"), not added to the 10 KB/s input budget of the default preset; the benchmark prints it.
- **Player side**: push-to-talk (input action `voice_talk`) or voice activation, input device and volume in [Settings], per-player mute and volume, a block list in the user data folder, a speaking indicator in the UI, host mute through a net control message (not a sim command). Nothing is recorded or stored, and nothing is sent unless the player turned it on.
- **Spatial and channels**: done 2026-12-02 (V4): all / team channels and optional proximity, `docs/CHANGELOG.md` "Voice chat V4".
- **Platforms**: Windows and Linux through miniaudio; Android needs the `RECORD_AUDIO` permission asked from `MealKitActivity` (the one Java class); browser through `getUserMedia` and an AudioWorklet.
- **Steps**: ~~V1 codec and loopback (a file as fake microphone, so an agent can check it)~~ (done: `docs/CHANGELOG.md` "Voice chat V1") → ~~V2 transport with the jitter buffer~~ (done: "Voice chat V2"; the Steam and EOS paths are not checked yet) → ~~V3 settings, push-to-talk, mute, speaking icon, debug numbers~~ (done: "Voice chat V3" and "Voice chat V3: settings screen, push-to-talk and coop") → V2 transport on UDP, Steam and EOS with the jitter buffer → V3 settings, push-to-talk, mute, speaking icon, [Debug] voice page (levels, loss, jitter) → ~~V4 channels and proximity~~ (done: "Voice chat V4") → V5 Android and browser capture (done in code: Android `RECORD_AUDIO` prompt, "Voice chat V5"; left: building the APK and the web build, and trying both on a phone and in a browser).
- **Done when**: `samples/coop` uses it; `mp_test` with voice on keeps the per-tick hashes equal; a loopback test checks that decoded audio matches the input and the latency stays under 150 ms; the bandwidth row is measured (done 2026-12-02: "Voice chat manual and bandwidth"); the docs page "Introduction > Voice chat" is rewritten in English and Korean (done 2026-12-02); the two-PC and Android microphone checks are in `docs/ROADMAP_HUMAN.md`.

### Tier 2: small library and format items
| # | Item | Proposed approach | Needs | Size |
|---|---|---|---|---|
| 5 | **Editor language packs** | First step: scan `res/strings/*.txt` instead of the fixed `kLanguages` list, so a dropped-in file adds a language. Then a "language" package type in the Manager (installed like modules) | none | S |
| 6 | **D3D12 Memory Allocator** | D3D12MA (MIT) replaces the 11 `CreateCommittedResource` calls in `rhi/dx12/Dx12Device.cpp`, same allocation shape as VMA on Vulkan. Written on Linux, so it needs the DX12 hand check on Windows | none | M |
| 7 | **Basis Universal / KTX2** | Measure two ways on the Android test phone and pick one: (a) the cook writes ASTC per platform (astc-encoder), (b) one KTX2 UASTC file transcoded at load to BC7, ASTC or ETC (transcoder only in the exe). Replaces the CPU BC decode (`docs/DECISIONS.md` 2026-12-01) | Android phone (see `docs/ROADMAP_HUMAN.md`) | M |
| 8 | **zstd** | Decompress-only zstd (amalgamation) for pack files, compressed at cook time; snapshots stay LZ4. Kept only if the pack gets clearly smaller and the exe stays inside 5 MB | none (#4 LZ4 HC was measured and dropped, `docs/DECISIONS.md`) | S–M |

### Tier 3: rendering opt-ins (continues "Opt-in rendering features" above; each measured with `--benchmark`, DX12 and Vulkan together)
| # | Item | Proposed approach | Needs | Size |
|---|---|---|---|---|
| 9 | **Forward+** | Compute light culling (tiles or clusters) on the RHI compute; hundreds of point lights; replaces the per-instance light list while on | RHI compute (done, `docs/CHANGELOG.md`) | L |
| 10 | **GPU-driven rendering** (gated) | Compute frustum + Hi-Z culling, then `ExecuteIndirect` / `vkCmdDrawIndexedIndirectCount`; first cull in compute only, indirect draws after | #9 | L |
| 11 | **Real-time GI** | Prototype and measure before choosing: DDGI-style irradiance probe volumes (extends the existing light probes, updated by compute) against voxel or SDF GI. Default stays baked SH and probes | #9, #13 for ray-traced probes | L |
| 12 | **Mesh shaders** | Meshlet path for static meshes (meshoptimizer is already vendored), DX12 mesh shaders and `VK_EXT_mesh_shader`; off on devices without them | #10 | L |
| 13 | **Ray tracing** | RHI acceleration structures (DXR, `VK_KHR_ray_query`); first user is probe tracing for #11, then shadows and reflections; off without hardware | RHI work, a DXR GPU | L |
| 14 | **Deferred rendering** | A G-buffer path for a "High" preset only; shares the project surface functions; goldens double. Built last because it doubles every material feature | #9~#13 | XL |

### Tier 4: gameplay, animation, UI and audio
| # | Item | Proposed approach | Needs | Size |
|---|---|---|---|---|
| 15 | **Sim-side root motion** | A per-clip curve baked into whole millimeters per tick (like `path`), sampled by the animation state's tick; per-clip flag, so existing clips keep the visual-offset path. Changes the simulation version: regenerate replays | none | M |
| 16 | **Recast navmesh** | Recast only at bake time in the editor; the baked polygons are stored in integer millimeters and the runtime A* is our own integer code, so no float navmesh library runs in the simulation. Compare the result on all CI platforms | none | L |
| 17 | **UI keyframe animation** | MkUI timeline: tracks (property, keys, easing), played from a state or a trigger; a timeline panel in the Designer. View only | none | M–L |
| 18 | **Text shaping** | HarfBuzz (MIT) plus a bidi pass as an opt-in module for projects whose languages need it (Arabic, Thai, Hindi); off for Korean, English, Japanese | MkUI font path check | M–L |
| 19 | **Steam Audio** | An opt-in MkAudio spatializer: HRTF first, then occlusion from scene geometry; recheck the Apache-2.0 license and report the exe size | none | L |
| 20 | **MkAnim** | A separate repo: 2D skeletal runtime plus a DragonBones-compatible subset importer; view only | a 2D game that needs it | M–L |
| 21 | **Genre templates** (racing) | A `sample-racing` repo and a genre list in "New Project", after the samples settle (the cost is upkeep) | #15 helps | M |

### Tier 5: network, online and content delivery
| # | Item | Proposed approach | Needs | Size |
|---|---|---|---|---|
| 22 | **Async asset streaming** | On the shared Job System: pack reads and decompression on workers, GPU upload within a frame budget, a placeholder until ready. View assets only; tables and scenes the simulation reads still load at match start | #8 | L |
| 23 | **DLC and mod packs** | Overlay `.pak` list with a manifest (id, version, content hash). The pack set joins the determinism key and the join handshake; packs marked view-only (skins, sound) are exempt | #22 | M–L |
| 24 | **Rollback netcode** (gated) | An opt-in `net.mode = rollback` for 2~4 players and few objects, built on the existing snapshot and rewind (`--rewind-test`): small input delay, re-simulate up to N ticks. A small versus sample proves it | a versus sample | L |
| 25 | **Server verification** | Determinism makes it cheap: the client uploads its input replay and claimed result, a headless verifier re-simulates and compares the final hash; progress files are signed with a server key | #1, #26 | M–L |
| 26 | **Account servers and game DB** | No own backend: a backend-agnostic interface in `online` (sign-in, storage, leaderboard) with a self-hosted Nakama adapter first, PlayFab later, as game modules | a server to host (`docs/ROADMAP_HUMAN.md`) | M–L |
| 27 | **Module upload server and market** | Keep the registry repo as the source; add a submission flow (GitHub sign-in, release zips on GitHub Releases, ratings through stars and Discussions) before any server of our own | publishing accounts | L |

### Tier 6: tools
| # | Item | Proposed approach | Needs | Size |
|---|---|---|---|---|
| 28 | **Own IDE** | Step 1, external IDE integration: open file:line in VS Code, Visual Studio or Rider, generate the `.vscode` / compile database setup, send build errors to the editor's problem list, attach the debugger to the game DLL. Step 2 (a code tool in the suite with clangd) only after step 1 | none | M, then L |
| 29 | **Figma integration** | A Figma plugin (runs inside Figma, so no REST rate limit) that exports frames to the `.ui` intermediate format | a Figma account | M |
| 30 | **PGO** (gated) | Repeat on Linux clang (`-fprofile-use`) and MSVC when a CPU-bound case exists; keep only a measured gain | a CPU-bound case | S |

### Tier 7: changes that touch the two fixed rules (last; the DECISIONS row must say how the ECS structure and determinism are kept)
| # | Item | Proposed approach | Needs | Size |
|---|---|---|---|---|
| 31 | **Scripting** | WebAssembly through a small interpreter (wasm3 or WAMR) as an opt-in `script` module, not Lua (floats and a garbage collector can't be hashed). View-side scripts first (UI, feedback); simulation scripts later as an integer-only subset with a fuel limit per tick and their state inside the hashed `WorldState`; SimCheck learns the wasm imports | #23 for mods | L |
| 32 | **Fixed-point gameplay math** | A `Fixed` type in `core/DetMath.h` and a SimCheck rule that lets a project require it in its gameplay code. Jolt stays float. Compare on every CI platform | cross-platform runs (`docs/ROADMAP_HUMAN.md`) | M |
| 33 | **General ECS** | An opt-in archetype storage for a kind, with the same id-order iteration and `MEALKIT_FIELD` hashing, and systems still listed in explicit order. The flat arrays stay the default | #32 not required | L |
| 34 | **Plugin structure** (microkernel) | Engine modules as separate DLLs only in dev and editor builds (a module interface plus a load list; the module repos already match), shipping builds still link statically | none | M–L |

## Gaps against common engine features (proposed 2026-11-25, not scheduled)

From a review of terms in other teams' engine talks (Unreal, Unity, own engines) against MealKit. **Nothing here is decided yet**; pick items before work starts. Everything stays opt-in and keeps the two fixed rules, ECS and determinism (`docs/DECISIONS.md` 2026-11-25). Already present or deliberately left out (OpenGL/DX11, deferred rendering, general ECS, shader graph, particle editor, own DB/backend) aren't repeated here.

**Suggested order**: G12 for designers; G9 when a game asks; G6 only after the genre question is answered.

Re-reviewed 2026-11-25 against a second term list (Unreal 5, Unity 6, GAS, Niagara, MetaHuman, froxel fog, mesh shaders, IOCP, FlatBuffers, StateTree, ONNX, MCP and so on). Most of it was already present or decided: the gameplay ability pieces (`cooldown`, `health`, the combat set), gameplay tags (G8, done as the `tags` source module: hierarchical names with parent matching, `docs/CHANGELOG.md` "Combat framework"), IK, root motion and motion warping, ragdoll, terrain, PCG (`procgen`), `ai` (utility + states; behavior trees only as data if a game finds it too flat), RenderDoc/PIX/Tracy, glTF with FBX through Blender (G5), `--gym` (G7, ONNX left out on purpose), compute (G1), post and outline passes, froxel fog, mesh shaders and ray tracing (later opt-ins under "Visual feedback proposals"), and `--query` / MCP-style asking (A6, `docs/ROADMAP_HUMAN.md`). Left out by design: IOCP for the UDP lockstep path (no MMO server; a TCP server on IOCP is proposed separately, `docs/IOCP_SERVER_DESIGN.md`, `docs/DECISIONS.md` 2026-12-02), FlatBuffers (input-only packets of 8 bytes per player), a DB/cache/message queue backend, StateTree-style graphs, a MetaHuman-class character creator, Substance and modeling tools (criterion ④). What is genuinely missing:

- [ ] G9. **Fracture and destruction** (M~L; DECISIONS row first). A pre-fractured model (pieces cut in Blender) that is swapped for rigid bodies on a hit, with pieces created in a fixed order and removed after a tick budget so the simulation stays bounded and deterministic. Not Chaos-style runtime fracturing. Open: sim-side bodies (hashed) or view-side debris only; the piece cap.
- [ ] G10. **Network relevance filtering** is not needed for lockstep (every peer holds the full state), so it belongs to G6 only; nothing to build before the genre question.

Re-reviewed 2026-12-07 for features common in Unity and Unreal that appear nowhere in this roadmap or in `docs/DECISIONS.md`. Each needs a DECISIONS row decided with the user before code starts. Looked at and left out: level streaming / World Partition (every lockstep peer holds the full simulation state; view-side streaming is planned #22), occlusion culling (CHANGELOG says no plans; GPU-driven culling is planned #10, gated), a sequencer and visual scripting (decided not to build, "Roles and tools review").

- [ ] G12. **Vehicle physics** (M). Jolt's `VehicleConstraint` (wheeled, inside Jolt, so the cross-platform determinism build covers it) as a scene kind or a source module; suits physics party games and is the base for the racing template (planned #21). Open: a built-in scene kind like `joint` or a source module; input mapping to the 8-byte tick input.
- [ ] G13. **Water and buoyancy** (M). View: a water surface shader (uses the distortion pass D of "Visual feedback proposals" for refraction). Simulation: buoyancy volumes with integer depth and fixed forces applied in body order. Open: whether water volumes are a scene kind, the drag model.
- [ ] G14. **`objects` platforms following a path** (S). What is left of "Splines for `path`" (smooth paths and the camera Rail are done: `docs/CHANGELOG.md` "Splines for `path`"): moving platforms that walk a `path` object by its integer-millimeter distance, with the distance in `WorldState`. Wait for a game or sample that has a moving platform.
- [ ] G15. **Quest and objective source module** (M). Objectives with counters and states driven by the module composition event → action table, shown by `screens`; designer-facing like `dialogue`. Open: simulation or view state (same question as R4 for dialogue), saving progress through `SaveData`.
- [ ] G16. **Cloth, view-side** (M). Capes, flags and banners as view-only Verlet or Jolt soft bodies outside the simulation world, so nothing is hashed. Open: Jolt soft body versus our own Verlet (size and cost), how the cloth is authored in Blender.
- [ ] G17. **Photo mode** (S). Free camera, hidden UI, paused or stepped time and a high-resolution capture; mostly R3 (free camera in replays, waiting on its decision in `docs/ROADMAP_HUMAN.md`) shipped to players.

- [ ] G6. **Server-authoritative networking** (snapshot interpolation, dead reckoning, client prediction, dedicated server): "Not included" in the deferred table. Only if the target genre needs competitive PvP with many players or MO/MMO; the dedicated server questions are answered and the dedicated server is built (`docs/CHANGELOG.md` "Dedicated server"), so what is left is only the genre question.

## AI agents and game developer ease (proposed 2026-11-18, not scheduled)

A review of how well an AI agent (and a developer new to MealKit) can read the engine and make a game with it. **Nothing here is decided yet**; pick items before work starts. A1 and A2 moved to "First beta release" (2026-11-23); A4 is done (`docs/CHANGELOG.md` "Shorter project agent notes").

**Already strong**: one answer per problem (`docs/CODING_MODEL.md`, the template CLAUDE.md and the cookbook teach the same patterns); mistakes caught by tools at build time with what to use instead (SimCheck `SIMnnn`, STR001, `check_layout`); every piece of game data is text (`.table`, `.tuning`, `.ui`, `.events`), so an agent edits data as well as code; self-checks without a person (`--bot`, `--capture`, `tests/*.scenario`, `mp_test`, replays); one `MEALKIT_FIELD` declaration reaches the hash, snapshots and editor panels.

**Suggested order**: A5. A6 waits on its open questions (`docs/ROADMAP_HUMAN.md`).

- [ ] A5. **More cookbook recipes** (S each). Done: "A new kind from a table row" (`docs/CHANGELOG.md` "Cookbook: a new kind from a table row") and "A map gimmick with scene objects" (`docs/CHANGELOG.md` "Cookbook: a map gimmick"). Left: add a weapon and add an enemy kind (the samples have no weapon or enemy table yet, so the recipes wait for a sample that has one: the check compares code with sample files), add a game mode (the samples have one mode only, so it waits for a sample with two). Each one is also the pattern an agent copies. English and Korean together.
- Higher-level building blocks (source modules: `health`, `ai`, `inventory` and `minimap` exist; more are written when a game asks) help game developers and agents the most.

## Visual feedback proposals (drafted 2026-10-29, not scheduled)

Goal: **a designer adds light and glow to an event with one `game.feedback` reaction**, like shake. Same rules as the existing columns: strength from `strengthFrom`/`strengthFull`, position from `positionFrom`, view side only, scaled by player settings, previewed in the [Feedback] panel. Event lights, glow kicks and hit flash are done (designer independence D2, `docs/CHANGELOG.md` "Feedback table: lights, kicks, hit flash"); nothing below is decided. The open questions become `docs/DECISIONS.md` rows when an item is picked.

**More feedback columns** (accessibility first: it guards every column that follows)
- [ ] **Accessibility**: one "flashing lights" setting multiplying `light`, `hitFlash`, `bloomKick`, `exposureKick` and `flash` (open: one slider or two), and a photosensitivity guard limiting large whole-screen brightness changes to 3 per second.
- [ ] **Object glow pulse** (`emissivePulse`, `emissivePulseSeconds`, target from `targetFrom`): the hit or activated object's emissive and rim light up and fade. Open: where the per-instance emissive scale lives (share the flash byte or add a word to the 64-byte instance).
- [ ] **Editor**: View Mode > Event Lights (each active event light as a wire sphere with its range); the preview fires `hitFlash`/`emissivePulse` at the look dev object. Open: hit flash colors other than white (instance data size).
- [ ] **Shockwave distortion** (`shockwave`, `shockwaveRadius`, `shockwaveSeconds`): a ring that bends the picture outward; needs the distortion pass (D below) and follows the shake setting.

**Shading techniques** (each a toggle; cost is a guess for the reference PC, measured with `--benchmark` before deciding; ordered by effect per millisecond; overlaps with "Opt-in rendering features" are built there)

| # | Technique | What it gives | Rough cost | Notes |
|---|---|---|---|---|
| A | Decals (projected boxes) | Scorch marks, footprints, blob shadows; events leave traces | 0.2–0.5 ms | Also a `decal` feedback column. Box projection in the forward pass via a per-instance decal list like point lights. Open: feedback-only or also placed scene objects |
| C | Soft particles | Particles stop cutting lines into surfaces | ~0.1 ms | Renderer and RHI done in MkRender (`docs/CHANGELOG.md` "Soft particles in MkRender"; `.fx` `softness` was only the edge blur). Left: the engine side (pull MkRender, `.fx` `softDepth` column → `particleSoftFlags`, project setting and quality preset → `Renderer::setSoftParticles`, check `softParticlesSupported`), the DX12 hand check, `--benchmark` cost on the reference PC |
| F | Animated emissive (glTF `extras`) | Glowing runes, screens, lava without keys | ~0 | Material feature like rim; Blender add-on field |
| B | SSAO (half-res GTAO/SAO) | Objects sit on the ground | 0.6–1.0 ms | Needs scene depth; Toon can use it as a band darkener |
| D | Screen distortion pass | Heat haze, shockwaves, water refraction | 0.2 ms | A small distortion target sampled in the uber pass |
| E | Height fog + sun light shafts | Atmosphere, depth | 0.3–0.5 ms | Light shafts as a quarter-res radial blur |
| G | Spot lights + cookies | Flashlights, stage lights | like point lights | Same per-instance light table plus a cone; no shadows |
| H | Edge-detect outline (post) | Cleaner Toon outlines with inner lines | 0.3 ms | On top of the hull outline |
| I | Screen space contact shadows | Small sharp shadows near the camera | 0.3 ms | Short depth ray march toward the sun |
| J | Subsurface wrap | Softer skin and wax | ~0 | Wrap term + tint per material |
| K | Hatching | Drawn look for Toon shadows | ~0 | Driven by the toon ramp value |

Suggested order: A and C → F and B → D, then the shockwave column → the rest when a game needs them. Later opt-ins, not ruled out (no minimum spec, `docs/DECISIONS.md` 2026-11-25): SSR, TAA, froxel volumetric fog, ray tracing, mesh shaders, deferred shading.

## Roles and tools review (proposed 2026-11-04, not scheduled)

A pass over every game development role, applying criterion ④ role by role. **Nothing here is decided yet**. It comes from documents and code searches, not from running each feature, so check an item's "now" before building on it. R1 and R2 moved to "First beta release" (2026-11-23).

**Conclusion**: most roles work in external tools and need only a connection from us. The real gaps are in the work roles share: collaboration setup, installing the tools, and capture for trailers.

**How to sort a job**: judged away from our runtime → external tool (modeling, composing, scheduling); judged only inside the real game → external, and we build import, preview and checks (textures, materials, animation); tied to our data formats or determinism rules → the editor or a MealKit tool (tuning, scenes, rule data, replays).

| Role | Now | What we'd add |
|---|---|---|
| Systems and balance design | [Data], [Balance], [Tests] | (none left) |
| Level design | Scenes, terrain brushes, prefabs, D9 triggers, platforms, timers, `path` objects for AI patrols, `joint` objects | |
| Narrative | No dialogue system | R4, when a game needs it |
| Texture art | Texture cache, [Look Dev] [Materials] page | — |
| Animation | State table, animation events, 2D blend spaces, two-bone IK, visual root motion, motion warping | Sim-side root motion (planned #15) |
| Technical art | [Look Dev] [Materials] page, proposals | T1, T2, T6~T8 |
| VFX | Own particle runtime | Mesh and GPU particles as opt-ins |
| UI/UX | MkUI Designer; Penpot optional | Nothing (Figma when designers can only use Figma) |
| Sound and music | DAW → MkAudio | "Audio features"; shipped sound size |
| Localization | Per-language string files, font glyph check, pseudo-localization in MkUI Designer | R5 |
| Build and release | D1 shared folder, Manager packages | R2 publishing, R6; D1's check on a real PC |
| Data analysis | No telemetry | R7 |
| Marketing | No capture mode | R3 |

Gameplay, engine and network programming, concept art, modeling and rigging, cinematics (no sequencer, decided), QA and production need nothing from us.

- Later, when a game asks: R5 translation exchange (string files to and from a translation tool's format, missing keys, overflowing text); R6 store upload script around `steamcmd` after Export; R7 analytics module (needs a server, stays outside the engine).
- **Not to build**: scheduling, issue tracking and document tools; modeling, texture painting and composing tools; visual scripting (the module composition event → action table has no branches or loops, `docs/DECISIONS.md` 2026-12-03) and a sequencer.
