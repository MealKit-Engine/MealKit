#pragma once

#include "mealkit/core/Types.h"

// Window/input glue for the debug UI (Dear ImGui). Only in MEALKIT_DEBUG_UI builds (Windows: imgui_impl_win32, Linux: X11,
// elsewhere platform/ImGuiPlatform.cpp from the window's Input).
// The drawing side is handled by the RHI (imgui* in mealkit/rhi/Rhi.h).
namespace mealkit {

class Window;

// Call after creating the ImGui context. Installs a hook that passes window messages to ImGui
bool imguiPlatformInit(Window& window);
void imguiPlatformShutdown(Window& window);
void imguiPlatformNewFrame();
f32 imguiDpiScale(Window& window); // scale of the monitor the window is on (1.0 = 96 DPI)
void imguiSetCaption(Window& window, u32 rgb, bool light); // the title bar like the theme (rgb: 0xRRGGBB, where the system lets a program choose)
bool imguiSystemLight(); // the system prefers light windows. Linux asks the desktop once per run

} // namespace mealkit
