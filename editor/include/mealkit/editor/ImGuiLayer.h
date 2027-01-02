#pragma once

#include "mealkit/core/Types.h"
#include "mealkit/debug/ImGuiLayer.h"
#include "mealkit/editor/Icons.h"

#include <mkkit/Controls.h>

namespace mealkit::editor {

// Title bar color of editor windows (0xRRGGBB). Matches the ImGui menu bar color (MenuBarBg in applyStyle)
constexpr u32 kEditorCaptionColor = 0x111111; // gray 1 of docs/TOOL_DESIGN.md 3.1, the gutter

using ImGuiLayer = debug::ImGuiLayer;

// Every checkbox and radio button goes through these, never ImGui::Checkbox/RadioButton (docs/TOOL_DESIGN.md 3.2); the
// drawing is the suite's (MkKit)
using mkkit::checkbox;
using mkkit::radioButton;

} // namespace mealkit::editor
