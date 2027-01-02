## What is new and untried since 0.9.127 (2027-01-02)

- Dragging files into the editor: its unit tests pass on Windows, but nobody has dropped a file by hand there, or from a real file manager on Linux.
- Particle effects placed in levels: seen in editor play on Linux with a software renderer only.
- Android has run in Google's emulator only, never on a real phone, and iPhone in the Simulator only. No signed .ipa or store upload was tried.
- Debug windows on macOS have never been used with a real keyboard.
- Hidden test windows (MkEditor --hidden) and tuning files edited on disk during play were tried on Linux only.
- Measured on one Windows PC with Intel graphics: in the sandbox sample, the first start until the world is ready went from 8.5 to 2.8 s on DirectX 12 and from 42 to 8.9 s on Vulkan. Dynamic global illumination went from 10.3 to 7.4 ms.
