#include "mealkit/platform/ImGuiPlatform.h"

#include "mealkit/platform/Window.h"

#include <imgui.h>
#include <imgui_impl_win32.h>
#include <windows.h>
#include <dwmapi.h>

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

namespace mealkit {
namespace {
std::intptr_t messageHook(void*, void* hwnd, u32 msg, std::uintptr_t wparam, std::intptr_t lparam) {
    return ImGui_ImplWin32_WndProcHandler(static_cast<HWND>(hwnd), msg, wparam, lparam);
}
} // namespace

bool imguiPlatformInit(Window& window) {
    if (!ImGui_ImplWin32_Init(window.nativeHandle())) return false;
    window.setMessageHook(messageHook, nullptr);
    return true;
}

void imguiPlatformShutdown(Window& window) {
    ImGui_ImplWin32_Shutdown();
    window.setMessageHook(nullptr, nullptr);
}

void imguiPlatformNewFrame() { ImGui_ImplWin32_NewFrame(); }

f32 imguiDpiScale(Window& window) { return ImGui_ImplWin32_GetDpiScaleForHwnd(window.nativeHandle()); }

void imguiSetCaption(Window& window, u32 rgb, bool light) {
    const HWND hwnd = static_cast<HWND>(window.nativeHandle());
    const BOOL dark = light ? FALSE : TRUE;
    const COLORREF caption = RGB((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF);
    DwmSetWindowAttribute(hwnd, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &dark, sizeof(dark));
    DwmSetWindowAttribute(hwnd, 35 /* DWMWA_CAPTION_COLOR */, &caption, sizeof(caption));
}

bool imguiSystemLight() {
    DWORD light = 0, size = sizeof(light);
    return RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr,
                        &light, &size) == ERROR_SUCCESS && light != 0;
}

} // namespace mealkit
