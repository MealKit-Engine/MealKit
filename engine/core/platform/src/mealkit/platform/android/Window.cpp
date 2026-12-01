// Android window: the NativeActivity's ANativeWindow (nativeHandle() is the ANativeWindow* the Vulkan surface is made from).
// pumpMessages polls the activity's looper without blocking; native_app_glue calls onAppCmd/onInputEvent from there, and the
// events are queued and applied after Input::beginFrame like the other platforms.
// Touch: the first finger is the left mouse button at its position (menus, UI), a second finger the right button. The back
// button is Esc. The window goes away when the app goes to the background and is made anew when it comes back or the screen
// turns: in between the window counts as minimized (nothing is drawn), then consumeWindowChange tells the game loop to move the
// renderer to the new one (Renderer::setWindow). The game keeps running in the background like a minimized desktop window.
#include "mealkit/platform/Window.h"

#include "Android.h"
#include "mealkit/core/Log.h"

#include <android/input.h>
#include <android/native_window.h>
#include <android_native_app_glue.h>

#include <vector>

namespace mealkit {
namespace {

enum class EventKind : u8 { Button, Move, Key, Focus, Blur, WindowLost, WindowNew };

struct Event {
    EventKind kind;
    bool down = false;
    u32 value = 0; // mouse button, key
    f32 x = 0.0f, y = 0.0f;
};

struct AndroidState {
    std::vector<Event> events;
    i32 primaryPointer = -1, secondPointer = -1;
    f32 lastX = 0.0f, lastY = 0.0f;
};

AndroidState* g_state = nullptr; // the window the glue callbacks feed (one per process)

void onAppCmd(android_app*, int32_t cmd) {
    if (!g_state) return;
    switch (cmd) {
    case APP_CMD_GAINED_FOCUS: g_state->events.push_back({EventKind::Focus}); break;
    case APP_CMD_LOST_FOCUS: g_state->events.push_back({EventKind::Blur}); break;
    case APP_CMD_TERM_WINDOW: g_state->events.push_back({EventKind::WindowLost}); break;
    case APP_CMD_INIT_WINDOW: g_state->events.push_back({EventKind::WindowNew}); break;
    default: break;
    }
}

int32_t onInputEvent(android_app*, AInputEvent* event) {
    if (!g_state) return 0;
    AndroidState& s = *g_state;
    if (AInputEvent_getType(event) == AINPUT_EVENT_TYPE_KEY) {
        if (AKeyEvent_getKeyCode(event) != AKEYCODE_BACK) return 0;
        const int32_t action = AKeyEvent_getAction(event);
        if (action != AKEY_EVENT_ACTION_DOWN && action != AKEY_EVENT_ACTION_UP) return 1;
        s.events.push_back({EventKind::Key, action == AKEY_EVENT_ACTION_DOWN, key::Escape});
        return 1; // handled: the system doesn't close the activity
    }
    if (AInputEvent_getType(event) != AINPUT_EVENT_TYPE_MOTION) return 0;
    const int32_t action = AMotionEvent_getAction(event);
    const int32_t masked = action & AMOTION_EVENT_ACTION_MASK;
    const size_t index = static_cast<size_t>((action & AMOTION_EVENT_ACTION_POINTER_INDEX_MASK) >> AMOTION_EVENT_ACTION_POINTER_INDEX_SHIFT);
    const int32_t id = AMotionEvent_getPointerId(event, index);
    const f32 x = AMotionEvent_getX(event, index), y = AMotionEvent_getY(event, index);
    switch (masked) {
    case AMOTION_EVENT_ACTION_DOWN:
    case AMOTION_EVENT_ACTION_POINTER_DOWN:
        if (s.primaryPointer < 0) {
            s.primaryPointer = id;
            s.events.push_back({EventKind::Button, true, static_cast<u32>(MouseButton::Left), x, y});
        } else if (s.secondPointer < 0) {
            s.secondPointer = id;
            s.events.push_back({EventKind::Button, true, static_cast<u32>(MouseButton::Right), x, y});
        }
        break;
    case AMOTION_EVENT_ACTION_MOVE:
        for (size_t i = 0; i < AMotionEvent_getPointerCount(event); ++i)
            if (AMotionEvent_getPointerId(event, i) == s.primaryPointer)
                s.events.push_back({EventKind::Move, false, 0, AMotionEvent_getX(event, i), AMotionEvent_getY(event, i)});
        break;
    case AMOTION_EVENT_ACTION_UP:
    case AMOTION_EVENT_ACTION_POINTER_UP:
    case AMOTION_EVENT_ACTION_CANCEL:
        if (masked == AMOTION_EVENT_ACTION_CANCEL || id == s.primaryPointer) {
            if (s.primaryPointer >= 0) s.events.push_back({EventKind::Button, false, static_cast<u32>(MouseButton::Left), x, y});
            s.primaryPointer = -1;
        }
        if (masked == AMOTION_EVENT_ACTION_CANCEL || masked == AMOTION_EVENT_ACTION_UP || id == s.secondPointer) {
            if (s.secondPointer >= 0) s.events.push_back({EventKind::Button, false, static_cast<u32>(MouseButton::Right), x, y});
            s.secondPointer = -1;
        }
        break;
    default: break;
    }
    return 1;
}

// One pass over the looper: wait (timeout -1) or not (0) for the first event
bool pollLooper(android_app* app, int timeout) {
    android_poll_source* source = nullptr;
    const int result = ALooper_pollOnce(timeout, nullptr, nullptr, reinterpret_cast<void**>(&source));
    if (result >= 0 && source) source->process(app, source);
    return result >= 0;
}

} // namespace

Window::~Window() {
    if (m_platform && g_state == m_platform) g_state = nullptr;
    delete static_cast<AndroidState*>(m_platform);
    if (android_app* app = android::app()) {
        app->onAppCmd = nullptr;
        app->onInputEvent = nullptr;
    }
}

bool Window::create(const WindowDesc&) {
    android_app* app = android::app();
    if (!app) {
        MEALKIT_ERROR("No Android activity: the game window exists only inside the APK");
        return false;
    }
    auto* s = new AndroidState;
    m_platform = s;
    g_state = s;
    app->onAppCmd = onAppCmd;
    app->onInputEvent = onInputEvent;
    // The window arrives with APP_CMD_INIT_WINDOW after the activity starts
    while (!app->window && !app->destroyRequested) pollLooper(app, -1);
    if (!app->window) return false;
    m_hwnd = app->window;
    m_width = static_cast<u32>(ANativeWindow_getWidth(app->window));
    m_height = static_cast<u32>(ANativeWindow_getHeight(app->window));
    MEALKIT_INFO("Android window %ux%u", m_width, m_height);
    return true;
}

bool Window::pumpMessages() {
    m_input.beginFrame();
    android_app* app = android::app();
    AndroidState* s = static_cast<AndroidState*>(m_platform);
    if (!app || !s) return !m_quit;
    // Without a window (in the background) wait a little for events instead of spinning; the frame loop keeps going
    if (pollLooper(app, m_minimized ? 16 : 0))
        while (pollLooper(app, 0)) {
        }
    if (app->destroyRequested) m_quit = true;
    if (app->window && app->window == m_hwnd) {
        const u32 w = static_cast<u32>(ANativeWindow_getWidth(app->window)), h = static_cast<u32>(ANativeWindow_getHeight(app->window));
        if (w && h && (w != m_width || h != m_height)) {
            m_width = w;
            m_height = h;
            m_resized = true;
        }
    }
    std::vector<Event> events;
    events.swap(s->events);
    // A button or key released in the same frame it went down (a quick tap) is released next frame, so pressed checks see it
    bool buttonNow[3] = {}, keyNow[256] = {};
    std::vector<Event> later;
    for (const Event& e : events) {
        bool* now = e.kind == EventKind::Button ? &buttonNow[e.value] : e.kind == EventKind::Key ? &keyNow[e.value] : nullptr;
        if (now) {
            if (!e.down && *now) {
                later.push_back(e);
                continue;
            }
            if (e.down) *now = true;
        }
        handleMessage(nullptr, static_cast<u32>(e.kind), 0, reinterpret_cast<std::intptr_t>(&e));
    }
    s->events.insert(s->events.begin(), later.begin(), later.end());
    return !m_quit;
}

void Window::close() { m_quit = true; }

bool Window::consumeResize() {
    const bool r = m_resized;
    m_resized = false;
    return r;
}

void Window::setTitle(const char*) {}               // the launcher shows the app name
void Window::setCursorCaptured(bool captured) { m_captured = captured; } // no cursor on a touch screen
void Window::setMode(WindowMode mode, u32, u32) { m_mode = mode; }      // always the whole screen

std::vector<DisplaySize> Window::displaySizes() const { return {{m_width, m_height}}; }

WindowPlacement Window::placement() const { return {}; }

void Window::setPlacement(const WindowPlacement&) {}

void Window::setMessageHook(MessageHook hook, void* user) {
    m_hook = hook;
    m_hookUser = user;
}

std::intptr_t Window::handleMessage(void* hwnd, u32 msg, std::uintptr_t wparam, std::intptr_t lparam) {
    if (m_hook) {
        const std::intptr_t handled = m_hook(m_hookUser, hwnd, msg, wparam, lparam);
        if (handled) return handled;
    }
    const Event& e = *reinterpret_cast<const Event*>(lparam);
    AndroidState* s = static_cast<AndroidState*>(m_platform);
    switch (e.kind) {
    case EventKind::Button:
        m_input.setMousePosition(e.x, e.y);
        m_input.setMouse(static_cast<MouseButton>(e.value), e.down);
        if (s && e.value == static_cast<u32>(MouseButton::Left)) {
            s->lastX = e.x;
            s->lastY = e.y;
        }
        break;
    case EventKind::Move:
        m_input.setMousePosition(e.x, e.y);
        if (s) { // dragging the first finger moves like a mouse (camera drags)
            m_input.addMouseDelta(e.x - s->lastX, e.y - s->lastY);
            s->lastX = e.x;
            s->lastY = e.y;
        }
        break;
    case EventKind::Key: m_input.setKey(static_cast<u8>(e.value), e.down); break;
    case EventKind::Focus: m_focused = true; break;
    case EventKind::Blur:
        m_focused = false;
        m_input.clear();
        break;
    case EventKind::WindowLost:
        m_minimized = true;
        m_input.clear();
        break;
    case EventKind::WindowNew:
        if (android_app* app = android::app(); app && app->window) {
            m_windowChanged = app->window != m_hwnd || m_minimized;
            m_hwnd = app->window;
            m_width = static_cast<u32>(ANativeWindow_getWidth(app->window));
            m_height = static_cast<u32>(ANativeWindow_getHeight(app->window));
            m_minimized = false;
            MEALKIT_INFO("Android window %ux%u", m_width, m_height);
        }
        break;
    }
    return 0;
}

} // namespace mealkit
