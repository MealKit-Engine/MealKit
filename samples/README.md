# Reference samples

The reference samples (`sandbox`, `coop`, `racing`) live in their own repos (`MealKit-Engine/sample-<name>`), pinned by `samples.lock` and fetched into `samples/<name>` (git-ignored; only this README is tracked here) by `tools\sample.ps1` (`docs/SAMPLES.md`).

```
pwsh -NoProfile -File tools/sample.ps1 status               # folders vs samples.lock (exit 1 when one is missing or differs)
pwsh -NoProfile -File tools/sample.ps1 sync [name ...]      # fetch the locked commit into samples/<name>
pwsh -NoProfile -File tools/sample.ps1 bump <name> [tag]    # lock a newer tag and sync it
pwsh -NoProfile -File tools/sample.ps1 local on|off [name ...]  # link a sibling ../sample-<name> checkout while changing it with the engine
```

Changing a sample together with the engine: `sample.ps1 local on <name>`, edit and commit in the sample repo, tag it, `sample.ps1 local off`, `sample.ps1 bump <name>`, and commit `samples.lock` with the engine change.
