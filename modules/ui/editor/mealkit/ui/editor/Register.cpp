// Vendored copy of module-ui v0.1.19; change it in that repo (tools\module.ps1 update), not here.
#include "mealkit/ui/editor/UiPanel.h"

#include <memory>

// Adds this module's editor panel (editor Panel.h; called from the engine build's generated createModulePanels())
namespace mealkit::editor {

void registerUiPanels(PanelList& panels) {
    panels.push_back(std::make_unique<UiPanel>());
}

} // namespace mealkit::editor
