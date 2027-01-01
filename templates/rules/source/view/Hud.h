#pragma once

#include "sim/World.h"
#include "view/ViewTuning.h"

#include "mealkit/core/Reflect.h"

#include <string>

// View models for game screen UI (mealkit/ui/Ui.h). The view side fills state → view model every frame, and assets/ui/*.ui binds by field name.
namespace sandbox {

// assets/ui/hud.ui
MEALKIT_VIEWMODEL(HudVm) {
    MEALKIT_FIELD(std::string, text, {}, "What rules.hud(p) returns, or the mistake in the rules");
};

// State → HUD (every frame)
void fillHud(World& world, u32 player, const std::string& mistake, HudVm& vm);

} // namespace sandbox
