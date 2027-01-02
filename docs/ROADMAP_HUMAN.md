# Work that needs a person

Items from `docs/ROADMAP.md` that an agent cannot finish alone: a real device, an account or registration, a person looking at a screen, a clean PC, a decision or sign-off only the user can give, or publishing. They were moved here on 2026-11-23 and 2026-11-24 (with the code work they block) so `ROADMAP.md` lists only what can be built and checked without one. When one is done, remove it here and put the result in `docs/CHANGELOG.md`; if it unblocks code work, add that work back to `ROADMAP.md`.

Each line says **what is needed** (device, account, eyes, clean PC, decision) and which ROADMAP item it belongs to.

## 1.0 checklist: what needs you (2027-01-01)

The lines 1.0 waits for that an agent can't finish alone. The others are in `docs/ROADMAP.md` "1.0 checklist". The details of each check are in the sections below.

- [ ] U1. **Windows PC with a real graphics card**: the list in "Building and testing on the user's Windows PC" passes with the 1.0 candidate, and the default preset's frame time is measured again (last: 2026-10-27).
- [ ] U2. **By hand and by ear**: the small game or the tutorial's game played to the end with keyboard, mouse and a gamepad, with sound and rumble.
- [ ] U3. **Internet play over Epic Online Services: a match with a second Windows PC** (M4; you chose Epic on 2027-01-02 and test this later). On your Windows PC the test game already logs in to Epic and opens a room with a code; nobody has joined from a second PC yet. The match on 2027-01-01 went through Radmin VPN, so it doesn't count here.
  - **You need**: a second Windows PC on another internet line (a friend's, or a laptop on a phone's hotspot). Two games on one PC don't work, they are the same Epic user. Nothing to do in Epic's portal. About 20 minutes.
  - **The game**: `D:\02_Work\02_MealKit\pc-test\eos-try\EpicTry-windows.zip` on your PC (engine 0.9.125). Your Epic values are inside the game, so give it only to someone you trust. Keep the folder `eos-try` until the test is done.
  1. Copy the zip to the second PC. Unpack the same zip on both: both need exactly the same game.
  2. Turn Radmin VPN off on both PCs.
  3. Start `EpicTry.exe` on both. On your PC: press a key on the title screen, then **온라인으로 하기** (Play online). It can take a few seconds to appear. If it doesn't, start `EpicTry.exe --steam` from a command prompt, which opens the room directly.
  4. Read out the six-digit code from the lobby. Second PC: type it in the join screen (or start `EpicTry.exe --steam-join <code>`).
  5. Note the ping in the lobby, play a few minutes, then leave on your PC: the other player should go on as host.
  6. If you have time: one session of more than an hour, because Epic's login is renewed after about that long.
  - **Passes when** the second PC gets in by the code, with no VPN and no router setting, and the match runs without "desync". Write down: did it work, the ping, whether Windows showed a firewall prompt, and any message on the screen. If it fails, tell Claude at which step; the game's log on both PCs helps.
  - **Afterwards**: Claude can delete `pc-test\eos-try`, which holds a copy of your `credentials.txt`.
  - To try it in your own game instead: the manual, "Epic Online Services".
- [ ] U4. **Outside testers**: at least three people who have never seen MealKit install the published release and follow the tutorial without help; what stopped them is fixed.
- [ ] U5. **Programmer friends' feedback** on ease of use, reported to Claude.
- [ ] U6. **Clean machines**: install with the Manager, make, build, play and export a game on a Windows PC and a Linux PC that never had the source.
- [x] U7. **Platforms**: Windows and Linux are the finished ones at 1.0; macOS, browser, Android and iOS are labeled experimental (2027-01-01).
- [ ] U8. **Windows code signing**: get a certificate, or decide to ship with the SmartScreen warning.
- [ ] U9. **GitHub**: turn on private vulnerability reporting for `MealKit` (off on 2027-01-01; `SECURITY.md`).
- [ ] U10. **Promotion**: record the video and screenshots on a real graphics card, approve the website and texts.
- [ ] U11. **The yes** for the official release.

## Building and testing on the user's Windows PC (2026-12-31)

Since 2026-12-31 changes are only compiled on Linux while features are written, and drawn at most by a software renderer. Nothing in the list below has run on Windows with a real graphics card. The PC gives us that, and may build faster than the cloud.

**What you set up, once**

- [ ] Windows 10 or 11 with a graphics card that supports DirectX 12, its newest driver, and about 100 GB free (an estimate: engine and tool build trees, samples, exports).
- [ ] **Visual Studio 2022** or its Build Tools, with "Desktop development with C++" (it brings the Windows SDK and CMake), and **Git for Windows**. Turn on **Developer Mode** in Windows for the DirectX 12 debug layer's optional parts, and install "Graphics Tools" under Optional features.
- [ ] A short folder without spaces, such as `C:\MealKit`, with MealKit, MkRender, MkFx, MkUI, MkAudio, MkQA, MkManager, MkKit, MealKit-Contract and MealKit-Docs cloned side by side.
- [ ] The **Claude desktop app**, signed in: Settings > Claude Code > Remote Control on, then **Add folder** with that folder. Claude asks for your approval before it starts there.
- [ ] Keep the PC on, signed in and not asleep while Claude works on it (Settings > System > Power: never sleep when plugged in).

**What Claude then runs there**

- [ ] `build.bat`, `build.bat Editor`, then `tools\check.ps1` in full (DX12 and Vulkan pictures, multiplayer, exports), and every tool's `ctest`.
  - 2027-01-02, engine 0.9.125 as a package, integrated graphics: `check.ps1` found no engine fault, four faults in the checks are fixed (`docs/changelog/2027-01-02-windows-pc-checks.md`). Left: RenderDoc, Blender and `upgrade` (skipped there), the Vulkan editor (a package can't build it), the tools' `ctest`, any stronger card.
- [ ] MkRender's pictures on the real card on DX12 and Vulkan against the approved ones, and `--benchmark` times on it.
- [ ] **Speed on the real card** (changelog "Faster frames, start and input"): `sandbox`, `coop` and `racing` with `--benchmark` on DX12 and Vulkan, before (engine 0.9.95) and after: average, 1% worst, `gpu`, `cpu`, `shadow`. Update "Performance targets" in `docs/ROADMAP.md` and `engine/tests/perf/baseline.txt`. Time the first and second start (`load`) on DX12: pipelines are built on several cores now.
  - DX12 part done on 2027-01-01, integrated graphics only (Core Ultra 5 125U, Intel(R) Graphics, 1280×720, vsync off): `docs/changelog/2027-01-01-small-shader-variants.md`. Vulkan done on 2027-01-02, same PC: `docs/changelog/2027-01-02-windows-pc-checks.md`. Left: any stronger card.
- **Lines below that need a person**, not only the PC: moving pictures (shimmering shadow edges, exposure, ghosts), sound (MkAudio's effects, the game with sound), feel (input delay, camera, gamepad and rumble), clicking through the tools' windows, and a match between two PCs. Claude can do the builds, `check.ps1`, still pictures, speed and exports.
- [ ] The builds the cloud can't make: the `MEALKIT_SANITIZE` build with MSVC, MkUI with `MKUI_HARFBUZZ` under MSVC.

**Merged on 2026-12-31, never run on Windows or a real graphics card**

- [ ] **Light and materials** (MkRender 0.41.0): physical shading, four shadow cascades, automatic exposure, the procedural sky. All are off by default: turn each on, on DX12. Do shadow edges shimmer while walking, does exposure settle without pumping, does the sky light the scene from dawn to night?
- [ ] **Upscaling and reflections** (0.43.0): `upscaler` at `Edge` and `Temporal` while moving (ghosts, flicker), reflection probes fading with `probeBlendDistance`.
- [ ] **Area lights, occlusion culling, probe light that leaks less** (0.46.0): their DX12 shaders compile and MkRender's tests pass on GitHub's Windows machines, which have no graphics card, so nobody has seen them drawn there. Place an area light and an occluder with MkRender's **Add** and play the scene: is the light a glowing rectangle, does anything vanish at the edge of a wall, does light still come through walls?
- [ ] **Dynamic global illumination** (MkRender 0.73.0, project setting `dynamicGi`, off by default): only drawn by a software renderer so far. On DX12 and Vulkan, with `--benchmark` in `sandbox` and `coop`: the frame time with it off, on and standing still, on with something moving all the time, and on while a lamp flickers; the seconds after a level starts until the light settles; graphics memory (about 40 MB more expected). By eye: does light pop while walking or turning, does a door that opens light the room smoothly, does light come through walls? If the integrated graphics can't hold it, `probeGiPerFrame` 1 and fewer probes lit per frame are the first things to try.
  - Off and on measured on 2027-01-02 with integrated graphics (`docs/changelog/2027-01-02-windows-pc-checks.md`), 51 MB more graphics memory on DX12. Left: a flickering lamp, the time until the light settles, the look by eye, any stronger card.
- [ ] **Flat particles, size and color by speed** (MkFx 0.15.0 and 0.16.0): a ring with **Facing** at `Flat`, on the ground and on a slope, on DX12.
- [ ] **Multiplayer after the hardening** (session 0.1.10, physics 0.6.1, net 0.1.17): join a running match late, between two PCs.
- [ ] **A game in the browser** (`tools\build.ps1 -Project . -Config WebExport` runs on Linux; then `tools/serve_web.py`): open the co-op sample in Chrome on the PC and play a match, with soft sun shadows on. In the cloud the export builds and the game starts and runs, but Chrome's software graphics stop at the first picture ("Local variable exceeds stack size limit"), so only MkRender's test pictures on the same backend were compared.
- [ ] **Input delay and the background** (engine after 0.9.95): with vsync on and the graphics card busy, does turning the camera feel at least as direct as before? Switch to another window: the graphics card's load in the Task Manager falls, and a match with a friend goes on. Leave MkAudio, MkQA and the Manager open untouched: near no load, and the first click reacts at once. Do small, far characters move smoothly enough?
- [ ] **The sample level** with all of it on: frame time in [Debug] > [Cost].
- [ ] **Cutscenes and combos on a timeline by hand** (changelog "Cutscenes on a timeline"): make a small scene with two characters, a voice line, an effect and subtitles in MkRender, hear and see it in the game with sound on, and change a combo in the Moves window while playing. Is anything hard to find?
- [ ] **The scene editor by hand**: Animation and Cutscene windows, blockout stairs and rooms, placing along a path, collision shapes per model, a material per object, the terrain hole brush, Look Dev comparing two looks.
- [ ] **Object glow, import settings, project settings, merging a scene** (MkRender 0.47.0 to 0.50.0): how strong the glow is with bloom, a model's scale and texture size in the game, each graphics setting from the panel, two people's changes merged with the Git driver.
- [ ] **Decals, light volumes, terrain holes, a material per object, attach points in a game** (engine 0.9.84): place each in MkRender, play, and compare the two pictures on DX12. Walk over a terrain hole: do you fall through? Look at a decal on a slope and from a flat angle.
- [ ] **MkManager 0.17.0**: import a folder of games, own templates, Play, engine verify and repair.
- [ ] **MkQA 0.15.0 to 0.17.0**: `--schedule` with the Task Scheduler, build first, `--bisect`, hitches of a real game. (`--coverage` is for Linux and macOS.)
- [ ] **MkUI 0.40.0 to 0.43.0**: editing words on the preview, screen tabs, live pictures and particles in a screen.
- [ ] **MkAudio 0.26.0 to 0.28.0**: listen to filter, gate, phaser, crusher, the parametric and multiband effects, VCA faders and events inside events, for clicks and steps.

**The small game, Last Lantern (made 2026-12-31 to find what blocks a game maker)**

- [ ] Play it from title screen to ending with keyboard, mouse and a gamepad on a real graphics card, **with sound**. In the cloud an autopilot finishes it, menus and dialogue were tried with a keyboard, and nothing has been heard. Judge the walking and camera feel, how dark the dusk is, and whether 5 to 10 minutes holds up.
- [ ] Export it on Windows (`build.bat Export`) and run the exported folder on the PC.

Older Windows and graphics card checks are in the sections below. A release waits for green Linux, Windows and Mac tests; the scheduled ones are approved in advance (`docs/ROADMAP.md` "Versions").

## iOS on the user's Mac mini (2027-01-01)

The Simulator needs no iPhone and no Apple account. It shows whether a game starts, draws, lays out its screens and takes touches. It can't show speed, heat, memory limits or how touch feels, because it runs on the Mac's own processor and graphics, and it draws with the browser's graphics (WebGPU), not with the Vulkan of a real device.

**What you set up, once**

- [x] **Xcode** from the App Store, started once, with its iOS Simulator (Xcode > Settings > Components).
- [x] The **Vulkan SDK** for macOS (vulkan.lunarg.com), and with Homebrew: `brew install cmake ninja powershell`.

**What you do, or Claude over Remote Control**

- [ ] `pwsh tools/ios_simulator.ps1` in the engine's folder, and with `-Device iPad`. The sandbox starts, draws and takes taps on a simulated iPhone 17 (2027-01-01). Two fingers work, and a match goes on after leaving the app and coming back, also as the host (2027-01-02). Still to see: the home gesture itself (so far another app was opened), and Korean typed into a text field.
- [x] `pwsh tools/ios_simulator.ps1 -Game coop`, and a match with a second player (an iPad in the Simulator, 2027-01-02).
- [ ] On the Mac itself: F1, F2 and typing in the console of a development build (`build/macos/Release/bin/coop`). Claude can't press keys there.

**What needs an iPhone or iPad** (probably an iPhone 11 or newer, for the GPU features the engine uses; nobody has checked the lower limit)

- [ ] A free Apple Account is enough to put a game on your own device through Xcode; it stops starting after 7 days and has to be installed again. Build it with `build.ps1 -Config IosExport` and the signing values in MealKit-Docs "Building and shipping".
- [ ] On the device: frame time, heat after 15 minutes, memory, touch, a gamepad, sound after a phone call, the microphone question, a match on Wi-Fi against the PC. Leave the app in that match for 3 and for 15 seconds: the PC waits 5 seconds, plays on, and the phone is back in its place by itself; no sound while it is away. Change from Wi-Fi to mobile data in a match over the internet. In a build made with `MEALKIT_PHONE_DEBUG_UI=1`, four fingers show the debug bar.

**What needs a decision**

- [ ] TestFlight and the App Store need the paid Apple Developer Program. Nothing before that does. The export makes the signed `.ipa` and its privacy manifest; nobody has signed or uploaded one.
- [ ] Rooms over Epic's service on iPhone need Epic's iOS SDK, downloaded from your Epic developer portal. Without it the rooms of a relay server (`game.relayNativeUrl`) are there.

## Live edits (2026-12-30)

- [ ] **Eyes and ears on Windows**: with a game running, change a screen in the MkUI Designer and an effect in MkFx without saving; both show within a second, and go back when the tool closes.

## Hardware (devices the user has to own and run on)

- [ ] **Intel↔AMD determinism run**: not run yet (assumed passed, 2026-10-18). (The minimum spec PC re-measurement is gone: no minimum spec since `docs/DECISIONS.md` 2026-11-25; costs are measured on the reference PC.)
- [ ] **A real gamepad**: XInput is untested with a pad; gamepad rumble is written (changelog "Gamepad rumble") and has never run on a pad: on Windows and Linux, does a push or a fall in `sandbox` rumble, does it stop at once on Alt+Tab, pause and the setting at 0?
- [ ] **Real Steam connection tests** (assumed passed, 2026-10-18), **PIX capture** (code only).
- [ ] **Steam login on Linux** (Linux editor, `docs/CHANGELOG.md` "Linux editor").
- [ ] **Cross-platform determinism between real devices**: Windows ↔ Linux/Steam Deck, Windows ↔ macOS ARM64 with `mp_test.ps1 -Peer host|join -Remote <address>`; record the results, then merge the passing groups. Windows ↔ Linux can start now that the Linux game exe exists. If it fails: start "Fixed-point gameplay math" (`docs/ROADMAP.md` "Deferred features, now planned" #32) earlier.
- [ ] **Crossplay**: a Windows ↔ Linux/macOS match over EOS on real devices.
- [ ] **A Mac** for the macOS editor and Metal backend (stage 5); signing and notarization need an Apple developer account. The Vulkan 1.1 path (CHANGELOG "Android") makes MoltenVK an option before Metal.
- [ ] **Gamepad on macOS and Android** (CHANGELOG "Gamepads on macOS and Android"; written without a Mac, a device or the NDK, macOS builds on GitHub's Macs, Android compiled 2027-01-02): build both, then check on a real pad that the buttons, sticks, triggers and d-pad reach the game. macOS: Xbox, PlayStation and Switch Pro pads. Android: a Bluetooth pad (its right stick and triggers come on different axes by brand), and that an A press doesn't also act as a touch or system key.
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

- [ ] **Native speakers read the translations** (2027-01-01): Japanese, Simplified Chinese, Traditional Chinese, Spanish, French, German and Brazilian Portuguese are machine translated. One person per language goes through the editor, one Mk tool, a sample game's menus and "Getting started" in the manual, and notes what reads wrong.
- [ ] **Manual sites in the new languages**: the pages build, but each language is published only after it has its own Read the Docs translation project (ja, zh_CN, zh_TW, es, fr, de, pt_BR). Then the language menu in `MealKit-Docs/conf.py` gets its links.

- [ ] **Windows: the first hour with an installed engine** (changelog "The first hour with an installed engine"; done on Linux with software rendering only): install with the Manager, make a game from Arena, build, play, export and run it from another folder. On Windows in English the game starts in English, in Korean in Korean; the water in `scenes/water.scene` shows after the first build without a restart.
- [ ] **Windows: Stop and the time limit in MkQA, and starting MealKit-MCP** (CHANGELOG "Four suite tool fixes"): [Stop] during mp_test ends every game window (`taskkill /T`), and the MCP server answers from a folder with a space in its path. The code was only compiled or read on Linux.
- [ ] **Windows: MealKit-MCP from the Manager, and a co-edit session on two PCs** (CHANGELOG "Co-edit without lost work, MealKit-MCP in the Manager"; the first after the next tool release): install it on the [Tools] page, [Copy Command], paste it in a terminal and ask Claude Code for the project. Host in MkRender on the LAN, paint, join late from the other PC and see the same ground; five wrong tokens shut that PC out for a minute.
- [ ] **An AI agent editing files, on Windows** (changelog "AI agents change project files"): with a scene open in MkRender and MkEditor, ask Claude Code through MealKit-MCP to move an object, look at the preview, let it write, see the windows follow, and take it back.
- [ ] **An AI agent with pictures and tests, on Windows** (changelog "AI agents see pictures and write tests"): in Claude Code, through MealKit-MCP, ask for a picture of a scene, let it open a bug report in MkEditor, let it write and run a test of it, and press Esc during a long test run: no game window or process stays behind.
- [ ] **A designer makes a game without code** (changelog "Games without writing code"): someone who doesn't program follows the manual's "Composing a game from modules" in a project from the arena template: change numbers while playing, press a fix button, write a conversation with a choice that does something, compare two tunings on the Balance page. Note where they get stuck.
- [ ] **Renaming an asset, on Windows** (changelog "Find an asset and rename it everywhere"): with a scene open in MkRender and the project in MkEditor, rename a model that the scene uses from **Assets** in one of them, see both windows follow, build and play, and take it back with **Edit > Undo Asset Rename**.
- [ ] **Split screen with gamepads, on Windows** (changelog "Several players on one PC"): in the co-op sample choose 2, then 4 players in the lobby, with one gamepad and with more, unplug one while playing, and open the pause screen from a gamepad. Is the picture smooth enough with four views, and is the sound right for both players?
- [ ] **HDR on a real screen, on Windows** (changelog "Spoken menus, a safer chat, HDR screens"): with HDR on in Windows, the co-op sample's display settings have HDR. Turn it on: is white as bright as before, do the sun and lamps shine, is the interface readable, and is a screenshot a normal picture? Move the window to a screen without HDR and back.
- [ ] **Menus read aloud, on Windows, macOS and Android** (same entry): turn on "Read menus aloud" in the co-op sample and go through the menus with eyes closed, in Korean and in English. Is anything missing or said too often? With Narrator or VoiceOver running before a first start, it should be on already.
- [ ] **Blocking and reporting with two people** (same entry): block someone who talks and writes, restart, meet again under another name. In a lobby over Epic, does a report show up in the portal?
- [ ] **Drag a `gizmo=radius` handle by hand** in MkRender.
- [ ] **MkRender after a crash and clicking, by hand on Windows** (RD0): end it in the Task Manager with unsaved edits and painted terrain, start it again and recover; click through a doorway and on an animated character.
- [ ] **MkRender RD1 to RD4 by hand on Windows (DX12)** (CHANGELOG "MkRender: the view matches the game"): a scene of FuseTag beside the running game: same shadows, fog and detail levels? Change a prefab and see its instances follow; drag with V and N held; the four pictures of Side Views on a slow graphics card; a spot light with a cookie; walk through a post area; does the time of day look natural from dawn to night?
- [ ] **A game crash in MkQA on Windows and macOS** (CHANGELOG "MkQA: call stacks, triage"): export a game, run it twice with `--crash-at 60`, open the report in MkQA: it shows functions and lines. On Windows **Open Dump in Debugger** opens it in Visual Studio with symbols.
- [ ] **MkQA with a team** (same entry): point two PCs at one shared folder, send a report, set its status on one and see it on the other; delete a report and find it in the recycle bin (Windows, macOS); make an issue with **Open in Browser** and, with `gh` signed in, with **Make Issue**.
- [ ] **Performance and picture tests in MkQA on Windows** (CHANGELOG "Performance, picture and desync tests"): on a PC with a real graphics card run the sandbox with a `qa/performance.txt` twice; are the numbers of the two runs close enough for the 20% limit? Add a shot of the game and one of a scene with **New Test...**, approve them, change a color in the scene and look at the difference and the slider.
- [ ] **Crash report of a tool on Windows and macOS** (CHANGELOG "Shared parts for the tools"): crash MkFx or MkQA for real, start it again, click the notice: MkQA shows the report with its place, and on Windows `crash.dmp` opens in Visual Studio.
- [ ] **The shared editors by hand** (same entry): drag points, color keys and timeline keys in MkFx and MkUI, wire a Material Graph in MkRender, and change several objects at once in its inspector. Does it feel right, and are the names in the History panel understandable?
- [ ] **MkRender next to the editor at the same DPI** (TOOL_DESIGN section 6 item 7): compare the look of both windows, then the MkRender row of section 7.
- [ ] **MkRender hand editing checks and the Manager installing it** on Linux.
- [ ] **DX12 pixel inspector in the editor, by hand** (technical artist T2, `docs/CHANGELOG.md` "Pixel inspector in the editor"): click pixels in the editor on Windows and read the values. MkRender's own DX12 readback and shots pass (CHANGELOG "MkRender DX12 and Vulkan run on Windows").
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
- [ ] **Drive a car** (CHANGELOG "Quests and vehicles"): the `sandbox` sample: E next to a buggy (one among the boxes near the start, one on the free track at the south edge with a jump pad), with keyboard and gamepad, also as two players: do steering, braking and handbrake drifts feel right with the sample's numbers, is the camera behind the car comfortable, and does the engine sound fit. Then the module's own numbers in its demo ([Modules] > vehicle > Demo).
- [ ] **Drive a race** (`sample-racing`, or New Project > Racing): with keyboard and gamepad, each of the three vehicles: do the steering and the speed feel right, are the computer drivers a fair match, and is the chase camera comfortable.
- [ ] **Effects on Windows and a real graphics card** (CHANGELOG "Effects of the MkFx list"): MkFx's preview on DX12 next to the same effect in a game; an effect with `gpu yes` and 100,000 particles, its cost in [Debug] > [Cost]; smoke with `lit yes`, a distortion ring and a project shader; how strong 40 and 70 % of the particles look at the Low and Medium presets.
- [ ] **Effects on an Adreno 660 phone** (same entry; Galaxy M44): the sandbox starts, an effect with `lit yes` beside a point light, and one with `gpu yes`.
- [ ] **MkFx by hand** (same entry): dragging the timeline and the handles in the view, importing the frames of an animation, comparing with A, and an edit seen in a running match while the slider moves. Turn **Sound** on and hear whether it fits the moment of the effect.
- [ ] **MkUI by hand** (CHANGELOG "MkUI fixes: clicks on moving nodes"): click a button while an animation slides or turns it, in a game on DX12; put the Designer's preview beside the same screen in the game and compare a big soft shadow and an image with `brightness`; rename a theme color, press Ctrl+Z and Ctrl+Y; press **Take values** with a game whose rows have lists of their own.
- [ ] **Glass, layouts and the new timeline by hand** (changelog "MkUI: drawing, layout and motion"): a panel with `backdropBlur` and a menu with `blur` over a running game on DX12 and on an integrated card, with their cost in [Debug] > [Cost]; two fingers on two buttons on an Android phone, and whether `at device` tells a phone from a tablet; a tree, a table and a minimap with a gamepad; dragging bars, actions and path points in the Timeline.
- [ ] **[Debug] > [Cost] page by hand** (CHANGELOG "Technical artist T5"): open it in the editor, run A against B on a project and check the table, colors and the different-GPU warning.
- [ ] **A screenshot or play GIF for the README** (`MkEditor --capture`): the user picks the shot. A **short demo video**: 4 players and 8,000 physics boxes on integrated graphics.
- [ ] **MkUI 0.38.0 (MUI4 to MUI7)**: in the co-op sample, buttons click and a disabled one gives the back sound, and neither is too loud or too often. In the Designer: record a test by clicking through a screen, drag a guide out of a ruler, hide and lock a node in the Tree, drag a picture out of Assets, and with the game running turn on "Show unsaved edits in the game" and watch it follow.


## Clean machines

- [ ] **Manager jobs by hand on Windows** (HUB0): drag a project folder and a `mealkit.project` file into the window; stop and resume an engine install, a [Get Game...] with big files and a [Sync]; look at the window at 75 % and 200 %. Once a version after 0.14.0 is out: leave 0.14.0 open for a minute, close it, open it again, and it is the new one (changelog "MkManager updates itself"). On Arch Linux: `makepkg -si` in `packaging/aur/mealkit-manager-bin`, then push it to the AUR.
- [ ] **Manager features by hand** (HUB1 to HUB4): on Windows go back a tool version, remove an installed engine, archive and duplicate a project, change its engine, export it for Windows. On Linux the real downloads of the Android SDK and the JDK (tried only against a made-up server) with an `AndroidExport` after them, and the compiler install that asks for the password in a window of the desktop.
- [ ] **Try a preview before it becomes everyone's** (HUB1): with [Get preview versions] on, between the 1st and the 15th. A serious fault holds the release back.
- [ ] **First-run check on a clean Windows PC and a clean Linux PC**: build from source, new project, run, export. Includes a run of the Manager with a real engine package on a clean Linux machine and the clean machine's libraries.
- [ ] **D1 on a real PC without Visual Studio, and on a network share** (designer independence); the engine and editor binaries are still copied by hand until R2.

## Decisions only the user can make

- [ ] **Open design questions** the roadmap leaves for the user: R1 Git LFS default; A1/A2 open questions.
- [ ] **Outside feedback** on the contracts (`docs/CONTRACTS.md`) and the first-run experience: needs people other than the user.
- [ ] **When to start** each tool-suite split.
- [ ] **Scope of the suite tools** (`docs/ROADMAP.md` "Suite tools at commercial level", the lines marked "row first"): lightmaps in MkRender although Blender bakes them, a temporal upscaler, light and high contrast themes, release channels.
- [ ] **Whether to publish MkRender as a product of its own.**

## Deferred features (`docs/ROADMAP.md` "Deferred features, now planned", 2026-12-02)

What the planned items need from a person. The code side stays in `ROADMAP.md`.

- [ ] **Voice chat (#3)**: the Steam and EOS voice paths (written, never run), a two-PC call with real microphones (echo, push-to-talk, latency by ear), the Android `RECORD_AUDIO` permission prompt on the phone (first start asks, allow turns the microphone on within a second, refuse stays listen-only; the APK builds and starts with the new Java methods, the prompt itself was never answered), a Steam and an EOS call between two accounts, and the browser microphone prompt. Agents check the codec, the jitter buffer and the hashes with the loopback test.
- [ ] **D3D12MA (#6), Forward+ (#9: `mkrender_compute` and `mkrender_golden` pass on DX12 and Vulkan, Windows, 2026-12-20; left: `sandbox --benchmark 10` with `forwardPlus On` (or the default `Auto`) in `mealkit.project` on a scene with 100+ lights, off against on, and read the `lightcull` row), GPU-driven rendering (#10), mesh shaders (#12), ray tracing (#13)**: the DX12 side is written on Linux, so each needs a Windows build and run; ray tracing and mesh shaders also need a GPU that supports them (DXR, mesh shader tier).
- [ ] **ASTC on a phone**: an Android export on the Galaxy M44. The textures look as on the PC, and the log has no line about textures being decoded.
- [ ] **Account servers (#26)**: a machine to host Nakama (or a PlayFab account), and the decision which one comes first.
- [ ] **Module market (#27)**: GitHub OAuth app and Pages/Releases settings under the user's account.
- [ ] **Figma plugin (#29)**: a Figma account to test and publish the plugin.
- [ ] **Rollback netcode (#24), server verification (#25)**: two PCs with a real lag link for the feel of rollback and for a replay upload to a real verifier.
- [ ] **Scripting and fixed-point (#31, #32)**: each needs its DECISIONS row decided with the user first (how the ECS structure and determinism are kept).

## Blocked on a decision, an account or a device (code work waiting)

Once the blocker above is resolved, move the item back to `docs/ROADMAP.md`.

- [ ] **Multiplayer modes** (Relay) with the lobby browser and quick match (E3) and spectator slots (E4): Relay and the lobby browser need EOS and two PCs. Dedicated is done (`docs/CHANGELOG.md` "Dedicated server").
- [ ] **Gamepad rumble (E2)**: written, needs a real pad to check (the line "A real gamepad" above).
- [ ] R3. **Free camera in replays**: built as photo mode (CHANGELOG "Faces, cloth and photo mode"). Claude answered the open question on 2026-12-29 (`docs/DECISIONS.md`): shipping exe and editor play, for players, off until a project turns `photoMode` on. Change it if you want it otherwise. By hand on Windows: a gamepad, the mouse capture, a 4x picture.
