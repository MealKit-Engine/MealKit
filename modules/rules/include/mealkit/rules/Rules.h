// Vendored copy of module-rules v0.1.3; change it in that repo (tools\module.ps1 update), not here.
#pragma once

#include "mealkit/core/Math.h"
#include "mealkit/core/Reflect.h"
#include "mealkit/physics/PhysicsWorld.h"
#include "mealkit/session/Session.h"

#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Game rules written in Luau, inside the simulation (docs/RULES.md has the language side; a game links mealkit_rules to have this).
//
// The promise: nothing a script does survives the tick except what it writes into the state it declares. That state is `cells`, a block of
// u64 the game keeps in its WorldState (MEALKIT_ARRAY(u64, kRuleCells, cells, "...")), so the hash, snapshots, late join, replays and rewind
// work without knowing Luau. The script's own variables and tables are frozen after loading, and a script that tries to remember something by
// itself is refused. Bodies of things are in the game's PhysicsWorld like any other body; their ids are in the cells.
//
//   rules.load(sources, setup)          match start, after the scene's bodies exist (creation order)
//   rules.start(cells, seed, players, n)
//   every tick after physics.step: fill PlayerViews, rules.tick(...), then apply changes() to the characters
namespace mealkit::rules {

inline constexpr u32 kMaxPlayers = session::kMaxPlayers;
inline constexpr u32 kMaxEventsPerTick = 64;

struct Limits {
    u32 steps = 2000000;               // loop turns and calls in one tick; the same on every PC, so stopping there stays in sync
    size_t memoryBytes = 32u << 20;    // going over ends the rules for good: how much is used differs between systems (Rules::dead)
    f64 watchdogSeconds = 2.0;         // the last resort against one slow call after another; ends the rules for good
};

// One file of assets/rules/. `main` is the one that runs; it gets the others with require("name")
struct Source {
    std::string name; // without folder and extension: "main", "enemies"
    std::string text;
};
using Sources = std::vector<Source>;

// Every assets/rules/*.luau of the project, sorted by name. False when there is no main.luau
bool readSources(Sources& out);
// Changes when a file is saved, added or removed (looks at the disk): for reading them again while playing alone
u64 sourcesWriteTime();

// A named spot of the scene, read by the script with places("name")
struct Place {
    std::string name;
    Vec3 position;
};

struct Setup { // what the game gives the rules; the same on every peer
    u32 cells = 0;                           // how many the game's array has
    std::vector<std::string> buttons;        // a player's buttons in the script, by bit of PlayerView::buttons: {"jump", "action"} gives p.jump
    std::vector<Place> places;
    physics::PhysicsWorld* physics = nullptr; // nullptr: kinds with a body and ray() can't be used (the editor's check passes one without bodies)
    Limits limits;
};

struct PlayerView { // what the game tells the rules about a player each tick
    bool connected = false;
    bool alive = false; // has a character in the world
    Vec3 position, velocity;
    f32 moveX = 0.0f, moveZ = 0.0f; // where the stick points, in the world
    u32 buttons = 0;                // held, bit i = Setup::buttons[i]
    physics::BodyId body = physics::kInvalidBody;
};

struct PlayerChange { // what the rules want done to a player's character: the game applies it after tick()
    bool moved = false; // move(p, x, y, z): place it at `position`
    Vec3 position;
    Vec3 push;          // push(p, x, y, z): add to its velocity
};

// emit("Name", who, strength): for sound and effects. view() makes it an event feedback::Player::trigger takes, so a `reaction Name` of
// assets/game.feedback plays without any C++. The game's drawing can play an animation by it on the character or thing `who` is
struct Event {
    u32 kind = 0;     // index into eventNames()
    i32 player = -1;
    Vec3 position;
    f32 strength = 1.0f;
    i32 thingKind = -1; // who was a thing: its ThingView::kind, slot, generation. -1: a player or nobody
    u32 thingSlot = 0, thingGeneration = 0;
};

enum class Shape : u8 { None, Box, Ball, Capsule };

struct KindInfo { // rules.things.<name>
    std::string name;
    std::string model;        // assets/models/..., empty: a plain shape
    std::string animation;    // its animation states, assets/animation/<animation>.anim; empty: the game chooses
    Color color;
    Vec3 size{0.5f, 0.5f, 0.5f};
    Shape body = Shape::None;
    bool fixed = false;       // stays where the rules put it
    bool upright = false;     // never falls over
    f32 mass = 0.0f, friction = 0.5f, bounce = 0.1f;
    u32 max = 0;
};

struct ThingView { // for drawing and tests
    u32 kind = 0, slot = 0, generation = 0;
    Vec3 position; // the middle
    Quat rotation;
    physics::BodyId body = physics::kInvalidBody;
};

struct Mistake {
    std::string file; // "main.luau"
    int line = 0;     // from 1, 0: not about a line
    std::string text;
};

// For tools: the mistakes of the project's rules when the file `label` (assets path "rules/main.luau") has this text, as "label(line): what is wrong".
// Also those this file causes in the others
void checkFile(std::string_view text, const std::string& label, std::vector<std::string>& problems);

class Rules {
public:
    Rules() = default;
    ~Rules();
    Rules(const Rules&) = delete;
    Rules& operator=(const Rules&) = delete;

    // Compiles, runs the files once and freezes what they made. On failure the old rules stay and mistakes() says why
    bool load(const Sources& sources, const Setup& setup);
    bool loaded() const { return m != nullptr; }
    bool dead() const; // ended by the memory limit or the watchdog
    const std::vector<Mistake>& mistakes() const { return m_mistakes; } // of the last load or reload
    const std::string& error() const { return m_error; }                // why the last start, tick or load stopped: "main.luau:12: ..."
    u64 sourceHash() const;

    // Match start: writes the declared defaults and the random seed into the cells, then runs rules.start
    void start(u64* cells, u64 seed, const PlayerView* players, u32 playerCount);
    // Changed files while playing alone: what still exists under the same name keeps its value. On failure nothing changes
    bool reload(const Sources& sources, u64* cells);
    // One tick, after physics.step. False when the rules stopped with an error (what they did until then stays, the same on every PC)
    bool tick(u64* cells, const PlayerView* players, u32 playerCount, f64 dt);
    const PlayerChange* changes() const;     // of the last start or tick, kMaxPlayers of them
    const std::vector<Event>& events() const; // of the last start or tick
    f32 playerSpeed(const u64* cells, u32 player) const; // the built-in player field `speed`: 1 is normal, 0 stands still

    // View side: reads only
    std::string hud(const u64* cells, const PlayerView* players, u32 playerCount, u32 player);
    void things(const u64* cells, std::vector<ThingView>& out) const; // by kind, then slot
    const std::vector<KindInfo>& kinds() const;
    const std::vector<std::string>& eventNames() const;
    reflect::View view(const Event& event) const; // fields kind, player, position, strength
    // "state.timer", "player.0.hearts" (an index from 0); a list of names gives the number of the name from 0. NaN: no such field
    f64 number(const u64* cells, const std::string& path) const;
    // The script's own fields of a player or a thing, by name: what the animation states of its model go by. true is 1, a list of names
    // gives the number of the name from 0
    using Values = std::vector<std::pair<std::string_view, f64>>;
    void playerValues(const u64* cells, u32 player, Values& out) const;
    void thingValues(const u64* cells, const ThingView& thing, Values& out) const;
    // Every state and player value as text, for the editor and debug views: {"state.timer", "2.5"}
    void describe(const u64* cells, u32 playerCount, std::vector<std::pair<std::string, std::string>>& out) const;

    u32 cellsUsed() const;
    u32 stepsLastTick() const;
    size_t memoryUsed() const;

    struct Impl;

private:
    bool build(const Sources& sources, const Setup& setup, Impl*& out);

    Impl* m = nullptr;
    std::string m_error;
    std::vector<Mistake> m_mistakes;
};

} // namespace mealkit::rules
