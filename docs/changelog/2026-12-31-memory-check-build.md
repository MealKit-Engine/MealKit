## Memory-check build for test runs (2026-12-31; not released)

- **`build.ps1 -Config Sanitize`** (Windows: `build.bat Sanitize`) builds with AddressSanitizer into `build/<os>/Sanitize`; on Linux and macOS the headless game and tests, with UndefinedBehaviorSanitizer too. MkQA's "Memory check" runs the tests with it.
- Checked on Linux: the engine tests, the fuzz run and the scenarios of the three samples report nothing. The Windows build of it is not tried yet.
