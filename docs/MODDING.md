# Making a mod

A mod is a small pack of files that a game loads on top of its own. A skin, a sound, a screen layout, the game text, a scene or tuning
values: anything the game reads from its `assets/` folder can be replaced or added. You need the game and a text editor, nothing else.

## 0. Start from a template

```
<game> --new-mod my-mod
```

writes `my-mod/mod.info` (every key, with comments) and an empty `my-mod/assets/`. `<game> --list-moddable` lists the game's own files
under `assets/` that a mod can replace (the ones the simulation reads are marked: see "Playing with others"). Paths are the same as in the game.

To start from the game's own file, take it out of the game's pack:

```
<game> --extract-asset ui --extract-to my-mod       # a folder (or a file like ui/hud.ui, or "all")
```

writes the game's own files under `my-mod/assets/...` (never a mod's version; a file already there is kept), ready to edit and pack. Pack only the files you changed.

## 1. The folder

```
my-mod/
  mod.info                  optional
  assets/
    strings/en.txt          same path as in the game: this file replaces the game's
    sounds/pop.wav          a file the game doesn't have is added
```

A file in your mod replaces the game's file with the same path, as a whole (a strings file keeps every key it should show).
Nothing outside `assets/` is allowed (`mod.info` is the one exception): the project file, modules and code stay the game's.

`mod.info` (all keys optional, `#` starts a comment):

| key | meaning |
|---|---|
| `id` | name of the mod, 1-48 of letters, digits, `_ . -` (default: the folder name). Two mods with one id: the second is skipped |
| `version` | shown to players when a join is refused |
| `title` | a readable name |
| `order` | integer, default 0. Mods load from the lowest to the highest; the later one wins when two replace one file |
| `requires` | the engine version the mod needs, like `0.9` |
| `needs` | other mods this one is built on: `base-mod, ui-pack >= 1.2` (an id, optionally `>=` a version). They load first, and this mod is skipped when one is missing, too old, switched off or itself skipped; `--list-mods` says which |

## 2. Make the pack

```
<game> --make-mod my-mod
```

This writes `my-mod.pak` (the `id`) and `my-mod.pak.info` next to where you ran it; `--mod-out some/folder/name.pak` puts it elsewhere.
The command stops with the reason if the folder has something a mod can't carry. It also prints whether the mod is view-only (below).

### 3D models, cameras and HDR images

A shipped game can't read `.glb`, `.vrm`, camera files and `.hdr` images as they are: the game converts them when it is built. For a mod, run the cook tool
first (it comes with the engine's development build, `build/<os>/<config>/bin/mealkit_modcook`):

```
mealkit_modcook my-mod
<game> --make-mod my-mod
```

`mealkit_modcook` writes `tree.glb.mkmodel` (and `.mkcam` for camera clips, `.mkenv` for an HDR image) next to each source and skips ones that are
up to date. The pictures a `.material` file names become `<picture>.color.mktex` or `.data.mktex`. `--make-mod` then packs those files and leaves the sources out; it refuses a model without them, or with older ones, and says to run the tool.
An engine update can change the format (0.33.0 of module asset did: version 14). The game then refuses older files; run the new engine's `mealkit_modcook`, which makes them again, and pack the mod again.
A model's collision shape is part of the content hash, so a pack with a `.mkmodel` is one that **everyone in a match needs** (`--make-mod` lists it).

A mod's character can use the clips of the game's animation files even when its skeleton has other names and proportions: name the file on an `animations` line in `<model>.import`, and the clips are fitted when the game loads the model (after a cook too). If a bone is not recognized, pick it in MkRender under **Animation > Bones** or write `bone <human bone> <joint>` in the same file, before cooking.

Effects and weapon trails need no code either: `effect` and `trail` lines in `<model>.import` put them at the model's attach points and switch them by the events of the `.anim` file, if the game draws its characters with their animation (most easily edited in MkRender under **Animation > Effects and trails**). Write them before cooking: they are part of the `.mkmodel`. The effect itself is an `assets/effects/<name>.fx` of the game or of the mod.

## 3. Install it

MkManager does it for you: in the project's menu choose [Mods...], then [Install Mod...] and pick the `.pak` (the `.pak.info` beside it comes along); the same dialog switches a mod off, deletes it, shows what each mod `needs` (with a warning when a needed mod is off or too old), and [Prepare Models...] runs `mealkit_modcook` of the project's engine build on a mod folder.
By hand: copy both files (`.pak` and `.pak.info`) into the game's `mods` folder, and start the game. The log says `Pack: ... (id my-mod ...)`.

| OS | folder |
|---|---|
| Windows | `%LOCALAPPDATA%\<game>\mods` |
| Linux | `~/.local/share/<game>/mods` |
| macOS | `~/Library/Application Support/<game>/mods` |

`<game>` is the game's name in its project settings (`coop` for the co-op sample). `<game> --no-mods` starts without mods. A game can turn the folder off for good
(project setting `modsFolder`). A mod with a broken `mod.info`, a repeated id or a newer engine requirement is skipped with a warning in the log.

## Look at what is installed

`<game> --list-mods` prints the mods folder: each pack as `loaded`, `disabled` or `skipped` (with the reason: a broken `mod.info`, a repeated id, a newer
engine requirement), its order, how many of the game's files it replaces, whether it is view-only, and the files that another mod also has (the later one
wins; the log warns about those too).

To switch a mod off without deleting it, put its id on a line in `mods/disabled.txt` (`#` starts a comment); it stays in the folder and `--list-mods` shows
it as `disabled`. The change counts from the next start.

## 4. Playing with others

- A **view-only** mod (skins, sounds, screens, text) changes nothing the simulation reads. Players in one match can have different mods, or none.
- A mod that changes a file the simulation reads (scenes, tuning, tables, dialogue, `game.compose`) changes the game itself: **everyone in the match needs the same
  pack**. Someone without it is refused, and the message says which pack: "needs pack my-mod 1.0". `--make-mod` lists those files when it makes the pack.

## Scripts

A game whose rules are in Luau (`assets/rules/*.luau`, `docs/RULES.md`) reads them like any other asset, so a mod can replace them; that mod is one
everyone in the match needs. Code written in C++ can't be changed by a mod.

A mod can carry **view scripts**: WebAssembly files in `assets/scripts/*.wasm`, run on each player's own screen only. A view script
can't change the match: it can react to what happens (`mk_on_feedback`), play a feedback reaction or an effect,
write a named text for the UI, and log. A mod with scripts is view-only for the match (`--make-mod` says so), and `--list-mods` shows its scripts and so does the Manager's Mods window (`--make-mod` writes a `scripts = a.wasm, b.wasm` line into the `.pak.info`; the game ignores it).

- Write it in C, C++, Rust or AssemblyScript (anything that targets wasm32). `modules/script/sdk/mk.h` declares the functions (module `mk`); `sdk/example.c` is
  a complete script; build with `clang --target=wasm32 -nostdlib -O2 -Wl,--no-entry -Wl,--allow-undefined -fuse-ld=lld -o hud.wasm hud.c`.
- Sandbox: a script can't open files, reach the network or read the clock, and an import outside `mk` stops it from loading. Each call gets 200000
  instructions (then the script is stopped for the session and the log says so) and at most 16 pages (1 MB) of memory.
- The game opts in: link `mealkit_script` (like `mealkit_voice`) and make one `script::FeedbackScripts scripts(feedbackPlayer, log)` after the packs are
  mounted (`mealkit/script/Feedback.h`), `scripts.update(dt)` each frame, `scripts.value("name")` where a UI text is wanted. Without that, `.wasm` files are never read.

## Steam Workshop

A game built with the Steam backend (and `workshopMods` on, the default) mounts the packs of the Workshop items the player subscribed to, after the ones
in the `mods` folder, with the same rules (`needs`, `disabled.txt`, conflicts, the view-only rule). A copy of the same id in the `mods` folder wins over the
Workshop's, so an author can test a local build while subscribed. `--list-mods` marks them `[Workshop]`. A subscribed item that is still downloading or
waiting for an update is listed with the reason and mounts on the next start. Automated runs (`--frames`, `--exit-tick`, `--benchmark`) don't log into
Steam and so mount no Workshop mods; `--no-mods` turns it all off.

Publishing: make the pack (`<game> --make-mod my-mod`), then with the Steam client running:

```
<game> --publish-mod my-mod.pak --workshop-preview preview.png
<game> --publish-mod my-mod.pak --workshop-id 3012345678 --workshop-note "Fixed the HUD text" --workshop-public
```

The first call makes a new item, **private** (only you see it), and prints its id; keep it and pass `--workshop-id` to update the same item. Add
`--workshop-public` when it should show to everyone. The title is the manifest's `title` (else the id). Steam asks the author to accept the Workshop terms once
per account: the command says when that is still open. What is uploaded is only the `.pak` and its `.pak.info`; a script in the pack stays inside the sandbox.

Publishing and subscribing work on the game's own Steam app (during development, app 480). A game opts out with `workshopMods false`.

## Example

`samples/coop/mods-example/pirate` replaces the English text of the co-op sample: `coop --make-mod mods-example/pirate`.
`samples/coop/mods-example/push-counter` carries a view script (`mods-example/src/pushes.c` is its source) that counts pushes and shows "Pushes: N" on the HUD: `coop --make-mod mods-example/push-counter`. The sample links `mealkit_script` and makes a `script::FeedbackScripts` at match start (`app/GameSession.cpp`, `COOP_HAS_SCRIPT`).
