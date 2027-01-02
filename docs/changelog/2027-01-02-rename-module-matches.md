## Rename no longer lists engine module code (2027-01-02; ROADMAP "First hour leftovers")

- **Fixed**: renaming `scenes/main.scene` in a new project listed every `"main"` in the code and tests of the modules copied into it (`modules/rules` and others) as places that "may mean something else". `mkcontract` 0.22.1 leaves such words out for a module that `module.ps1` installed (it has a `module.files`); a module of the project's own is searched as before, and so are paths.
- The tools hold their own copy of `mkcontract` (through MkKit); theirs lists the words until they take 0.22.1.
