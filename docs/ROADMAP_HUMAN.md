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
- [ ] **Windows timing** (the Linux machine can't): time `vcvars64.bat` and the CMake configure per open on the Windows editor and cache the environment if it is seconds; compare the MSVC compile with and without `-DMEALKIT_GAME_PCH=OFF` and check `/Zi` PDB sharing (CHANGELOG "Game code build time"; fewer engine headers in `app/` files was dropped on the Linux numbers, reopen only if the MSVC numbers differ). Also on Windows: with a debugger attached the PDB gets locked and hot reload builds can fail (rename the PDB per build?), and an editor configuration for the debug CRT (EditorDebug).

## Accounts, registration, publishing

- [ ] **EOS portal setup**: Epic portal product and Steam provider so Steam login and invites work through EOS.
- [ ] **First beta release** (code side done: CHANGELOG "First beta release"), **R2 publishing**: upload the engine, Manager and tool zips (Windows and Linux) to GitHub Releases and publish `index.json`; the user picks which repo holds the index (`MealKit-Releases` or `MealKit-Modules`). This is the beta release itself. Also publishing a Linux Manager zip.
- [ ] **GitHub settings check**: DCO app, branch protection on `main` (CI must pass), Discussions in `MealKit`, private vulnerability reporting, secret scanning, Dependabot alerts, topics, Pages source Actions for `MealKit-Modules`, the org `.github` repo pushed.
- [ ] **Push the remaining local commits** (after the user runs full `tools\check.ps1`), and the first run of the new CI job `linux-frontend` on GitHub.
- [ ] **Tag the 0.2.0 template modules**: `matchflow`, `screens`, `camrig` (and `effects`) are published (`KingProtea99/module-<name>`, `v0.1.x` tags, entries in MealKit-Modules), and their 0.2.0 commits are pushed to `main`, but no `v0.2.0` tag exists, so the registry still lists the old versions (`matchflow` 0.1.0, `screens` 0.1.2, `camrig` 0.1.0, `effects` 0.1.1). Pushing the tags is the user's call (account).
- [ ] **Read the Docs** for `MealKit-Docs` and the **Windows on ARM CI runner** (both waited on publication).
- [ ] **Sponsorship** (the user is looking into it): `FUNDING.yml` in the org `.github` repo once decided. GitHub Sponsors pays out to South Korea (Stripe, W-8BEN); Open Source Collective needs about 100 stars; taxes to check first.
- [ ] **Consoles** (Xbox, PlayStation, Switch): registration in each developer program and dev kits. Code goes in a private repo (NDA).
- [ ] **A Penpot designer**: redraw the default screens in Penpot and export to `art/ui/` (was ROADMAP "Game screen UI part 3"; screens are otherwise edited in MkUI Designer; Penpot sources are saved by hand, DECISIONS 2026-10-20); also check state variants and per-token-set themes in real Penpot.

## A person looking at or clicking something

- [ ] **Drag a `gizmo=radius` handle by hand** in MkRender.
- [ ] **MkRender next to the editor at the same DPI** (TOOL_DESIGN section 6 item 7): compare the look of both windows, then the MkRender row of section 7.
- [ ] **MkRender hand editing checks and the Manager installing it** on Linux.
- [ ] **DX12 hand checks of code written on Linux**: the pixel inspector's DX12 readback (technical artist T2, `docs/CHANGELOG.md` "Pixel inspector in the editor") and MkRender's soft particles, decals (`Decal.hlsl`, golden shot `decals`), animated emissive (golden shots `glow_pulse_*`), ambient occlusion (`Ssao.hlsl`, golden shot `ssao`) screen distortion (`Post.hlsl` `distortUv`, golden shot `distortion`) sun light shafts (`Shafts.hlsl`, golden shot `light_shafts`) and spot lights (`Forward.hlsl` `shadeLight` cone and cookie, golden shots `spot_light`, `spot_cookie`) the edge outline (`Outline.hlsl`, golden shot `edge_outline`) and contact shadows (`ContactShadows.hlsl`, golden shot `contact_shadows`) and subsurface wrap (`Forward.hlsl` `subsurfaceLight`, golden shots `subsurface_off`, `subsurface`) and hatching (`Forward.hlsl` `hatchFactor`, golden shot `toon_hatch`) and spot and point light shadows (`Forward.hlsl` `localShadow`, the local shadow atlas, golden shots `spot_shadow`, `point_shadow`, `point_shadow_soft`, `sun_shadow_soft`) and GTAO (`Ssao.hlsl` `PSGtao`, golden shot `ssao_gtao`) and probe volume GI (`ProbeGi.hlsl`, golden shots `probe_gi`, `probe_gi_shade`: the face constants copy the main view's shadow cascades and `shadowOrigin`) and screen space reflections (`PSNormal` into an RGBA8 target inside the depth read, `PSMarch` / `PSComposite`, golden shot `ssr`) and per-object velocity (`VSVelocity` / `PSVelocityObj` and its skinned variant: moving instances and characters drawn again into the velocity target inside the depth read, golden shots `mover_blur`, `skin_mover_blur`) and quality levels (golden shots `quality_low`, `quality_medium`: the same image as lit_pbr at Low) and volumetric fog (`Fog.hlsl`, golden shot `volumetric_fog`) and camera motion blur (`MotionBlur.hlsl`, golden shot `motion_blur`) and depth of field (`Dof.hlsl`, golden shot `dof`) and TAA (`Taa.hlsl`, golden shot `taa`) and the half resolution contact shadows with the depth-aware shaft upsample (`ContactShadows.hlsl` `PSHalf`, `Shafts.hlsl` `PSComposite`, golden shots `contact_shadows`, `light_shafts`), checked on Vulkan/Linux only; build and run both on Windows.
- [ ] **Vulkan validation layer on the Linux machine** (needs `sudo apt install vulkan-validationlayers`): then `check.ps1 -Only render` runs "Vulkan validation layer (play)" and the look dev debug layer check with the layer on instead of SKIPping (CHANGELOG "check.ps1 on Linux").
- [ ] **D5's Accept button** hasn't been clicked in a check.
- [ ] **[Debug] > [Cost] page by hand** (CHANGELOG "Technical artist T5"): open it in the editor, run A against B on a project and check the table, colors and the different-GPU warning.
- [ ] **A screenshot or play GIF for the README** (`MealKitEditor --capture`): the user picks the shot. A **short demo video**: 4 players and 8,000 physics boxes on integrated graphics.

## Clean machines

- [ ] **First-run check on a clean Windows PC and a clean Linux PC**: build from source, new project, run, export. Includes a run of the Manager with a real engine package on a clean Linux machine and the clean machine's libraries.
- [ ] **D1 on a real PC without Visual Studio, and on a network share** (designer independence); the engine and editor binaries are still copied by hand until R2.

## Decisions only the user can make

- [ ] **Ogg encoder library and quality setting** for shipped sound (DECISIONS row); shipped sound size and streaming is built after it.
- [ ] **Open design questions** the roadmap leaves for the user: R3 free camera shipping or dev-only; R4 where dialogue state lives; surface API shape (T6~T9 "Open design questions"); R1 Git LFS default; A1/A2 open questions.
- [ ] **Outside feedback** on the contracts (`docs/CONTRACTS.md`) and the first-run experience: needs people other than the user.
- [ ] **When to start** each tool-suite split.
- [ ] **Whether to publish MkRender as a product of its own.**

## Deferred features (`docs/ROADMAP.md` "Deferred features, now planned", 2026-12-02)

What the planned items need from a person. The code side stays in `ROADMAP.md`.

- [ ] **Voice chat (#3)**: the Steam and EOS voice paths (written, never run), a two-PC call with real microphones (echo, push-to-talk, latency by ear), the Android `RECORD_AUDIO` permission prompt on the phone (first start asks, allow turns the microphone on within a second, refuse stays listen-only; the APK build has never run with the new Java methods), a Steam and an EOS call between two accounts, and the browser microphone prompt. Agents check the codec, the jitter buffer and the hashes with the loopback test.
- [ ] **D3D12MA (#6), Forward+ (#9: also run `mkrender_compute` and `mkrender_golden` on DX12 and Vulkan, then `sandbox --benchmark 10` with `forwardPlus On` (or the default `Auto`) in `mealkit.project` on a scene with 100+ lights, off against on, and read the `lightcull` row), GPU-driven rendering (#10), mesh shaders (#12), ray tracing (#13)**: the DX12 side is written on Linux, so each needs a Windows build and run; ray tracing and mesh shaders also need a GPU that supports them (DXR, mesh shader tier).
- [ ] **Basis / KTX2 or ASTC (#7)**: the Galaxy M44 for the measurement that picks the format.
- [ ] **Account servers (#26)**: a machine to host Nakama (or a PlayFab account), and the decision which one comes first.
- [ ] **Module market (#27)**: GitHub OAuth app and Pages/Releases settings under the user's account.
- [ ] **Figma plugin (#29)**: a Figma account to test and publish the plugin.
- [ ] **Rollback netcode (#24), server verification (#25)**: two PCs with a real lag link for the feel of rollback and for a replay upload to a real verifier.
- [ ] **Scripting, fixed-point, general ECS, plugin structure (#31~#34)**: each needs its DECISIONS row decided with the user first (how the ECS structure and determinism are kept).

## Blocked on a decision, an account or a device (code work waiting)

Once the blocker above is resolved, move the item back to `docs/ROADMAP.md`.

- [ ] **Multiplayer modes** (Relay) with the lobby browser and quick match (E3) and spectator slots (E4): Relay and the lobby browser need EOS and two PCs. Dedicated is done (`docs/CHANGELOG.md` "Dedicated server").
- [ ] **Shipped sound size and streaming**: waits on the Ogg encoder choice above.
- [ ] **Gamepad rumble (E2)**: not written yet (no rumble code in the engine); needs a real pad to check.
- [ ] R3. **Free camera in replays** (M). Input replays and a spectator camera mode (`Free` in `scene/Scene.h`) exist, so this may be mostly connecting them, plus hiding the UI and stepping time. For trailers, screenshots and QA; E4's spectators can reuse the camera. Open: shipping exe, editor or both; photo mode for players or dev-only?
- [ ] R4. **Where dialogue state lives** (S): the `dialogue` module 0.2.0 is already written and keeps the conversation state in the simulation (integers in `WorldState`, `.dialogue` files in the content hash; `module-dialogue/docs/index.md`), but no `docs/DECISIONS.md` row records that choice. Confirm it with the user and record it.

### Project surface shaders (technical artist T6~T9, T11~T14; waits on the surface API shape)
Also the first piece of ROADMAP "Opt-in rendering features" (1): project surface shaders, with API and pipeline variant handling designed first.
- [ ] T6. ★ **Project shader files and hot reload** (M). `assets/shaders/*.surface.hlsl`, chosen per material from the Blender MealKit panel (a glTF `extras` key in the engine schema). `ShaderReloader` also watches the project folder, and the cook compiles them, so the shipping exe needs no compiler. Used by water and lava in a reference sample before it counts as done.
- [ ] T7. ★ **Parameters declared in the shader** (M). A block at the top of the file (name, type, range, default, texture) read at compile time and shown as Blender panel fields and [Look Dev] sliders; saving goes to the glTF source through Blender.
- [ ] T8. ★ **Compile errors where the TA looks** (S). Failed reloads go to [Debug] > [Problems] and a notification, opening `file:line` in the code editor, with lines mapped back to the surface file. A broken shader keeps the previous one.
- [ ] T9. ★ **Shader budgets** (M). Project limits on texture samples and estimated instructions per surface shader from DXC's output, reported as warnings in [Debug] > [Problems] and the Blender add-on. A list shows every project shader with its pipeline count, numbers and users.
- [ ] T11. **Shared library and external editor setup** (S). An engine include with noise, UV and color helpers as part of the surface API, generated VS Code HLSL settings (include paths, defines), and a cookbook page with water and lava.

#### Later, when a game asks
- T12. Project post effects: one full-screen function in the same form as surface functions, an opt-in pass with no cost when off.
- T13. Shaders in source modules, so a look can be shared between projects. Needs the surface API settled first.
- T14. Project shaders for particles (`.fx`) and `.ui` nodes.

#### Open design questions
- Surface API shape: one `Surface surf(Input)`, or also a vertex function for waves and wind? The vertex function is hard to take back, as is every public `Input` field.
- TAs without a build toolchain: hot reload and cooking compile with DXC, which arrives with the first engine build, so a PC on the D1 shared folder may have neither. Does the editor bundle or download DXC, and where do the engine includes come from?
- Pipeline count: each surface shader multiplied by lighting model, skinned, shadow and outline pipelines, all built on load. How many are acceptable, and what does loading cost?
- Parameter storage: the material record is a fixed 128 bytes. Do custom parameters get a separate table in the upload ring?
- Later backends: surface files must go through the same stage 5 shader conversion as engine shaders.
