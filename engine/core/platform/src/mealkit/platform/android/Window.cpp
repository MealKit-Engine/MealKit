// Android window: the NativeActivity's ANativeWindow (nativeHandle() is the ANativeWindow* the Vulkan surface is made from).
// pumpMessages polls the activity's looper without blocking; native_app_glue calls onAppCmd/onInputEvent from there, and the
// events are queued and applied after Input::beginFrame like the other platforms.
// Touch: the first finger is the left mouse button at its position (menus, UI), a second finger the right button;
// Input::fingers() has every finger but the first. The back
// button is Esc. The window goes away when the app goes to the background and is made anew when it comes back or the screen
// turns: in between the window counts as minimized (nothing is drawn), then consumeWindowChange tells the game loop to move the
// renderer to the new one (Renderer::setWindow). The game keeps running in the background like a minimized desktop window.
// Text: there is no keyboard to type into. While a text input widget is edited (Window::setTextInput) the activity
// (cmake/android/MealKitActivity.java, the one Java class of the APK) shows a dialog with an EditText, which has the system
// keyboard and the Korean IME; its answer comes back through nativeTextAnswer on the UI thread and is typed into Input.
#include "mealkit/platform/Window.h"
#include "mealkit/platform/System.h"

#include "Android.h"
#include "mealkit/core/Log.h"

#include <android/configuration.h>
#include <android/input.h>
#include <jni.h>
#include <android/native_window.h>
#include <android_native_app_glue.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace {

// The dialog's answer (written on the Java UI thread, taken by pumpMessages)
struct TextAnswer {
    bool pending = false, ok = false;
    std::string text;
};
std::mutex g_answerMutex;
TextAnswer g_answer;

// RECORD_AUDIO: 0 not asked, 1 asked (waiting), 2 granted, 3 denied
std::atomic<int> g_micState{0};

} // namespace

// com.mealkit.MealKitActivity.nativeTextAnswer(byte[] utf8, boolean ok)
extern "C" JNIEXPORT void JNICALL Java_com_mealkit_MealKitActivity_nativeTextAnswer(JNIEnv* env, jclass, jbyteArray utf8, jboolean ok) {
    std::string text;
    if (utf8) {
        text.resize(static_cast<size_t>(env->GetArrayLength(utf8)));
        env->GetByteArrayRegion(utf8, 0, static_cast<jsize>(text.size()), reinterpret_cast<jbyte*>(text.data()));
    }
    std::lock_guard<std::mutex> lock(g_answerMutex);
    g_answer = {true, ok != JNI_FALSE, std::move(text)};
}

// com.mealkit.MealKitActivity.nativeMicAnswer(boolean granted)
extern "C" JNIEXPORT void JNICALL Java_com_mealkit_MealKitActivity_nativeMicAnswer(JNIEnv*, jclass, jboolean granted) {
    g_micState = granted != JNI_FALSE ? 2 : 3;
}

namespace mealkit {
namespace {

enum class EventKind : u8 { Button, Move, Finger, Key, Focus, Blur, WindowLost, WindowNew };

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
    bool stopped = false; // between onStop and onStart: out of sight
    bool dialogOpen = false, wasActive = false; // the text dialog is up / the game wanted text last frame
    std::string shownText;                       // the field's text the dialog was opened with
};

AndroidState* g_state = nullptr; // the window the glue callbacks feed (one per process)

void onAppCmd(android_app*, int32_t cmd) {
    if (!g_state) return;
    switch (cmd) {
    case APP_CMD_GAINED_FOCUS: g_state->events.push_back({EventKind::Focus}); break;
    case APP_CMD_LOST_FOCUS: g_state->events.push_back({EventKind::Blur}); break;
    case APP_CMD_STOP: g_state->stopped = true; break;
    case APP_CMD_START: g_state->stopped = false; break;
    case APP_CMD_TERM_WINDOW: g_state->events.push_back({EventKind::WindowLost}); break;
    case APP_CMD_INIT_WINDOW: g_state->events.push_back({EventKind::WindowNew}); break;
    default: break;
    }
}

// A gamepad button (key event from a pad source). false if the key isn't one a pad reports
bool padKey(int32_t code, bool down) {
    u16 bit = 0;
    switch (code) {
    case AKEYCODE_BUTTON_A: bit = pad::A; break;
    case AKEYCODE_BUTTON_B: bit = pad::B; break;
    case AKEYCODE_BUTTON_X: bit = pad::X; break;
    case AKEYCODE_BUTTON_Y: bit = pad::Y; break;
    case AKEYCODE_BUTTON_L1: bit = pad::LeftShoulder; break;
    case AKEYCODE_BUTTON_R1: bit = pad::RightShoulder; break;
    case AKEYCODE_BUTTON_SELECT: bit = pad::Back; break;
    case AKEYCODE_BUTTON_START: bit = pad::Start; break;
    case AKEYCODE_BUTTON_THUMBL: bit = pad::LeftThumb; break;
    case AKEYCODE_BUTTON_THUMBR: bit = pad::RightThumb; break;
    case AKEYCODE_DPAD_UP: bit = pad::DPadUp; break;
    case AKEYCODE_DPAD_DOWN: bit = pad::DPadDown; break;
    case AKEYCODE_DPAD_LEFT: bit = pad::DPadLeft; break;
    case AKEYCODE_DPAD_RIGHT: bit = pad::DPadRight; break;
    case AKEYCODE_BUTTON_L2: android::padInput().leftTrigger = down ? 1.0f : 0.0f; break;  // pads with digital triggers
    case AKEYCODE_BUTTON_R2: android::padInput().rightTrigger = down ? 1.0f : 0.0f; break;
    default: return false;
    }
    PadState& p = android::padInput();
    p.connected = true;
    if (bit) p.buttons = static_cast<u16>(down ? (p.buttons | bit) : (p.buttons & ~bit));
    return true;
}

// A joystick motion event: sticks, triggers and the hat (the d-pad on most pads). y is + downward in Android, + upward in PadState.
// Right stick: Z/RZ on Xbox-style pads, RX/RY on others (whichever is nonzero wins). Triggers: LTRIGGER/RTRIGGER or BRAKE/GAS.
void padMotion(AInputEvent* event) {
    PadState& p = android::padInput();
    const auto axis = [&](int32_t a) { return AMotionEvent_getAxisValue(event, a, 0); };
    const auto pick = [](f32 a, f32 b) { return std::abs(a) >= std::abs(b) ? a : b; };
    p.connected = true;
    p.leftX = axis(AMOTION_EVENT_AXIS_X);
    p.leftY = -axis(AMOTION_EVENT_AXIS_Y);
    p.rightX = pick(axis(AMOTION_EVENT_AXIS_Z), axis(AMOTION_EVENT_AXIS_RX));
    p.rightY = -pick(axis(AMOTION_EVENT_AXIS_RZ), axis(AMOTION_EVENT_AXIS_RY));
    p.leftTrigger = pick(axis(AMOTION_EVENT_AXIS_LTRIGGER), axis(AMOTION_EVENT_AXIS_BRAKE));
    p.rightTrigger = pick(axis(AMOTION_EVENT_AXIS_RTRIGGER), axis(AMOTION_EVENT_AXIS_GAS));
    const f32 hatX = axis(AMOTION_EVENT_AXIS_HAT_X), hatY = axis(AMOTION_EVENT_AXIS_HAT_Y);
    p.buttons = static_cast<u16>(p.buttons & ~(pad::DPadUp | pad::DPadDown | pad::DPadLeft | pad::DPadRight));
    if (hatX < -0.5f) p.buttons |= pad::DPadLeft;
    if (hatX > 0.5f) p.buttons |= pad::DPadRight;
    if (hatY < -0.5f) p.buttons |= pad::DPadUp;
    if (hatY > 0.5f) p.buttons |= pad::DPadDown;
}

int32_t onInputEvent(android_app*, AInputEvent* event) {
    if (!g_state) return 0;
    AndroidState& s = *g_state;
    const int32_t source = AInputEvent_getSource(event);
    if (AInputEvent_getType(event) == AINPUT_EVENT_TYPE_KEY) {
        // Pad buttons (and the d-pad keys of a pad, not of a TV remote's keyboard-like source)
        if ((source & AINPUT_SOURCE_GAMEPAD) == AINPUT_SOURCE_GAMEPAD || (source & AINPUT_SOURCE_DPAD) == AINPUT_SOURCE_DPAD) {
            const int32_t action = AKeyEvent_getAction(event);
            if ((action == AKEY_EVENT_ACTION_DOWN || action == AKEY_EVENT_ACTION_UP) && padKey(AKeyEvent_getKeyCode(event), action == AKEY_EVENT_ACTION_DOWN))
                return 1;
        }
        if (AKeyEvent_getKeyCode(event) != AKEYCODE_BACK) return 0;
        const int32_t action = AKeyEvent_getAction(event);
        if (action != AKEY_EVENT_ACTION_DOWN && action != AKEY_EVENT_ACTION_UP) return 1;
        s.events.push_back({EventKind::Key, action == AKEY_EVENT_ACTION_DOWN, key::Escape});
        return 1; // handled: the system doesn't close the activity
    }
    if (AInputEvent_getType(event) != AINPUT_EVENT_TYPE_MOTION) return 0;
    if ((source & AINPUT_SOURCE_JOYSTICK) == AINPUT_SOURCE_JOYSTICK) { // not a finger: a pad's sticks
        padMotion(event);
        return 1;
    }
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
        if (id != s.primaryPointer) s.events.push_back({EventKind::Finger, true, static_cast<u32>(id), x, y});
        break;
    case AMOTION_EVENT_ACTION_MOVE:
        for (size_t i = 0; i < AMotionEvent_getPointerCount(event); ++i)
            if (AMotionEvent_getPointerId(event, i) == s.primaryPointer)
                s.events.push_back({EventKind::Move, false, 0, AMotionEvent_getX(event, i), AMotionEvent_getY(event, i)});
            else s.events.push_back({EventKind::Finger, true, static_cast<u32>(AMotionEvent_getPointerId(event, i)), AMotionEvent_getX(event, i), AMotionEvent_getY(event, i)});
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
        for (size_t i = 0; i < AMotionEvent_getPointerCount(event); ++i) // all of them go with a cancel and with the last one
            if (masked != AMOTION_EVENT_ACTION_POINTER_UP || i == index)
                s.events.push_back({EventKind::Finger, false, static_cast<u32>(AMotionEvent_getPointerId(event, i)), 0.0f, 0.0f});
        break;
    default: break;
    }
    return 1;
}

// Asks the activity to show the text dialog (MealKitActivity.showTextInput). False if this APK has no such activity (older
// builds with no Java code): the field then can't be typed into, as before
bool showTextDialog(const std::string& current, u32 maxChars) {
    android_app* app = android::app();
    if (!app || !app->activity || !app->activity->vm) return false;
    JavaVM* vm = app->activity->vm;
    JNIEnv* env = nullptr;
    bool attached = false;
    if (vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6) != JNI_OK) {
        if (vm->AttachCurrentThread(&env, nullptr) != JNI_OK) return false;
        attached = true;
    }
    bool shown = false;
    jclass cls = env->GetObjectClass(app->activity->clazz);
    jmethodID method = cls ? env->GetMethodID(cls, "showTextInput", "([BI)V") : nullptr;
    if (method) {
        jbyteArray bytes = env->NewByteArray(static_cast<jsize>(current.size()));
        env->SetByteArrayRegion(bytes, 0, static_cast<jsize>(current.size()), reinterpret_cast<const jbyte*>(current.data()));
        env->CallVoidMethod(app->activity->clazz, method, bytes, static_cast<jint>(maxChars));
        env->DeleteLocalRef(bytes);
        shown = !env->ExceptionCheck();
    }
    if (env->ExceptionCheck()) env->ExceptionClear();
    if (cls) env->DeleteLocalRef(cls);
    if (attached) vm->DetachCurrentThread();
    if (!shown) MEALKIT_WARN("Android: no MealKitActivity.showTextInput in this APK (text fields can't be typed into)");
    return shown;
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
    m_input.setTouch(true);
    if (app->config) { // the density step of the screen, a television, a headset; a tablet is 600 units of 1/160 inch or more on its short side
        const int32_t density = AConfiguration_getDensity(app->config), mode = AConfiguration_getUiModeType(app->config);
        const f32 dpi = density > 0 && density < 0xFFFE ? static_cast<f32>(density) : 160.0f;
        const f32 side = static_cast<f32>(std::min(m_width, m_height)) * 160.0f / dpi;
        m_input.setDisplay(dpi, mode == ACONFIGURATION_UI_MODE_TYPE_TELEVISION ? DeviceKind::Tv : mode == ACONFIGURATION_UI_MODE_TYPE_VR_HEADSET ? DeviceKind::Headset
                                : side >= 600.0f ? DeviceKind::Tablet : DeviceKind::Phone);
    }
    MEALKIT_INFO("Android window %ux%u", m_width, m_height);
    return true;
}

void Window::whileAnswering(const std::function<void()>& work) {
    android_app* app = android::app();
    std::atomic<bool> done{false};
    std::thread worker([&] {
        work();
        done = true;
        if (app) ALooper_wake(app->looper);
    });
    while (app && !done) pollLooper(app, 100); // the events are queued: the next pumpMessages applies them
    worker.join();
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
    // Out of sight the program stops, as on iOS: Android may freeze it there at any moment, in the middle of a match too
    if (s->stopped && !app->destroyRequested) {
        if (m_suspend) m_suspend(true);
        while (s->stopped && !app->destroyRequested) pollLooper(app, -1);
        if (m_suspend) m_suspend(false);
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
    // The text dialog: opened when a text input starts being edited, its answer typed in as if from a keyboard
    if (m_textActive && !s->wasActive && !s->dialogOpen) s->dialogOpen = showTextDialog(s->shownText = m_textCurrent, m_textMax);
    s->wasActive = m_textActive;
    TextAnswer answer;
    {
        std::lock_guard<std::mutex> lock(g_answerMutex);
        if (g_answer.pending) {
            answer = std::move(g_answer);
            g_answer = {};
        }
    }
    if (answer.pending) {
        s->dialogOpen = false;
        if (m_textActive) {
            if (answer.ok) { // replace the field: erase what it had, type the answer, confirm
                m_input.setTextReplaces(); // the caret may be anywhere in it: the backspaces alone would leave what is behind
                for (size_t i = 0; i < s->shownText.size(); ++i)
                    if ((static_cast<u8>(s->shownText[i]) & 0xC0) != 0x80) m_input.addText(8);
                for (size_t i = 0; i < answer.text.size();) {
                    const u8 c = static_cast<u8>(answer.text[i]);
                    const size_t len = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
                    u32 cp = len == 1 ? c : c & (0xFFu >> (len + 1));
                    for (size_t k = 1; k < len && i + k < answer.text.size(); ++k) cp = (cp << 6) | (static_cast<u8>(answer.text[i + k]) & 0x3F);
                    m_input.addText(cp);
                    i += len;
                }
                s->events.push_back({EventKind::Key, true, key::Enter});
                s->events.push_back({EventKind::Key, false, key::Enter});
            } else {
                s->events.push_back({EventKind::Key, true, key::Escape});
                s->events.push_back({EventKind::Key, false, key::Escape});
            }
        }
    }
    std::vector<Event> events;
    events.swap(s->events);
    // A button or key released in the same frame it went down (a quick tap) is released next frame, so pressed checks see it
    bool buttonNow[3] = {}, keyNow[256] = {};
    std::vector<Event> later;
    std::vector<u32> fingersNow;
    // Some events wait for the next frame, with all that follow. A finger that comes down in the frame another was lifted is another touch, so the
    // release is seen first. And one that moves in the frame it came down is seen where it landed first: that decides what it is on
    bool buttonUp[3] = {};
    std::vector<u32> fingersUp;
    for (size_t i = 0; i < events.size(); ++i) {
        const Event& e = events[i];
        const bool finger = e.kind == EventKind::Finger, button = e.kind == EventKind::Button;
        const auto in = [&](const std::vector<u32>& ids) { return std::find(ids.begin(), ids.end(), e.value) != ids.end(); };
        const bool again = e.down && ((button && buttonUp[e.value]) || (finger && in(fingersUp)));
        const bool moves = (e.kind == EventKind::Move && buttonNow[static_cast<u32>(MouseButton::Left)]) || (finger && e.down && in(fingersNow));
        if (again || moves) {
            later.insert(later.end(), events.begin() + static_cast<std::ptrdiff_t>(i), events.end());
            break;
        }
        if (button && !e.down) buttonUp[e.value] = true;
        if (finger && !e.down) fingersUp.push_back(e.value);
        if (e.kind == EventKind::Finger) {
            const bool now = std::find(fingersNow.begin(), fingersNow.end(), e.value) != fingersNow.end();
            if (!e.down && now) {
                later.push_back(e);
                continue;
            }
            const std::vector<Finger>& down = m_input.fingers();
            if (e.down && std::none_of(down.begin(), down.end(), [&](const Finger& f) { return f.id == e.value; })) fingersNow.push_back(e.value);
        }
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
void Window::setCursorVisible(bool visible) { m_cursorHidden = !visible; }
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
        if (e.value == static_cast<u32>(MouseButton::Left)) m_input.setMousePosition(e.x, e.y); // the second finger leaves the first one where it is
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
    case EventKind::Finger:
        if (e.down) m_input.setFinger(e.value, e.x, e.y);
        else m_input.liftFinger(e.value);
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

// Calls a no-argument method of MealKitActivity (boolean result when isBool). false if this APK has no such method
static bool callActivity(const char* name, const char* signature, bool& result) {
    android_app* app = android::app();
    if (!app || !app->activity || !app->activity->vm) return false;
    JavaVM* vm = app->activity->vm;
    JNIEnv* env = nullptr;
    bool attached = false;
    if (vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6) != JNI_OK) {
        if (vm->AttachCurrentThread(&env, nullptr) != JNI_OK) return false;
        attached = true;
    }
    bool called = false;
    jclass cls = env->GetObjectClass(app->activity->clazz);
    jmethodID method = cls ? env->GetMethodID(cls, name, signature) : nullptr;
    if (method) {
        if (signature[2] == 'Z') result = env->CallBooleanMethod(app->activity->clazz, method) != JNI_FALSE;
        else env->CallVoidMethod(app->activity->clazz, method);
        called = !env->ExceptionCheck();
    }
    if (env->ExceptionCheck()) env->ExceptionClear();
    if (cls) env->DeleteLocalRef(cls);
    if (attached) vm->DetachCurrentThread();
    return called;
}

MicrophonePermission microphonePermission(bool request) {
    int state = g_micState.load();
    if (state == 2) return MicrophonePermission::Granted;
    if (state == 3) return MicrophonePermission::Denied;
    if (state == 1) return MicrophonePermission::Pending;
    bool granted = false;
    if (!callActivity("hasMicrophonePermission", "()Z", granted)) return MicrophonePermission::Granted; // an APK without the activity: let the device open decide
    if (granted) {
        g_micState = 2;
        return MicrophonePermission::Granted;
    }
    if (!request) return MicrophonePermission::Pending;
    int expected = 0;
    if (g_micState.compare_exchange_strong(expected, 1)) {
        bool unused = false;
        if (!callActivity("requestMicrophonePermission", "()V", unused)) g_micState = 3;
    }
    return g_micState.load() == 3 ? MicrophonePermission::Denied : MicrophonePermission::Pending;
}

// The device's clipboard needs the activity's ClipboardManager; text is edited in the system's own dialog, which has it
namespace {
std::string g_copied;
} // namespace

bool clipboardText(std::string& out) {
    out = g_copied;
    return !out.empty();
}

void setClipboardText(const std::string& text) { g_copied = text; }

} // namespace mealkit
