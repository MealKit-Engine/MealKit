# Work that needs a person

Items from `docs/ROADMAP.md` that an agent cannot finish alone: a real device, an account or registration, a person looking at a screen, a clean PC, a decision or sign-off only the user can give, or publishing. They were moved here on 2026-11-23 and 2026-11-24 (with the code work they block) so `ROADMAP.md` lists only what can be built and checked without one. When one is done, remove it here and put the result in `docs/CHANGELOG.md`; if it unblocks code work, add that work back to `ROADMAP.md`.

Each line says **what is needed** (device, account, eyes, clean PC, decision) and which ROADMAP item it belongs to.

## Hardware (devices the user has to own and run on)

- [ ] **Intel↔AMD determinism run**: not run yet (assumed passed, 2026-10-18). (The minimum spec PC re-measurement is gone: no minimum spec since `docs/DECISIONS.md` 2026-11-25; costs are measured on the reference PC.)
- [ ] **A real gamepad**: XInput is untested with a pad; gamepad rumble (E2) is not written yet (no rumble or vibration code in the engine) and is built and checked with the pad.
- [ ] **Real Steam connection tests** (assumed passed, 2026-10-18), **PIX capture** (code only).
- [ ] **Steam login on Linux** (Linux editor, `docs/CHANGELOG.md` "Linux editor").
- [ ] **Cross-platform determinism between real devices**: Windows ↔ Linux/Steam Deck, Windows ↔ macOS ARM64 with `mp_test.ps1 -Peer host|join -Remote <address>`; record the results, then merge the passing groups. Windows ↔ Linux can start now that the Linux game exe exists. If it fails: start "Fixed-point gameplay math" (`docs/ROADMAP.md` "Deferred features, now planned" #32) earlier.
- [ ] **Crossplay**: a Windows ↔ Linux/macOS match over EOS on real devices.
- [ ] **A Mac** for the macOS editor and Metal backend (stage 5); signing and notarization need an Apple developer account. The Vulkan 1.1 path (CHANGELOG "Android") makes MoltenVK an option before Metal.
- [ ] **Gamepad on macOS and Android** (CHANGELOG "Gamepads on macOS and Android"; written without a Mac, a device or the NDK, never compiled): build both, then check on a real pad that the buttons, sticks, triggers and d-pad reach the game. macOS: Xbox, PlayStation and Switch Pro pads. Android: a Bluetooth pad (its right stick and triggers come on different axes by brand), and that an A press doesn't also act as a touch or system key.
- [ ] **Android on a device** (CHANGELOG "Android"): play a match with on-screen touch controls, check sound and a gamepad, measure frame time for an Android budget table.
- [ ] **Two PCs for EOS** (two processes on one PC share a device ID): joining from two PCs, relay RTT and 4-player bandwidth (budget 10 KB/s), lobby owner on host migration, an `mp_test` EOS scenario. Several online backends enabled together comes with it.
- [ ] **Compiler cache on Windows** (CHANGELOG "Working on the engine as a team"): after the push, run Actions > Build times and compare its `plain` and `sccache` tables, or run `tools\build_times.ps1` on a Windows PC with and without `MEALKIT_SCCACHE=1`. Then decide whether `MEALKIT_SCCACHE` becomes the default.
- [ ] **Windows timing** (the Linux machine can't): time `vcvars64.bat` and the CMake configure per open on the Windows editor and cache the environment if it is seconds; compare the MSVC compile with and without `-DMEALKIT_GAME_PCH=OFF` and check `/Zi` PDB sharing (CHANGELOG "Game code build time"; fewer engine headers in `app/` files was dropped on the Linux numbers, reopen only if the MSVC numbers differ). Also on Windows: with a debugger attached the PDB gets locked and hot reload builds can fail (rename the PDB per build?), and an editor configuration for the debug CRT (EditorDebug).

## Accounts, registration, publishing

- [ ] **EOS portal setup**: Epic portal product and Steam provider so Steam login and invites work through EOS.
- [ ] **First beta release** (code side done: CHANGELOG "First beta release"), **R2 publishing**: upload the engine, Manager and tool zips (Windows and Linux) to GitHub Releases and publish `index.json`; the user picks which repo holds the index (`MealKit-Releases` or `MealKit-Modules`). This is the beta release itself. Also publishing a Linux Manager zip.
- [ ] **GitHub settings check**: DCO app, branch protection on `main` (CI must pass; with a second person also "Require review from Code Owners", `.github/CODEOWNERS`), Discussions in `MealKit`, private vulnerability reporting, secret scanning, Dependabot alerts, topics, Pages source Actions for `MealKit-Modules`, the org `.github` repo pushed.
- [ ] **Push the remaining local commits** (after the user runs full `tools\check.ps1`), and the first run of the new CI job `linux-frontend` on GitHub.
- [ ] **Read the Docs** for `MealKit-Docs` and the **Windows on ARM CI runner** (both waited on publication).
- [ ] **A code signing certificate for Windows** (`docs/ROADMAP.md` HUB5): bought or applied for by the user; without it the Manager and tool installers show a SmartScreen warning.
- [ ] **Sponsorship** (the user is looking into it): `FUNDING.yml` in the org `.github` repo once decided. GitHub Sponsors pays out to South Korea (Stripe, W-8BEN); Open Source Collective needs about 100 stars; taxes to check first.
- [ ] **Consoles** (Xbox, PlayStation, Switch): registration in each developer program and dev kits. Code goes in a private repo (NDA).
- [ ] **A Penpot designer**: redraw the default screens in Penpot and export to `art/ui/` (was ROADMAP "Game screen UI part 3"; screens are otherwise edited in MkUI Designer; Penpot sources are saved by hand, DECISIONS 2026-10-20); also check state variants and per-token-set themes in real Penpot.

## A person looking at or clicking something

- [ ] **Windows: Stop and the time limit in MkQA, and starting MealKit-MCP** (CHANGELOG "Four suite tool fixes"): [Stop] during mp_test ends every game window (`taskkill /T`), and the MCP server answers from a folder with a space in its path. The code was only compiled or read on Linux.
- [ ] **Windows: MealKit-MCP from the Manager, and a co-edit session on two PCs** (CHANGELOG "Co-edit without lost work, MealKit-MCP in the Manager"; the first after the next tool release): install it on the [Tools] page, [Copy Command], paste it in a terminal and ask Claude Code for the project. Host in MkRender on the LAN, paint, join late from the other PC and see the same ground; five wrong tokens shut that PC out for a minute.
- [ ] **An AI agent editing files, on Windows** (changelog "AI agents change project files"): with a scene open in MkRender and MkEditor, ask Claude Code through MealKit-MCP to move an object, look at the preview, let it write, see the windows follow, and take it back.
- [ ] **An AI agent with pictures and tests, on Windows** (changelog "AI agents see pictures and write tests"): in Claude Code, through MealKit-MCP, ask for a picture of a scene, let it open a bug report in MkEditor, let it write and run a test of it, and press Esc during a long test run: no game window or process stays behind.
- [ ] **Renaming an asset, on Windows** (changelog "Find an asset and rename it everywhere"): with a scene open in MkRender and the project in MkEditor, rename a model that the scene uses from **Assets** in one of them, see both windows follow, build and play, and take it back with **Edit > Undo Asset Rename**.
- [ ] **Drag a `gizmo=radius` handle by hand** in MkRender.
- [ ] **MkRender after a crash and clicking, by hand on Windows** (RD0): end it in the Task Manager with unsaved edits and painted terrain, start it again and recover; click through a doorway and on an animated character.
- [ ] **MkRender RD1 to RD4 by hand on Windows (DX12)** (CHANGELOG "MkRender: the view matches the game"): a scene of FuseTag beside the running game: same shadows, fog and detail levels? Change a prefab and see its instances follow; drag with V and N held; the four pictures of Side Views on a slow graphics card; a spot light with a cookie; walk through a post area; does the time of day look natural from dawn to night?
- [ ] **A game crash in MkQA on Windows and macOS** (CHANGELOG "MkQA: call stacks, triage"): export a game, run it twice with `--crash-at 60`, open the report in MkQA: it shows functions and lines. On Windows **Open Dump in Debugger** opens it in Visual Studio with symbols.
- [ ] **MkQA with a team** (same entry): point two PCs at one shared folder, send a report, set its status on one and see it on the other; delete a report and find it in the recycle bin (Windows, macOS); make an issue with **Open in Browser** and, with `gh` signed in, with **Make Issue**.
- [ ] **Crash report of a tool on Windows and macOS** (CHANGELOG "Shared parts for the tools"): crash MkFx or MkQA for real, start it again, click the notice: MkQA shows the report with its place, and on Windows `crash.dmp` opens in Visual Studio.
- [ ] **The shared editors by hand** (same entry): drag points, color keys and timeline keys in MkFx and MkUI, wire a Material Graph in MkRender, and change several objects at once in its inspector. Does it feel right, and are the names in the History panel understandable?
- [ ] **MkRender next to the editor at the same DPI** (TOOL_DESIGN section 6 item 7): compare the look of both windows, then the MkRender row of section 7.
- [ ] **MkRender hand editing checks and the Manager installing it** on Linux.
- [ ] **DX12 pixel inspector in the editor, by hand** (technical artist T2, `docs/CHANGELOG.md` "Pixel inspector in the editor"): click pixels in the editor on Windows and read the values. MkRender's own DX12 readback and shots pass (CHANGELOG "MkRender DX12 and Vulkan run on Windows").
- [ ] **Vulkan validation layer on the Linux machine** (needs `sudo apt install vulkan-validationlayers`): then `check.ps1 -Only render` runs "Vulkan validation layer (play)" and the look dev debug layer check with the layer on instead of SKIPping (CHANGELOG "check.ps1 on Linux").
- [ ] **D5's Accept button** hasn't been clicked in a check.
- [ ] **Listen to the Ogg-cooked sounds** (CHANGELOG "Shipped sound as Ogg Vorbis"): play an exported game, especially loops and music stems, at quality 5.
- [ ] **Listen to MkAudio 0.7 in a game** (CHANGELOG "MkAudio 0.7 in the engine"): the co-op sample's starting bell over the music (it ducks, the subtitle shows as long as it sounds), a second line waiting for the first, an echo or a compressor turned on for a bus in a real match, and MkAudio's **Profiler** watching a running game while sounds are dropped.
- [ ] **Listen to audio parameters in a game** (CHANGELOG "Audio parameters, states, curves and modulators"): a push in the co-op sample close by and across the field (muffled), and in MkAudio an LFO on the pitch, an ADSR that fades on stop and a parameter with a speed: no clicks or steps.
- [ ] **Listen to audio event structure in a game** (CHANGELOG "Audio event structure"): a push in the co-op sample (whoosh and thud as one hit), and in MkAudio a looping timeline at its seam, an event with start and end parts stopped early and late, and an ambience with `scatterMax` around the listener.
- [ ] **Hear edits in a real game** (CHANGELOG "Audio edits heard in the running game"): MkAudio next to a running match with "Hear edits before saving" on: does dragging a volume, a pitch or a trim feel direct and stay free of clicks and hitches; do muting, a loop region's seam and a clip that a DAW renders over click; does the game go back to the saved sound when MkAudio is closed or killed.
- [ ] **Listen to audio mixing** (CHANGELOG "Audio mixing"): in MkAudio each kind of effect at its default and at both ends, switched on and off while it plays (no clicks); a convolution with a real recording; the output presets headphones, TV and night on real headphones, a TV and quiet speakers (their numbers are first guesses); HDR in a fight with steps, guns and an explosion (does the quiet come back naturally); in the co-op sample, whether the short reverb on the effects suits the arena.
- [ ] **Listen to footsteps and beats** (CHANGELOG "Audio callbacks"): in the co-op sample, whether the steps are quiet enough with four players and fit the feet, and whether the goal beam widens on the beat you hear (also with Bluetooth headphones, which are late). The steps are about six a second at full run, and the hills are dirt and the deck at the goal is wood: are they told apart.
- [ ] **Listen to space** (CHANGELOG "Rooms, walls, surround and headphones"): a door opening while something sounds behind it, and walking through that door (no jump in place or volume); a wood and a concrete wall side by side; a big source close by and far away; 5.1 and 7.1 on real speakers (each direction from the right one, nothing in the subwoofer without `sub`) and switching the setting during music. When Steam Audio is in: front, back, above on headphones, and turning it on and off in a fight.
- [ ] **Listen to voices** (CHANGELOG "Dialogue and languages"): do the lips look right in two languages, do subtitles change in time with the words, changing the language while someone speaks, voices in an **exported** game in both languages (the cook rule), and one real text-to-speech program on Windows from MkAudio, with Korean text.
- [ ] **Listen to Opus, watch a loading screen** (CHANGELOG "Audio profiling, background banks, codecs"): voices at Opus 32 and effects at 64 and 96 kbit/s against Vorbis quality 5, with headphones, loops included; a loading bar that moves while `loadBankAsync` works, on an Android phone; a recording of half an hour while playing, then dragging the time bar in MkAudio.
- [ ] **Listen to sounds without files** (CHANGELOG "Sounds without files"): does the wind sound like wind, the engine at idle, at full load and while the revs rise, are the menu sounds pleasant; on speakers and headphones. In the co-op sample, whether the wind is quiet enough under the music. The arithmetic of a kind may change only until the first release.
- [ ] **Listen to music with sections** (CHANGELOG "Music with sections"): jumps on the bar and at the end of a section (no gap or click, also with Ogg files and in an exported game, where stems are Ogg quality 5), a fill, `land same` between two versions of a song, a random group over many loops, and whether the music under a stinger comes back naturally. On a slow disk: whether a jump with 8 stems makes a frame late.
- [ ] **Effects on Windows and a real graphics card** (CHANGELOG "Effects of the MkFx list"): MkFx's preview on DX12 next to the same effect in a game; an effect with `gpu yes` and 100,000 particles, its cost in [Debug] > [Cost]; smoke with `lit yes`, a distortion ring and a project shader; how strong 40 and 70 % of the particles look at the Low and Medium presets.
- [ ] **Effects on an Adreno 660 phone** (same entry; Galaxy M44): the sandbox starts, an effect with `lit yes` beside a point light, and one with `gpu yes`.
- [ ] **MkFx by hand** (same entry): dragging the timeline and the handles in the view, importing the frames of an animation, comparing with A, and an edit seen in a running match while the slider moves. Turn **Sound** on and hear whether it fits the moment of the effect.
- [ ] **MkUI by hand** (CHANGELOG "MkUI fixes: clicks on moving nodes"): click a button while an animation slides or turns it, in a game on DX12; put the Designer's preview beside the same screen in the game and compare a big soft shadow and an image with `brightness`; rename a theme color, press Ctrl+Z and Ctrl+Y; press **Take values** with a game whose rows have lists of their own.
- [ ] **Glass, layouts and the new timeline by hand** (changelog "MkUI: drawing, layout and motion"): a panel with `backdropBlur` and a menu with `blur` over a running game on DX12 and on an integrated card, with their cost in [Debug] > [Cost]; two fingers on two buttons on an Android phone, and whether `at device` tells a phone from a tablet; a tree, a table and a minimap with a gamepad; dragging bars, actions and path points in the Timeline.
- [ ] **[Debug] > [Cost] page by hand** (CHANGELOG "Technical artist T5"): open it in the editor, run A against B on a project and check the table, colors and the different-GPU warning.
- [ ] **A screenshot or play GIF for the README** (`MkEditor --capture`): the user picks the shot. A **short demo video**: 4 players and 8,000 physics boxes on integrated graphics.

## Clean machines

- [ ] **Manager jobs by hand on Windows** (HUB0): drag a project folder and a `mealkit.project` file into the window; stop and resume an engine install, a [Get Game...] with big files and a [Sync]; look at the window at 75 % and 200 %. On Arch Linux: `makepkg -si` in `packaging/aur/mealkit-manager-bin`, then push it to the AUR.
- [ ] **The key that signs the release index** (HUB1): `pwsh -File tools/release_index.ps1 -NewKey <file outside the repositories>`; the file's text goes into MealKit-Releases as the secret `MEALKIT_INDEX_KEY`, the printed public key into `$indexKeys` in MkManager `scripts/install.ps1`. Release a signed index first, then the Manager that checks it. Keep the file somewhere safe: a new key needs a new Manager. Until then the index is read without a check.
- [ ] **Manager features by hand** (HUB1 to HUB4): on Windows go back a tool version, remove an installed engine, archive and duplicate a project, change its engine, export it for Windows. On Linux the real downloads of the Android SDK and the JDK (tried only against a made-up server) with an `AndroidExport` after them, and the compiler install that asks for the password in a window of the desktop.
- [ ] **A preview release, once** (HUB1): MealKit-Releases > Actions > Release with channel `preview`, look at it with [Get preview versions] on, then the same with `promote`.
- [ ] **First-run check on a clean Windows PC and a clean Linux PC**: build from source, new project, run, export. Includes a run of the Manager with a real engine package on a clean Linux machine and the clean machine's libraries.
- [ ] **D1 on a real PC without Visual Studio, and on a network share** (designer independence); the engine and editor binaries are still copied by hand until R2.

## Decisions only the user can make

- [ ] **Open design questions** the roadmap leaves for the user: R3 free camera shipping or dev-only; R4 where dialogue state lives; R1 Git LFS default; A1/A2 open questions.
- [ ] **Outside feedback** on the contracts (`docs/CONTRACTS.md`) and the first-run experience: needs people other than the user.
- [ ] **When to start** each tool-suite split.
- [ ] **Scope of the suite tools** (`docs/ROADMAP.md` "Suite tools at commercial level", the lines marked "row first"): lightmaps in MkRender although Blender bakes them, a temporal upscaler, light and high contrast themes, release channels.
- [ ] **Whether to publish MkRender as a product of its own.**

## Deferred features (`docs/ROADMAP.md` "Deferred features, now planned", 2026-12-02)

What the planned items need from a person. The code side stays in `ROADMAP.md`.

- [ ] **Voice chat (#3)**: the Steam and EOS voice paths (written, never run), a two-PC call with real microphones (echo, push-to-talk, latency by ear), the Android `RECORD_AUDIO` permission prompt on the phone (first start asks, allow turns the microphone on within a second, refuse stays listen-only; the APK build has never run with the new Java methods), a Steam and an EOS call between two accounts, and the browser microphone prompt. Agents check the codec, the jitter buffer and the hashes with the loopback test.
- [ ] **D3D12MA (#6), Forward+ (#9: `mkrender_compute` and `mkrender_golden` pass on DX12 and Vulkan, Windows, 2026-12-20; left: `sandbox --benchmark 10` with `forwardPlus On` (or the default `Auto`) in `mealkit.project` on a scene with 100+ lights, off against on, and read the `lightcull` row), GPU-driven rendering (#10), mesh shaders (#12), ray tracing (#13)**: the DX12 side is written on Linux, so each needs a Windows build and run; ray tracing and mesh shaders also need a GPU that supports them (DXR, mesh shader tier).
- [ ] **Basis / KTX2 or ASTC (#7)**: the Galaxy M44 for the measurement that picks the format.
- [ ] **Account servers (#26)**: a machine to host Nakama (or a PlayFab account), and the decision which one comes first.
- [ ] **Module market (#27)**: GitHub OAuth app and Pages/Releases settings under the user's account.
- [ ] **Figma plugin (#29)**: a Figma account to test and publish the plugin.
- [ ] **Rollback netcode (#24), server verification (#25)**: two PCs with a real lag link for the feel of rollback and for a replay upload to a real verifier.
- [ ] **Scripting and fixed-point (#31, #32)**: each needs its DECISIONS row decided with the user first (how the ECS structure and determinism are kept).

## Blocked on a decision, an account or a device (code work waiting)

Once the blocker above is resolved, move the item back to `docs/ROADMAP.md`.

- [ ] **Multiplayer modes** (Relay) with the lobby browser and quick match (E3) and spectator slots (E4): Relay and the lobby browser need EOS and two PCs. Dedicated is done (`docs/CHANGELOG.md` "Dedicated server").
- [ ] **Gamepad rumble (E2)**: not written yet (no rumble code in the engine); needs a real pad to check.
- [ ] R3. **Free camera in replays** (M). Input replays and a spectator camera mode (`Free` in `scene/Scene.h`) exist, so this may be mostly connecting them, plus hiding the UI and stepping time. For trailers, screenshots and QA; E4's spectators can reuse the camera. Open: shipping exe, editor or both; photo mode for players or dev-only?
- [ ] R4. **Where dialogue state lives** (S): the `dialogue` module 0.2.0 is already written and keeps the conversation state in the simulation (integers in `WorldState`, `.dialogue` files in the content hash; `module-dialogue/docs/index.md`), but no `docs/DECISIONS.md` row records that choice. Confirm it with the user and record it.
