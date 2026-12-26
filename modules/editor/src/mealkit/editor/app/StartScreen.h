// Vendored copy of module-editor v0.2.81; change it in that repo (tools\module.ps1 update), not here.
#pragma once

#include "mealkit/core/Types.h"

#include <string>

namespace mealkit {
class Window;
namespace render {
class Renderer;
}
} // namespace mealkit

namespace mealkit::editor {

struct StartScreenOptions {
    std::string engineDirectory; // for the icon font and the default project picture, and the editor of projects on this engine
    u32 frames = 0;              // automated runs: stop after this many frames
    std::string capturePath;     // automated runs: save the last frame
};

// The editor without a project: the suite's start screen (mkkit::ProjectPicker) in the editor's window until a project is picked.
// Returns the folder of a project this engine opens. Blank: the window was closed, or the project's own engine opened it in its editor.
// New projects and engines are MkManager's: the File menu starts it
std::string runStartScreen(Window& window, render::Renderer& renderer, const StartScreenOptions& options);

} // namespace mealkit::editor
