## Release notes tell each change once, the release index is signed (2026-12-28; ROADMAP HUB1)

- **Signed index**: since engine 0.9.72 and MkManager 0.13.0 the published `index.json` is signed, and the Manager refuses one that isn't. Keep the private key (the secret `MEALKIT_INDEX_KEY` in MealKit-Releases) somewhere safe: a new key needs a new Manager.
- **Release notes**: `tools/release_notes.ps1 -Before <file>` leaves out what the notes of the release before already have. The release workflow passes them, so a second release on one day doesn't list the first one's changes again.
- Checked: the signature of the published index against the key in MkManager `scripts/install.ps1`; the notes made with and without `-Before` from those of 0.9.72.
