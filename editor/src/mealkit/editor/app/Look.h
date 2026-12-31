#pragma once

#include <string>

namespace mealkit {
class Window;
}

// The theme and sizes every program of the suite shares (MkKit Appearance.h), in the editor's window.
namespace mealkit::editor {

// Before the first window: the user's look, or the default one for automated runs. theme: "light" and so on for this run only (--theme)
void startLook(bool automated, const std::string& theme);
// Once a frame before the ImGui frame: follows the settings, the system's preference and the monitor's scale. True when the style was
// set anew (spacing changes on top of it are gone)
bool updateLook(Window& window);

} // namespace mealkit::editor
