// Vendored copy of module-audio 0.1.21; change it in that repo (tools\module.ps1 update), not here.
#include "mealkit/audio/editor/SoundPanel.h"

#include <memory>

// Adds this module's editor panel (editor Panel.h; called from the engine build's generated createModulePanels())
namespace mealkit::editor {

void registerAudioPanels(PanelList& panels) {
    panels.push_back(std::make_unique<SoundPanel>());
}

} // namespace mealkit::editor
