#include "view/Hud.h"

#include "sim/Systems.h"

using namespace mealkit;

namespace sandbox {

void fillHud(World& world, u32 player, const std::string& mistake, HudVm& vm) {
    vm.text = !mistake.empty() ? mistake : world.rules.error(); // the rules stopped
    if (!vm.text.empty() || !world.rules.loaded()) return;
    rules::PlayerView players[session::kMaxPlayers];
    const u32 n = rulePlayers(world, players);
    vm.text = world.rules.hud(world.state.cells.data(), players, n, player);
}

} // namespace sandbox
