#pragma once

#include "mealkit/core/Types.h"

#include <string>
#include <vector>

namespace mealkit {

// Win32 virtual key codes. Letter keys use the uppercase character as is, like 'W'.
namespace key {
inline constexpr u8 Backspace = 0x08;
inline constexpr u8 Tab = 0x09;
inline constexpr u8 Enter = 0x0D;
inline constexpr u8 Shift = 0x10;
inline constexpr u8 Control = 0x11;
inline constexpr u8 Alt = 0x12;
inline constexpr u8 Escape = 0x1B;
inline constexpr u8 Space = 0x20;
inline constexpr u8 End = 0x23;
inline constexpr u8 Home = 0x24;
inline constexpr u8 Left = 0x25;
inline constexpr u8 Up = 0x26;
inline constexpr u8 Right = 0x27;
inline constexpr u8 Down = 0x28;
inline constexpr u8 Delete = 0x2E;
inline constexpr u8 F1 = 0x70;
inline constexpr u8 F2 = 0x71;
inline constexpr u8 F3 = 0x72;
inline constexpr u8 F4 = 0x73;
inline constexpr u8 F11 = 0x7A;
inline constexpr u8 F9 = 0x78;
inline constexpr u8 F12 = 0x7B;
} // namespace key

// One press of a key as text editing needs it: in order, key repeat included
struct KeyPress {
    u8 vk = 0;
    bool shift = false;
    bool command = false; // the key of shortcuts: Ctrl, on macOS Cmd
    bool word = false;    // with arrows and deleting, a word at a time: Ctrl, on macOS Option
};

enum class MouseButton : u8 { Left = 0, Right = 1, Middle = 2 };

// A finger on the screen, in pixels of the window. The id is the same as long as it stays down
struct Finger {
    u32 id = 0;
    f32 x = 0, y = 0;
};

// Pixels at each edge that a notch, rounded corners or system bars cover
struct SafeArea {
    f32 top = 0, right = 0, bottom = 0, left = 0;
};

// What the game runs on, as far as the window can tell
enum class DeviceKind : u8 { Desktop, Phone, Tablet, Handheld, Tv, Headset };

class Input {
public:
    bool keyDown(u8 vk) const { return m_keys[vk]; }
    bool keyPressed(u8 vk) const { return m_keys[vk] && !m_prevKeys[vk]; }
    bool mouseDown(MouseButton b) const { return m_mouse[static_cast<u8>(b)]; }
    bool mousePressed(MouseButton b) const {
        const u8 i = static_cast<u8>(b);
        return m_mouse[i] && !m_prevMouse[i];
    }
    f32 mouseDeltaX() const { return m_dx; } // Raw Input: pixel movement without acceleration
    f32 mouseDeltaY() const { return m_dy; }
    f32 wheelDelta() const { return m_wheel; } // in notches (+ = up)
    // Cursor position (pixels inside the window, top left is 0). Whether it moved this frame
    f32 mouseX() const { return m_x; }
    f32 mouseY() const { return m_y; }
    bool mouseMoved() const { return m_moved; }
    // Text typed this frame (UTF-8, including characters finished composing in the Korean IME, no control characters) and backspace count (including key repeat). For text input widgets
    const std::string& text() const { return m_text; }
    u32 backspaces() const { return m_backspaces; }
    // The text is a whole new value of the field being typed in, not something typed at its caret (the text dialog of Android and iOS)
    bool textReplaces() const { return m_textReplaces; }
    // The keys pressed this frame, repeats included (keyPressed gives a held key once)
    const std::vector<KeyPress>& presses() const { return m_presses; }
    // The pointer is a finger (Android, iOS): UI scroll areas scroll by dragging, and there may be no hardware keyboard
    bool touch() const { return m_touch; }
    // The fingers on the screen besides the first one, which is the mouse (Android, iOS). The second is the right mouse button too
    const std::vector<Finger>& fingers() const { return m_fingers; }
    // How fine the screen is, in dots an inch: what the system reports, times 96 per scale step on a desktop and in a browser. And what it is
    f32 dpi() const { return m_dpi; }
    DeviceKind device() const { return m_device; }
    const SafeArea& safeArea() const { return m_safeArea; } // iOS. Elsewhere nothing is covered

    // --- Used internally by Window ---
    void beginFrame() {
        for (int i = 0; i < 256; ++i) m_prevKeys[i] = m_keys[i];
        for (int i = 0; i < 3; ++i) m_prevMouse[i] = m_mouse[i];
        m_dx = m_dy = m_wheel = 0.0f;
        m_moved = false;
        m_text.clear();
        m_backspaces = 0;
        m_textReplaces = false;
        m_presses.clear();
    }
    void addText(u32 codepoint) { // one character (appended as UTF-8)
        if (codepoint == 8) {
            ++m_backspaces;
            return;
        }
        if (codepoint < 0x20 || codepoint == 0x7F || codepoint > 0x10FFFF) return;
        if (codepoint < 0x80) {
            m_text += static_cast<char>(codepoint);
        } else if (codepoint < 0x800) {
            m_text += static_cast<char>(0xC0 | (codepoint >> 6));
            m_text += static_cast<char>(0x80 | (codepoint & 0x3F));
        } else if (codepoint < 0x10000) {
            m_text += static_cast<char>(0xE0 | (codepoint >> 12));
            m_text += static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F));
            m_text += static_cast<char>(0x80 | (codepoint & 0x3F));
        } else {
            m_text += static_cast<char>(0xF0 | (codepoint >> 18));
            m_text += static_cast<char>(0x80 | ((codepoint >> 12) & 0x3F));
            m_text += static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F));
            m_text += static_cast<char>(0x80 | (codepoint & 0x3F));
        }
    }
    void setTouch(bool touch) { m_touch = touch; }
    void setFinger(u32 id, f32 x, f32 y) {
        for (Finger& f : m_fingers)
            if (f.id == id) return void(f = {id, x, y});
        m_fingers.push_back({id, x, y});
    }
    void liftFinger(u32 id) {
        for (size_t i = 0; i < m_fingers.size(); ++i)
            if (m_fingers[i].id == id) return void(m_fingers.erase(m_fingers.begin() + static_cast<std::ptrdiff_t>(i)));
    }
    void setDisplay(f32 dpi, DeviceKind device) {
        m_dpi = dpi > 0.0f ? dpi : 96.0f;
        m_device = device;
    }
    void setSafeArea(const SafeArea& area) { m_safeArea = area; }
    void setTextReplaces() { m_textReplaces = true; }
    void setKey(u8 vk, bool down) {
        m_keys[vk] = down;
        if (!down) return;
#if defined(__APPLE__)
        m_presses.push_back({vk, m_keys[key::Shift], m_keys[0x5B], m_keys[key::Alt]}); // 0x5B: Cmd
#else
        m_presses.push_back({vk, m_keys[key::Shift], m_keys[key::Control], m_keys[key::Control]});
#endif
    }
    void setMouse(MouseButton b, bool down) { m_mouse[static_cast<u8>(b)] = down; }
    void addMouseDelta(f32 dx, f32 dy) {
        m_dx += dx;
        m_dy += dy;
    }
    void addWheel(f32 notches) { m_wheel += notches; }
    void setMousePosition(f32 x, f32 y) {
        m_moved = m_moved || x != m_x || y != m_y;
        m_x = x;
        m_y = y;
    }
    void clear() {
        for (bool& k : m_keys) k = false;
        for (bool& b : m_mouse) b = false;
        m_fingers.clear();
    }

private:
    bool m_keys[256] = {};
    bool m_prevKeys[256] = {};
    bool m_mouse[3] = {};
    bool m_prevMouse[3] = {};
    f32 m_dx = 0.0f, m_dy = 0.0f, m_wheel = 0.0f;
    f32 m_x = -1.0f, m_y = -1.0f;
    bool m_moved = false;
    bool m_touch = false;
    std::vector<Finger> m_fingers;
    f32 m_dpi = 96.0f;
    DeviceKind m_device = DeviceKind::Desktop;
    SafeArea m_safeArea;
    std::string m_text;
    u32 m_backspaces = 0;
    bool m_textReplaces = false;
    std::vector<KeyPress> m_presses;
};

} // namespace mealkit
