## The debug windows on macOS and phones (2027-01-02)

- **F1 and F2 work in development builds on a Mac**: the numbers, the console and a game's own debug windows. They were missing there, because Dear ImGui had no input on macOS.
- **An iPhone test build can have them too**: `pwsh tools/ios_simulator.ps1 -DebugUi` (or `MEALKIT_PHONE_DEBUG_UI=1` for `build.ps1 IosSimulator`, `IosExport` and `AndroidExport`). Four fingers on the screen open and close them; they start as a bar at the bottom, a tap on it shows the numbers and a button for the console. Without the switch a phone's app has none, as before.
- One file serves every window that fills `Input`: `platform/ImGuiPlatform.cpp`. Windows and Linux keep their own, which also give the editor its cursor shapes.

Not tried: Android (not even compiled), four real fingers (the Simulator has two; `--debug-ui` opens the windows there).
