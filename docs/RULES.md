# Game rules in Luau

Write what happens in a game as one text file, without C++: who scores, what hurts, when a round ends. The file is `assets/rules/main.luau` in the project, in the language [Luau](https://luau.org) (Lua with a few additions, made for untrusted scripts). Save it while the game runs and the change shows at once.

It works in multiplayer without anything to do: every player's PC runs the same rules and gets the same numbers, people can join late, and replays play back.

**To begin:** New Project, template **Rules in Luau** (`tools/new_project.ps1 -Name MyGame -Template rules`). It is a small co-op game whose rules are in that file. C++ games stay as they are; to add rules to one, see "In a C++ game" below.

## The smallest game

```lua
local rules = {}

rules.state = { time = 60 }        -- the match's own values
rules.player = { coins = 0 }       -- one of each per player
rules.things = {                   -- what the rules put into the world
    coin = { max = 20, size = 0.5, color = "#FFD040" },
}
rules.events = { "Pickup" }        -- names for sounds and effects

function rules.start()             -- once, when the match begins
    for i = 1, 10 do spawn("coin", { x = random(-15, 15), z = random(-15, 15) }) end
end

function rules.tick(dt)            -- every step of the game, dt seconds (30 times a second by default)
    state.time = math.max(state.time - dt, 0)
    for p in players() do
        for coin in things("coin") do
            if p.alive and distance(p, coin) < 1 then
                remove(coin)
                p.coins += 1
                emit("Pickup", p)
            end
        end
    end
end

function rules.hud(p)              -- the line of text on this player's screen
    return `{math.ceil(state.time)} s   Coins {p.coins}`
end

return rules
```

## The one rule to remember

**What should last goes into `rules.state`, `rules.player` or a thing's fields.** Only these are kept from one tick to the next, shared with the other players, saved and replayed. Everything else in the file is fixed while playing: constants, helper functions and tables at the top are fine, changing them later isn't. The file is refused with a message when it tries:

```lua
local score = 0
function rules.tick() score += 1 end   -- refused: "'score' is changed inside a function ... Declare it in rules.state"
```

Variables made inside a function (`local best = nil`) are free to change; they end with the tick.

A value is a number, `true`/`false`, or one name out of a list. It is declared by what it starts as:

```lua
rules.state = {
    timer = 3,
    open = false,
    phase = { "waiting", "playing", "over" },   -- starts as the first one; any other text is an error
}
```

Names can be added, removed and changed while playing. What is still there keeps its value.

## What a script can use

### Players

`for p in players() do` goes through the connected players, always in the same order.

| Field | |
|---|---|
| `x y z`, `vx vy vz` | Where the character is (its middle, in meters) and its speed |
| `alive` | It has a character in the world (not while waiting to come back) |
| `connected`, `index` | In the match; 1, 2, 3 ... |
| `moveX moveZ` | Where the stick points, -1 to 1 |
| `jump`, `action` | Buttons, `true` while held (the names the game's C++ side gives) |
| `speed` | **Can be set**: 1 is normal, 0 stands still, 2 is twice as fast |
| your own | From `rules.player` |

`pressed(p, "action")` is true only in the tick the button went down. `move(p, x, y, z)` puts a player somewhere, `push(p, x, y, z)` adds to their speed (m/s). In the template a player with a field `down = true` is drawn lying on the ground (see "Characters").

### Things

```lua
rules.things = {
    shade = { max = 64, size = 0.9, color = "#50307A", fields = { stun = 0 } },
    crate = { max = 8, size = { 1, 1, 2 }, body = "box", mass = 30 },
}
```

| Option | |
|---|---|
| `max` | The most there can be at once (needed) |
| `size` | In meters, one number or `{x, y, z}` |
| `color`, `model` | `"#RRGGBB"`; `"models/crate.glb"` draws that instead of a box |
| `animation` | `"slime"`: a model with a skeleton moves by `assets/animation/slime.anim` instead of the players' file |
| `fields` | Your own values, like `rules.player` |
| `body` | `"box"`, `"ball"` or `"capsule"`: the physics moves it, it falls, rolls and pushes |
| `fixed`, `upright` | With a body: stays where it is put; never falls over |
| `mass`, `friction`, `bounce` | With a body: kg (by size when left out), 0 to 1, 0 to 1 |

- `spawn("shade", { x = 3, z = 1, stun = 2 })` returns the new thing, or `nil` when there are `max` already. Without `y` it stands on a floor at height 0.
- `for s in things("shade") do` visits them. New ones are visited from the next tick, so a loop can spawn. `remove(s)` takes one away at the end of the tick.
- `count("shade")` is how many there are.
- A thing has `x y z`, with a body also `vx vy vz`; all can be set. `push(crate, 0, 5, 0)` adds speed to one with a body.

### Looking around

| | |
|---|---|
| `distance(a, b)` | Meters between two players or things |
| `ray(x, y, z, dx, dy, dz, ignore)` | How far until something is in the way, and what: `local far, who = ray(...)`. `nil` when nothing is. `who` is a player, a thing, or `nil` for the level |
| `hits()` | What began to touch in this tick: a list of `{ a, b, speed, x, y, z }`, strongest first. `b` is `nil` for the level. Needs `rules.hitSpeed = 2`: slower touches (m/s) don't count |
| `kind(who)` | `"player"`, or the name of the thing |
| `places("Crate")` | The objects of the scene with this name: a list of `{ x, y, z }`. Put objects of the kind **group** where things should appear |

### Sound and effects

`emit("Hurt", p)` tells every screen that it happened, at the place of the player or thing. What it looks and sounds like is in `assets/game.feedback` (editor, [Feedback]): a reaction with the name `Hurt`, with a sound, particles, light, camera shake and so on. `Hurt.local` with `players local` is for the hurt player only. A third value is the strength: `emit("Bang", crate, hit.speed)` with `strengthFrom strength` in the reaction.

### Characters

The template draws the players with a character model, and a thing whose `model` has a skeleton the same way: it stands, runs and turns to where it goes, its hair and clothes swing, and the trails, effects and held models of its `.import` file show. None of it needs code, and none of it changes the game: it is only drawn.

Choose the looks in the editor's [Tuning] window (`assets/view.tuning`):

```
character.model models/characters/hero.vrm
character.animation character
character.weapon models/weapons/sword.glb
character.weaponPoint grip
```

- **`character.model`**: a `.vrm`, `.glb` or `.gltf` with a skeleton. Empty draws boxes. A VRM avatar has no animations of its own: give it files that have some in MkRender (Inspector, **Animation files**). The template's `models/characters/rig_figure.glb` has `idle`, `run` and `wave`, and they are fitted to another skeleton. Every 3D project also has `models/animations/starter_clips.glb`, a plain figure with elbows and knees and the clips `idle`, `walk`, `run`, `sit`, `clap`, `nod`, `cheer`, `jump`, `fall` and `land`: name it there too. A clip whose name the model already has is left out.
- **`character.animation`**: the states in `assets/animation/<name>.anim`, which name the model's clips.
- **`character.weapon`**: held by every player at the attach point `character.weaponPoint`, or in the right hand when the model has no point of that name. To hold something only part of the time, or to give a thing a weapon, use a `hold` line in the model's `.import` file instead (MkRender, [View] > Animation, **Hold a model at a joint**).
- `playerColor`, `scale`, `footOffset` and the others are explained in the window.

The rules play animations through that file:

```
state idle
  clip idle
  # emit("Deliver", p) in the rules
  -> wave on Deliver
  -> move if speed > 0.6
  # a field: rules.player = { down = false }
  -> down if down
```

- **`on <name>`** waits for `emit("<name>", p)`, for the player or thing it was given. `Jump` and `Spawn` come by themselves.
- **`if`** can ask for `speed` (m/s), `grounded` and every field the rules declare for the player or thing: numbers, `true`/`false`, and names from a list as their place in it, from 0.
- A player with `down = true` lies on the ground, unless the file has a state `down`.

### The rest

- `random()` is a number from 0 to 1, `random(2, 5)` from 2 to 5. Everyone gets the same ones.
- `math`: `abs ceil clamp floor fmod huge lerp map max min modf pi round sign sqrt sin cos atan2`, and `^`. Left out are `exp`, `log` and `tan`: they give other numbers on other systems.
- `table`, `string`, `bit32`, `pairs`, `ipairs`, `print` (into the log). No files, no clock, no network: a script can't reach the PC it runs on.
- **Several files:** `local enemies = require("enemies")` at the top runs `assets/rules/enemies.luau` and gives what it returns.

## When something is wrong

- A mistake in the file, with its line, is on the screen and in the log. While playing alone the rules before go on until the file is right again.
- The editor opens `.luau` files in its [Text] window (double-click in the asset browser) and lists the mistakes of all rules files when saving.
- An error while running (`main.luau:41: this shade is gone (it was removed)`) ends that tick, the same on every PC, and the next one starts again.
- Players with different rules files can't play together: joining is refused with "Host uses different game data".

## How much is possible

Measured on a cloud PC and on GitHub's Windows and Mac machines: the template's game takes about 0.02 ms of a 33 ms tick, 1000 enemies that each look for the nearest player about 1 ms. That is 70 to 140 times slower than C++, and enough for rules; thousands of things that think every tick belong in C++.

One tick may take 2 million steps (loop turns and calls) and the rules 32 MB. Too many steps end the tick with an error, the same everywhere. Too much memory, or more than 2 seconds for a tick, ends the rules for good: those differ between PCs, so going on could separate the players.

Everything the rules declare must fit the cells the game gives (`kRuleCells` in `source/sim/World.h`, 4096 in the template, 8 bytes each). The message says how many are missing.

## In a C++ game

The engine module `rules` runs the file inside the simulation. A project that has `assets/rules/main.luau` is linked with it, others get nothing of it. The template shows all of it in `source/sim/Rules.cpp`; in short:

1. `MEALKIT_ARRAY(u64, 4096, cells, "Everything the rules keep")` in `WorldState`, a `mealkit::rules::Rules` in `World`.
2. At match start, after the scene's bodies: `rules::readSources` (outside `sim/`), then `rules.load(sources, setup)` and `rules.start(cells, seed, players, count)`.
3. Every tick after `physics.step`: fill a `PlayerView` per player, `rules.tick(...)`, then apply `changes()` and use `playerSpeed()` when moving.
4. View side: `things()` for drawing, `playerValues()` and `thingValues()` for the animation (`source/view/Characters.cpp`), `hud()` for the text, `ctx.feedback.trigger(rules.view(event), localPlayer)` for each of `events()`.

Why it stays in sync: the script's own memory holds nothing between ticks, which is checked when loading; the values are in the hashed state; and Luau is patched where results or orders differed between systems (`third_party/luau/patches/determinism.patch`). `mealkit_tests --only rules` compares the numbers on Windows, macOS, Linux and in WebAssembly.

Scripts for the **screen** of a game or a mod are something else: WebAssembly modules that can't touch the game (`docs/MODDING.md`).
