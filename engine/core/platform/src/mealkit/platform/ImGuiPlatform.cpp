// Dear ImGui platform glue from what every window already collects in Input (mouse, fingers, keys, text, scale): macOS, iOS and Android.
// Windows and Linux have their own (win32/, linux/), which also give the editor the cursor shapes and the title bar.
#include "mealkit/platform/ImGuiPlatform.h"

#include "mealkit/platform/Window.h"

#include <imgui.h>

#include <algorithm>
#include <cfloat>
#include <chrono>
#include <string>

namespace mealkit {
namespace {

struct Platform {
    Window* window = nullptr;
    std::chrono::steady_clock::time_point last;
    std::string received; // last text read from the clipboard
    bool textAsked = false;
};

Platform* g = nullptr;

ImGuiKey imguiKey(u32 vk) {
    if (vk >= 'A' && vk <= 'Z') return static_cast<ImGuiKey>(ImGuiKey_A + (vk - 'A'));
    if (vk >= '0' && vk <= '9') return static_cast<ImGuiKey>(ImGuiKey_0 + (vk - '0'));
    if (vk >= 0x70 && vk <= 0x7B) return static_cast<ImGuiKey>(ImGuiKey_F1 + (vk - 0x70));
    if (vk >= 0x60 && vk <= 0x69) return static_cast<ImGuiKey>(ImGuiKey_Keypad0 + (vk - 0x60));
    switch (vk) {
    case key::Backspace: return ImGuiKey_Backspace;
    case key::Tab: return ImGuiKey_Tab;
    case key::Enter: return ImGuiKey_Enter;
    case key::Escape: return ImGuiKey_Escape;
    case key::Space: return ImGuiKey_Space;
    case 0x21: return ImGuiKey_PageUp;
    case 0x22: return ImGuiKey_PageDown;
    case key::End: return ImGuiKey_End;
    case key::Home: return ImGuiKey_Home;
    case key::Left: return ImGuiKey_LeftArrow;
    case key::Up: return ImGuiKey_UpArrow;
    case key::Right: return ImGuiKey_RightArrow;
    case key::Down: return ImGuiKey_DownArrow;
    case 0x2D: return ImGuiKey_Insert;
    case key::Delete: return ImGuiKey_Delete;
    case 0x6A: return ImGuiKey_KeypadMultiply;
    case 0x6B: return ImGuiKey_KeypadAdd;
    case 0x6D: return ImGuiKey_KeypadSubtract;
    case 0x6E: return ImGuiKey_KeypadDecimal;
    case 0x6F: return ImGuiKey_KeypadDivide;
    case 0xBA: return ImGuiKey_Semicolon;
    case 0xBB: return ImGuiKey_Equal;
    case 0xBC: return ImGuiKey_Comma;
    case 0xBD: return ImGuiKey_Minus;
    case 0xBE: return ImGuiKey_Period;
    case 0xBF: return ImGuiKey_Slash;
    case 0xC0: return ImGuiKey_GraveAccent;
    case 0xDB: return ImGuiKey_LeftBracket;
    case 0xDC: return ImGuiKey_Backslash;
    case 0xDD: return ImGuiKey_RightBracket;
    case 0xDE: return ImGuiKey_Apostrophe;
    default: return ImGuiKey_None;
    }
}

const char* getClipboard(ImGuiContext*) {
    if (!clipboardText(g->received)) g->received.clear();
    return g->received.c_str();
}

void setClipboard(ImGuiContext*, const char* text) { setClipboardText(text ? text : ""); }

void addMouse(ImGuiIO& io, const Input& input) {
    const bool left = input.mouseDown(MouseButton::Left);
    io.AddMouseSourceEvent(input.touch() ? ImGuiMouseSource_TouchScreen : ImGuiMouseSource_Mouse);
    // A mouse that turns the camera points at nothing, and neither does a finger that isn't there
    const bool pointing = !g->window->cursorCaptured() && (!input.touch() || left || io.MouseDown[0]);
    if (pointing) io.AddMousePosEvent(input.mouseX(), input.mouseY());
    else io.AddMousePosEvent(-FLT_MAX, -FLT_MAX);
    io.AddMouseButtonEvent(ImGuiMouseButton_Left, left);
    io.AddMouseButtonEvent(ImGuiMouseButton_Right, input.mouseDown(MouseButton::Right));
    io.AddMouseButtonEvent(ImGuiMouseButton_Middle, input.mouseDown(MouseButton::Middle));
    if (input.wheelDelta() != 0.0f) io.AddMouseWheelEvent(0.0f, input.wheelDelta());
    io.MouseDrawCursor = pointing && !input.touch() && !g->window->cursorVisible(); // the game hides the system's pointer
}

void addKeys(ImGuiIO& io, const Input& input) {
    io.AddKeyEvent(ImGuiMod_Ctrl, input.keyDown(key::Control));
    io.AddKeyEvent(ImGuiMod_Shift, input.keyDown(key::Shift));
    io.AddKeyEvent(ImGuiMod_Alt, input.keyDown(key::Alt));
    io.AddKeyEvent(ImGuiMod_Super, input.keyDown(0x5B) || input.keyDown(0x5C)); // Cmd: Dear ImGui takes it for the shortcuts on a Mac
    if (!input.text().empty()) io.AddInputCharactersUTF8(input.text().c_str()); // before the keys: the phone's text dialog sends the text and Enter at once
    for (u32 vk = 0; vk < 256; ++vk)
        if (const ImGuiKey k = imguiKey(vk); k != ImGuiKey_None) io.AddKeyEvent(k, input.keyDown(static_cast<u8>(vk)));
    for (const KeyPress& press : input.presses()) { // pressed and let go within this frame
        const ImGuiKey k = imguiKey(press.vk);
        if (k == ImGuiKey_None || input.keyDown(press.vk)) continue;
        io.AddKeyEvent(k, true);
        io.AddKeyEvent(k, false);
    }
}

} // namespace

bool imguiPlatformInit(Window& window) {
    g = new Platform;
    g->window = &window;
    g->last = std::chrono::steady_clock::now();
    ImGui::GetIO().BackendPlatformName = "mealkit_input";
    ImGuiPlatformIO& pio = ImGui::GetPlatformIO();
    pio.Platform_GetClipboardTextFn = getClipboard;
    pio.Platform_SetClipboardTextFn = setClipboard;
    return true;
}

void imguiPlatformShutdown(Window&) {
    if (!g) return;
    ImGui::GetIO().BackendPlatformName = nullptr;
    ImGuiPlatformIO& pio = ImGui::GetPlatformIO();
    pio.Platform_GetClipboardTextFn = nullptr;
    pio.Platform_SetClipboardTextFn = nullptr;
    delete g;
    g = nullptr;
}

void imguiPlatformNewFrame() {
    if (!g) return;
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(static_cast<float>(g->window->width()), static_cast<float>(g->window->height()));
    const auto now = std::chrono::steady_clock::now();
    io.DeltaTime = std::max(1e-6f, std::chrono::duration<float>(now - g->last).count());
    g->last = now;
    const Input& input = g->window->input();
    addMouse(io, input);
    addKeys(io, input);
    if (input.touch()) { // no keyboard: the system's text dialog, as for a text field of the game (whose own setTextInput is over by now)
        if (io.WantTextInput) g->window->setTextInput(true, {}, 255);
        else if (g->textAsked) g->window->setTextInput(false, {}, 0);
        g->textAsked = io.WantTextInput;
    }
}

f32 imguiDpiScale(Window& window) {
    const f32 dpi = window.input().dpi();
    return std::max(1.0f, dpi / (window.input().touch() ? 160.0f : 96.0f)); // phones are held closer
}

void imguiSetCaption(Window&, u32, bool) {}

bool imguiSystemLight() { return false; }

} // namespace mealkit
