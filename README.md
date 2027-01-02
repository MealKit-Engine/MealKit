# MealKit Engine

A lightweight 3D multiplayer game engine: a light default that runs fast even on integrated graphics, with heavier features opt-in per project.

> **Beta (v0.x).** MealKit is under active development: APIs and file formats may change between versions, and projects are moved forward with the upgrade tool. Feedback and bug reports are welcome.

## Download

Ready-made builds for **Windows x64 and Linux x64** (Ubuntu 24.04 or newer): get MkManager from the [download page](https://mealkit-engine.github.io/download/). It installs the engine with the editor, and the tools. You only need a C++ compiler for your own game code, and MkManager can install one. Every file is also on the [releases page](https://github.com/MealKit-Engine/MealKit-Releases/releases).

## Features

- **Deterministic lockstep multiplayer**: only 8 bytes of input per player per tick go over the wire, so bandwidth doesn't depend on object count (a 4-player host sends about 8 to 10 KB/s with 2,000 physics bodies). Desyncs are caught by per-tick state hashes, and up to 8 players can join over UDP or Steam relay.
- **Deterministic physics**: Jolt Physics in its cross-platform deterministic build, plus a build-time checker (SimCheck) that rejects non-deterministic code in game simulation.
- **Fast on integrated graphics**: a forward renderer (DirectX 12, Vulkan, WebGPU) with per-mesh instancing, automatic LODs and Forward+ clustered lighting that switches on by itself when a scene has many point lights runs at about 350 fps (1280×720, 2,000 moving bodies, 30 draw calls) on Intel Core Ultra 5 125U integrated graphics.
- **Tiny builds**: a shipped game is a single static exe with no redistributable needed (measured on Linux: the `sandbox` sample about 4.9 MB, `coop` about 8.1 MB; the browser build of `coop` is about 4.7 MB of `.wasm`, `docs/CHANGELOG.md`).
- **Mods**: DLC and mod packs a player installs, with sandboxed view-side WebAssembly scripts that can't change the simulation.
- **Godot-style editor**: one general-purpose editor opens many game project folders. Game code is C++ and hot-reloads into the editor as a DLL, and one-click export makes a release folder.

| Platform | Support |
|---|---|
| Windows x64 | DirectX 12 or Vulkan: editor, tools and games |
| Linux x64 | Vulkan or WebGPU: editor, tools and games |
| macOS | **Experimental.** CI builds and runs the samples through MoltenVK; the macOS editor and Metal are planned |
| Browser | **Experimental.** Games only, WebGPU; multiplayer through a relay server (`tools/relay.py`), also with Linux builds |
| Android | **Experimental.** Games only, Vulkan |
| iOS | **Experimental.** Games only; runs in the iOS Simulator (`tools/ios_simulator.ps1`, WebGPU) and has not been tried on a real device |

An experimental platform may have faults that Windows and Linux do not. Consoles are planned. GPU: Shader Model 6.6 bindless (DirectX 12) or Vulkan 1.1 with descriptor indexing; no other minimum spec.

Documentation: the separate `MealKit-Docs` repository (English and Korean, published together with this repository) · [Roadmap](docs/ROADMAP.md) · [Decisions](docs/DECISIONS.md) · [Changelog](docs/CHANGELOG.md)

## Contributing

See [CONTRIBUTING.md](CONTRIBUTING.md) (rules, build, checks, DCO sign-off). Security problems: [SECURITY.md](SECURITY.md).

## License

[MIT](LICENSE). Third-party licenses: [THIRD_PARTY_NOTICES.txt](THIRD_PARTY_NOTICES.txt).
