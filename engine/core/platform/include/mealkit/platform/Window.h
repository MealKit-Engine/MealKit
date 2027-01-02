#pragma once

#include "mealkit/core/Types.h"
#include "mealkit/platform/Input.h"

#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace mealkit {

constexpr u32 kDefaultCaptionColor = 0xFFFFFFFFu;

// How the window first appears. NoFocus: shown behind the other windows without taking focus (automated captures and benchmarks
// must not interrupt the person working). Hidden: never shown (the renderer still presents to it); other platforms may ignore both
enum class WindowShow : u8 { Normal, NoFocus, Hidden };

struct WindowDesc {
    const char* title = "MealKit";
    u32 width = 1280; // client area size (physical pixels)
    u32 height = 720;
    // Title bar color (0xRRGGBB). If set, turns on the dark title bar (white text/buttons), and on Windows 11 paints it in this color
    u32 captionColor = kDefaultCaptionColor;
    WindowShow show = WindowShow::Normal;
    bool acceptFiles = false; // files dragged from the file manager may be let go on the window (takeFileDrop). Windows and Linux only
};

// Files let go on the window: full paths (UTF-8) and where in the client area
struct FileDrop {
    std::vector<std::string> files;
    u32 unreadable = 0; // offered things that aren't files of this computer (a web address), or a list that couldn't be read
    i32 x = 0, y = 0;
};

// Window mode (settings screen). Fullscreen is a borderless window the size of the monitor (flip model swap chains have the same latency without exclusive fullscreen)
enum class WindowMode : u8 { Windowed, Borderless, Fullscreen };

struct DisplaySize {
    u32 width = 0, height = 0;
};

// Position and size of the restored window plus the maximized flag (width 0 = none saved)
struct WindowPlacement {
    i32 x = 0, y = 0, width = 0, height = 0;
    bool maximized = false;
};

// Native window handle for the RHI on Linux (X11): nativeHandle() points at this
struct XlibWindowHandle {
    void* display = nullptr;  // Display*
    unsigned long window = 0; // X11 Window
    // mkrhi::XlibWindow has these two for a native Wayland window (mkrender 0.35.0). The engine's window is X11, so they stay null
    void* waylandDisplay = nullptr;
    void* waylandSurface = nullptr;
};

// Native window handle for the RHI in a browser: the page's canvas (same layout as mkrhi::WebCanvas)
struct WebCanvasHandle {
    const char* selector = "#canvas";
};

// Hook letting other modules (editor UI etc.) see window messages first. Returning nonzero treats the message as handled.
// Windows: (hwnd, msg, wparam, lparam). Linux: (XEvent*, event type, 0, 0). macOS: (NSEvent*, NSEventType, 0, 0)
using MessageHook = std::intptr_t (*)(void* user, void* hwnd, u32 msg, std::uintptr_t wparam, std::intptr_t lparam);

class Window {
public:
    Window() = default;
    ~Window();
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;

    bool create(const WindowDesc& desc);

    // Processes messages and updates input state. false when the window is closed.
    bool pumpMessages();

    // A phone app in the background is stopped (Android, iOS): pumpMessages calls this with true, waits until the app is in front again, and calls it
    // with false. Short work only: the system allows a few seconds. Other platforms never call it
    void setSuspendHandler(std::function<void(bool away)> handler) { m_suspend = std::move(handler); }

    // Long work before the first frame (the renderer's start). On Android it runs on a thread of its own while the system's events are answered
    // here: after 5 seconds without an answer Android offers the player to close the app. Other platforms just do it
#if defined(__ANDROID__)
    void whileAnswering(const std::function<void()>& work);
#else
    void whileAnswering(const std::function<void()>& work) { work(); }
#endif

    void* nativeHandle() const { return m_hwnd; } // Windows: HWND, Linux: XlibWindowHandle*, macOS, iOS: CAMetalLayer*, Android: ANativeWindow*, browser: WebCanvasHandle*
    u32 width() const { return m_width; }
    u32 height() const { return m_height; }
    bool minimized() const { return m_minimized; }
    bool focused() const { return m_focused; }
    bool consumeResize(); // true only once after the size changes
    // true only once after nativeHandle() became a new window (Android makes one when the app comes back or the screen turns;
    // the renderer moves to it with setWindow). Other platforms keep one window
    bool consumeWindowChange() {
        const bool changed = m_windowChanged;
        m_windowChanged = false;
        return changed;
    }
    void close();         // the next pumpMessages returns false (the game menu's [Quit])
    // Takes a close back: the window is still there (the editor asks about unsaved work first)
    void keepOpen() { m_quit = false; }

    void setTitle(const char* utf8);
    void setCursorCaptured(bool captured); // hide cursor + hold it at the window center, mouse movement still arrives as input().mouseDeltaX/Y (camera rotation)
    bool cursorCaptured() const { return m_captured; }
    // Hide or show the cursor without holding it: it still moves freely and input().mouseX/Y are its position (a game that draws its own
    // pointer on a free mouse). Independent of setCursorCaptured;  Cheap to call every frame (no change, no work)
    void setCursorVisible(bool visible);
    bool cursorVisible() const { return !m_cursorHidden; }
    // Change window mode/size. Only windowed mode uses width×height (client area); others use the whole monitor the window is on
    void setMode(WindowMode mode, u32 width, u32 height);
    WindowMode mode() const { return m_mode; }
    // Resolutions supported by the monitor the window is on (largest first, no duplicates)
    std::vector<DisplaySize> displaySizes() const;
    // Saved and restored between runs. The OS moves a placement from a missing monitor back on screen
    WindowPlacement placement() const;
    void setPlacement(const WindowPlacement& placement);

    Input& input() { return m_input; }
    // The oldest drop not taken yet (WindowDesc::acceptFiles). false when there is none
    bool takeFileDrop(FileDrop& out) {
        if (m_drops.empty()) return false;
        out = std::move(m_drops.front());
        m_drops.erase(m_drops.begin());
        return true;
    }
    // A text input widget is being typed in (the game sets this from its UI every frame). `current` is the field's text and
    // maxChars its character limit, read once when active turns on. Where the person has no keyboard (Android, iOS) the window asks
    // for the text in a system dialog and answers through input(): backspaces for `current`, the new text, then Enter (OK) or
    // Esc (cancel), as if it was typed. Other platforms type on the keyboard and ignore this
    void setTextInput(bool active, const std::string& current, u32 maxChars) {
        if (active && !m_textActive) {
            m_textCurrent = current;
            m_textMax = maxChars;
        }
        m_textActive = active;
    }
    bool textInputActive() const { return m_textActive; }
    void setMessageHook(MessageHook hook, void* user);

    // Called from WndProc (Linux: for each XEvent, macOS: for each NSEvent).
    std::intptr_t handleMessage(void* hwnd, u32 msg, std::uintptr_t wparam, std::intptr_t lparam);

private:
    void* m_hwnd = nullptr;
    void* m_platform = nullptr; // per-OS state (Linux: X11 connection, input method, atoms; macOS: NSWindow, view, layer)
    u32 m_width = 0;
    u32 m_height = 0;
    bool m_minimized = false;
    bool m_focused = true;
    bool m_resized = false;
    bool m_windowChanged = false;
    bool m_quit = false;
    bool m_captured = false;
    bool m_cursorHidden = false;
    u32 m_highSurrogate = 0; // WM_CHAR: the first half of a UTF-16 character arriving in two parts
    WindowMode m_mode = WindowMode::Windowed;
    bool m_textActive = false; // setTextInput
    std::string m_textCurrent;
    u32 m_textMax = 0;
    Input m_input;
    std::vector<FileDrop> m_drops;
    std::function<void(bool)> m_suspend;
    MessageHook m_hook = nullptr;
    void* m_hookUser = nullptr;
};

// The clipboard's text (UTF-8), through the window made last. false when there is none. A browser gives what was pasted into the page last;
// Android and iOS keep the text inside the game (iOS also gives what the game copies to other apps)
bool clipboardText(std::string& out);
void setClipboardText(const std::string& text);

} // namespace mealkit
