// Between the engine and the game's rules (assets/rules/main.luau, docs/RULES.md in the engine): tells them about the players and does what they ask.
#include "sim/Systems.h"

#include "mealkit/core/Log.h"

namespace sandbox {

namespace rules = mealkit::rules;

u32 rulePlayers(const World& world, rules::PlayerView* out) {
    const WorldState& s = world.state;
    for (u32 i = 0; i < s.playerCount; ++i) {
        rules::PlayerView& v = out[i];
        v = {};
        v.connected = s.slots[i].connected;
        v.moveX = static_cast<f32>(world.inputs[i].moveX) / 127.0f; // const-ok: input quantization
        v.moveZ = static_cast<f32>(world.inputs[i].moveZ) / 127.0f; // const-ok: input quantization
        v.buttons = world.inputs[i].buttons;
        if (const Pawn* p = playerPawn(s, i)) {
            v.alive = true;
            v.position = p->position;
            v.velocity = p->velocity;
            v.body = p->mover.body;
        }
    }
    return s.playerCount;
}

namespace {

void applyChanges(World& world) { // move() and push() of a player
    for (auto [id, p] : world.state.pawns) {
        const rules::PlayerChange& c = world.rules.changes()[p.player];
        if (c.moved) {
            world.physics.setTransform(p.mover.body, c.position, {});
            p.position = c.position;
        }
        if (lengthSq(c.push) > 0.0f) mealkit::sim::setMoverVelocity(world.physics, p.mover, mealkit::sim::moverVelocity(world.physics, p.mover) + c.push);
    }
}

} // namespace

void startRules(World& world, const rules::Sources& sources, u64 seed) {
    rules::Setup setup;
    setup.cells = kRuleCells;
    setup.buttons.assign(std::begin(kButtonNames), std::end(kButtonNames));
    setup.places = world.places;
    setup.physics = &world.physics;
    if (world.rules.load(sources, setup)) {
        rules::PlayerView players[mealkit::session::kMaxPlayers];
        const u32 n = rulePlayers(world, players);
        world.rules.start(world.state.cells.data(), seed, players, n);
        applyChanges(world);
    }
    if (!world.rules.error().empty()) MEALKIT_ERROR("Rules: %s", world.rules.error().c_str());
}

void stepRules(World& world) {
    if (!world.rules.loaded()) return;
    rules::PlayerView players[mealkit::session::kMaxPlayers];
    const u32 n = rulePlayers(world, players);
    if (!world.rules.tick(world.state.cells.data(), players, n, world.tickDt) && world.state.tick % world.tickRate == 0)
        MEALKIT_ERROR("Rules: %s", world.rules.error().c_str()); // once a second
    applyChanges(world);
}

} // namespace sandbox
