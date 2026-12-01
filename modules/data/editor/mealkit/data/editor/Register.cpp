// Vendored copy of module-data v0.1.14; change it in that repo (tools\module.ps1 update), not here.
#include "mealkit/data/editor/TablesPanel.h"

#include <memory>

// Adds this module's editor panel (editor Panel.h; called from the engine build's generated createModulePanels())
namespace mealkit::editor {

void registerDataPanels(PanelList& panels) {
    panels.push_back(std::make_unique<TablesPanel>());
}

} // namespace mealkit::editor
