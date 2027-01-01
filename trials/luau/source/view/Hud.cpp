#include "view/Hud.h"

#include "sim/Systems.h"

using namespace mealkit;

namespace luautrial {

void fillHud(World& world, u32 player, const std::string& error, HudVm& vm) {
    luaurules::PlayerView players[session::kMaxPlayers];
    const u32 n = rulePlayers(world, players);
    vm.text = !error.empty() ? error : world.rules.loaded() ? world.rules.hud(world.state.cells.data(), players, n, player) : world.rules.error();
    vm.time = static_cast<f32>(world.state.tick) / static_cast<f32>(reflect::tickRate());
}

} // namespace luautrial
