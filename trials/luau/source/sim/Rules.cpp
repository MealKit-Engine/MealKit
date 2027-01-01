// Between the engine and the Luau rules (assets/rules/main.luau): tells them about the players, and passes their events on.
#include "sim/Systems.h"

#include "mealkit/core/Log.h"

namespace luautrial {
namespace {

void passEvents(World& world) {
    for (const luaurules::Event& e : world.rules.events()) {
        const std::string& name = world.rules.eventNames()[e.kind];
        const auto& names = mealkit::reflect::valueOf<EventKind>().enumNames;
        for (u32 i = 0; i < names.size(); ++i)
            if (name == names[i])
                world.events.push(makeEvent(static_cast<EventKind>(i), e.player < 0 ? kNoPlayer : static_cast<u8>(e.player),
                                            {static_cast<f32>(e.x), 0.0f, static_cast<f32>(e.z)}, 0.0f));
    }
}

} // namespace

u32 rulePlayers(const World& world, luaurules::PlayerView* out) {
    const WorldState& s = world.state;
    for (u32 i = 0; i < s.playerCount; ++i) {
        luaurules::PlayerView& v = out[i];
        v = {};
        v.connected = s.slots[i].connected;
        v.action = (world.inputs[i].buttons & kButtonJump) != 0;
        if (const Pawn* p = playerPawn(s, i)) {
            v.alive = true;
            v.x = p->position.x;
            v.y = p->position.y;
            v.z = p->position.z;
        }
    }
    return s.playerCount;
}

void startRules(World& world, u64 seed) {
    luaurules::PlayerView players[mealkit::session::kMaxPlayers];
    const u32 n = rulePlayers(world, players);
    world.rules.start(world.state.cells.data(), seed, players, n);
    if (!world.rules.error().empty()) MEALKIT_ERROR("Rules: %s", world.rules.error().c_str());
}

void stepRules(World& world) {
    if (!world.rules.loaded()) return;
    luaurules::PlayerView players[mealkit::session::kMaxPlayers];
    const u32 n = rulePlayers(world, players);
    if (!world.rules.tick(world.state.cells.data(), players, n, world.state.tick, world.tickDt) && world.state.tick % world.tickRate == 0)
        MEALKIT_ERROR("Rules: %s", world.rules.error().c_str()); // once a second
    passEvents(world);
}

} // namespace luautrial
