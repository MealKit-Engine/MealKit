// Vendored copy of module-render v0.15.1; change it in that repo (tools\module.ps1 update), not here.
#include "mealkit/render/editor/LookdevPanel.h"

#include <memory>

// Adds this module's editor panel (editor Panel.h; called from the engine build's generated createModulePanels())
namespace mealkit::editor {

void registerRenderPanels(PanelList& panels) {
    panels.push_back(std::make_unique<LookdevPanel>());
}

} // namespace mealkit::editor
