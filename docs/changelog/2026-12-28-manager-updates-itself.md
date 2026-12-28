## MkManager updates itself (2026-12-28; MkManager 0.14.0; not released)

- **MkManager** downloads a newer version of itself in the background and switches to it at its next start. **Settings > General** shows when one is ready, with **Restart Now**, and **Update MkManager automatically** turns it off. Until now the update was only a button there.
- The download is checked like before (the index's signature, SHA-256), and the new program has to start on this PC and say the right version before anything is replaced. While another MkManager is open the update waits. If replacing fails, the old version stays and that version isn't tried again by itself.
- A window that stays open reads the release list again after 6 hours, when it comes to the front.
- A copy that a package manager installed (AUR) or that runs from a build folder doesn't update itself, and Settings says so.
- `install.ps1` has `stage` and `apply`, the two halves of `update`.
- An installed MkManager 0.13 or older needs **Update and Restart** once more to get this version.
- Checked (Linux): `tests/install_versions_test.ps1` (waiting for another Manager, a swap that fails, one cut off, a package that doesn't start), and the real window from 0.14.0 to a made-up 0.15.0, at the next start and with **Restart Now**.
- Not checked: by hand on Windows.
