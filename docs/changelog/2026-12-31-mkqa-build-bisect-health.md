## MkQA: build first, the breaking change, muting, health (2026-12-31; ROADMAP "MkQA features"; MkQA 0.16.0; not released)

- **Build first**: a run-settings box and `--build` build the game with `tools/build.ps1` before the tests; **Build the Game** appears when the build is old or missing.
- **Find the Change** (`--bisect <test>`): builds earlier commits of the game in a `git worktree` under `build/mkqa/bisect` and names the commit that broke the test. Without a known pass it looks 1, 2, 4, 8 ... commits back; a commit that doesn't build is stepped over.
- **Mute...** (`--mute`): a known failure doesn't fail the run until a date; kept in `qa/muted.txt`.
- **Reports by game version** (`--health`): crashes, crash places, places new in a version, bug reports, desyncs.
- **CI**: `--shard 2/4` splits the tests between machines; `--notify <webhook>` or `MKQA_NOTIFY` posts failures to Slack, Discord or Teams.

Checked (Linux): the tests of MkQA; with a new project from the empty template, `--build`, a search that named the breaking commit out of six (from the command line and the window, one commit not building), muting in the window, shards, a notification to a local server. Not tried: Windows, macOS, a real Slack or Discord channel.
