#pragma once

#include "mealkit/asset/ModelCache.h"
#include "mealkit/core/Math.h"
#include "mealkit/session/Session.h"
#include "mealkit/physics/PhysicsWorld.h"
#include "mealkit/rules/Rules.h"
#include "mealkit/scene/Scene.h"
#include "mealkit/sim/Movement.h"
#include "mealkit/sim/Pool.h"
#include "mealkit/sim/TickEvents.h"
#include "mealkit/sim/TickTimer.h"
#include "sim/Objects.h"
#include "sim/Tuning.h"

#include <vector>

// Deterministic simulation (physics: Jolt). One character per player walks on the scene's solid objects;
// the game itself is in assets/rules/main.luau (Rules.cpp connects the two).
// sim/ folder rules (checked by SimCheck at build time): no CRT trig, real time, rand, renderer/platform headers, or mutable global state.
// State is declared with MEALKIT_FIELD: the hash (desync detection), snapshots (rewind/shadow simulation), and the editor [State] panel use it as is.
// Objects created and destroyed mid-match use Pool<T>, "after N ticks" uses TickTimer, and things to tell the view use world.events.
namespace sandbox {

using mealkit::f32;
using mealkit::i8;
using mealkit::u32;
using mealkit::u64;
using mealkit::u8;
using mealkit::Vec3;
using mealkit::sim::Id;
using mealkit::sim::TickTimer;

// GameInput::buttons, by bit. The rules know them by these names: p.jump, pressed(p, "action")
inline constexpr u8 kButtonJump = 1;
inline constexpr u8 kButtonAction = 2;
inline constexpr const char* kButtonNames[] = {"jump", "action"};

// Player input sent over the network (8 bytes). The client turns the camera-relative stick into a quantized world direction.
struct GameInput {
    i8 moveX = 0; // -127..127
    i8 moveZ = 0;
    u8 buttons = 0;
    u8 reserved[5] = {};
};
static_assert(sizeof(GameInput) == mealkit::session::kInputBytes);

// A character in the world. Disappears when it falls, and a new one appears on respawn.
MEALKIT_STRUCT(Pawn) {
    MEALKIT_FIELD(u32, player, 0, "Player slot");
    MEALKIT_FIELD(Vec3, position, {}, "Position");
    MEALKIT_FIELD(Vec3, velocity, {}, "Velocity");
    MEALKIT_FIELD(mealkit::sim::Mover, mover, {}, "Movement (mode, physics body, on the ground)");
};

// A connected person. Persists through the match.
MEALKIT_STRUCT(PlayerSlot) {
    MEALKIT_FIELD(bool, connected, false, "Connected");
    MEALKIT_FIELD(u32, score, 0, "Score");
    MEALKIT_FIELD(Id<Pawn>, pawn, {}, "Character (none: waiting to respawn)");
    MEALKIT_FIELD(TickTimer, respawn, {}, "Respawn");
};

// Simulation → view notifications (sound/effects). sim/ only writes them. The feedback table (assets/feedback.table) chooses feedback by kind name.
MEALKIT_ENUM(EventKind, u8, Spawn, Jump, Fall);
inline constexpr u8 kNoPlayer = 0xFF;

MEALKIT_STRUCT(GameEvent) {
    MEALKIT_FIELD(EventKind, kind, EventKind::Spawn, "Kind");
    MEALKIT_FIELD(u8, player, kNoPlayer, "Player slot");
    MEALKIT_FIELD(Vec3, position, {}, "Position");
    MEALKIT_FIELD(f32, value, 0.0f, "Value (what it means depends on the kind)");
};

inline GameEvent makeEvent(EventKind kind, u8 player, Vec3 position, f32 value) {
    GameEvent e;
    e.kind = kind;
    e.player = player;
    e.position = position;
    e.value = value;
    return e;
}
inline constexpr u32 kMaxEventsPerTick = 32;
inline constexpr u32 kRuleCells = 4096; // room for what the rules declare (8 bytes each); the rules say when it is too little

MEALKIT_STRUCT(WorldState) {
    MEALKIT_FIELD(u32, tick, 0, "Tick");
    MEALKIT_FIELD(u32, playerCount, 0, "Player count");
    MEALKIT_ARRAY(PlayerSlot, mealkit::session::kMaxPlayers, slots, "Player slot");
    MEALKIT_FIELD(mealkit::sim::Pool<Pawn>, pawns, {}, "Characters");
    MEALKIT_ARRAY(u64, kRuleCells, cells, "Everything the rules keep"); // hashed, saved and sent to late joiners like the rest
};

// The whole simulation. sim/ system functions (Systems.h) take only this (World&).
struct World {
    World() = default;
    World(const World&) = delete;
    World& operator=(const World&) = delete;

    // physicsThreads = 0 matches the core count (results are independent of thread count)
    void reset(u64 seed, u32 playerCount, const Tuning& tuning, const mealkit::scene::Scene& scene,
               mealkit::asset::ModelCache& models, const mealkit::rules::Sources& sources, u32 tickRate, u32 physicsThreads = 0);
    // Changed rules while playing alone. On a mistake the old ones stay, and rules.error() tells
    bool reloadRules(const mealkit::rules::Sources& sources);
    // Changes tuning mid-match (editor solo play only)
    void setTuning(const Tuning& value);
    void step(const mealkit::session::TickInputs& inputs);
    u64 hash() const;
    u32 activeBodies() const { return physics.activeBodyCount(); }

    // Data decided at match start
    u32 tickRate = 30;
    f32 tickDt = 1.0f / 30.0f; // const-ok: default (reset sets it from the project tick rate)
    std::vector<Vec3> spawns;  // the scene's spawn points
    std::vector<mealkit::rules::Place> places; // every named object of the scene: places("Crate")
    Tuning tuning;

    // State
    WorldState state;
    mealkit::rules::Rules rules; // keeps nothing between ticks: what the rules remember is in state.cells and the physics
    GameInput inputs[mealkit::session::kMaxPlayers] = {}; // this tick's inputs (filled at the start of step)
    mealkit::physics::PhysicsWorld physics;

    // This tick's view notifications (cleared at the start of step, not hashed)
    mealkit::sim::TickEvents<GameEvent, kMaxEventsPerTick> events;
};

// The character a player slot has (nullptr while waiting to respawn). Also used by the view side (read only)
const Pawn* playerPawn(const WorldState& state, u32 slot);

} // namespace sandbox
