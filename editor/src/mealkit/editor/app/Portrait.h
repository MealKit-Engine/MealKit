#pragma once

#include "mealkit/core/Types.h"
#include "mealkit/editor/project/Project.h"

#include <string>

namespace mealkit::editor {

// MkEditor --portrait <model> <png>: a picture of one model on a transparent background (dialogue portraits, roster icons)
struct PortraitOptions {
    std::string model;          // relative to assets
    std::string png;            // where the picture goes
    u32 width = 768, height = 1024;
    std::string framing = "bust"; // bust (head and chest) | half (to the hips) | full (the whole model)
    f32 yaw = 0.0f;             // degrees the camera goes around the model from its front
    std::string clip;           // pose: "<clip> [seconds]" of the model, empty: its idle clip, or as modeled without one
};

// 0: saved. Needs a window and a GPU, like --ui-render
int renderPortrait(const ProjectInfo& project, const PortraitOptions& options);

} // namespace mealkit::editor
