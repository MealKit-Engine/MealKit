// iOS window: the app's one view (App.mm). nativeHandle() is its CAMetalLayer*, which the Vulkan backend turns into a surface through
// MoltenVK, as on macOS. UIKit works on the main thread and the game on its own: pumpMessages takes the events App.mm collected.
// Touch is as on Android: the first finger is the left mouse button at its position, a second one the right button, and
// Input::fingers() has every finger but the first. Keys of a hardware keyboard arrive as on a desktop; text is typed into a system
// dialog (Window::setTextInput), which has the system's keyboard and the Korean input method.
// In the background the system stops a program that draws: pumpMessages waits there until the app is in front again.
// Built with ARC (-fobjc-arc, engine/CMakeLists.txt).
#include "mealkit/platform/Window.h"
#include "mealkit/platform/System.h"

#include "Ios.h"
#include "mealkit/core/Log.h"

#import <AVFoundation/AVFoundation.h>
#import <QuartzCore/CAMetalLayer.h>
#import <UIKit/UIKit.h>

#include <algorithm>
#include <atomic>
#include <string>
#include <vector>

namespace mealkit {
namespace {

using ios::Event;
using ios::EventKind;

struct IosState {
    std::vector<Event> later; // releases kept for the next frame
    f32 lastX = 0.0f, lastY = 0.0f;
    u32 frames = 0; // pumpMessages calls, until the loading screen is gone
    bool dialogOpen = false, wasActive = false; // the text dialog is up / the game wanted text last frame
    std::string shownText;                      // the field's text the dialog was opened with
};

// No way to ask a device for its dots an inch: 163 a point on phones, 132 on tablets (within 8 % on every model since 2017)
void setDisplay(Input& input, const ios::Shared& s) { input.setDisplay((s.tablet ? 132.0f : 163.0f) * s.scale, s.tablet ? DeviceKind::Tablet : DeviceKind::Phone); }

} // namespace

Window::~Window() {
    delete static_cast<IosState*>(m_platform);
    m_platform = nullptr;
}

bool Window::create(const WindowDesc&) {
    ios::Shared& s = ios::shared();
    std::unique_lock<std::mutex> lock(s.mutex);
    s.changed.wait(lock, [&] { return s.layer && s.width && s.height; });
    m_platform = new IosState;
    m_hwnd = s.layer;
    m_width = s.width;
    m_height = s.height;
    ((__bridge CAMetalLayer*)s.layer).drawableSize = CGSizeMake(m_width, m_height);
    m_input.setTouch(true);
    m_input.setSafeArea(s.safe);
    setDisplay(m_input, s);
    MEALKIT_INFO("iOS window %ux%u (scale %.1f, safe area %.0f %.0f %.0f %.0f)", m_width, m_height, static_cast<double>(s.scale), static_cast<double>(s.safe.top),
                 static_cast<double>(s.safe.right), static_cast<double>(s.safe.bottom), static_cast<double>(s.safe.left));
    return true;
}

bool Window::pumpMessages() {
    m_input.beginFrame();
    IosState* state = static_cast<IosState*>(m_platform);
    if (!state) return !m_quit;
    if (state->frames < 3 && ++state->frames == 3) ios::hideLoading(); // two frames are drawn by now
    ios::Shared& s = ios::shared();
    std::vector<Event> events = std::move(state->later);
    state->later.clear();
    bool answered = false, answerOk = false;
    std::string answer;
    {
        std::unique_lock<std::mutex> lock(s.mutex);
        if (s.background) {
            lock.unlock();
            if (m_suspend) m_suspend(true);
            lock.lock();
            s.parked = true;
            s.changed.notify_all();
            s.changed.wait(lock, [&] { return !s.background; });
            s.parked = false;
            lock.unlock();
            if (m_suspend) m_suspend(false);
            lock.lock();
        }
        if (s.width != m_width || s.height != m_height) { // turned, or an iPad window of another size
            m_width = s.width;
            m_height = s.height;
            ((__bridge CAMetalLayer*)s.layer).drawableSize = CGSizeMake(m_width, m_height);
            setDisplay(m_input, s);
            m_resized = true;
        }
        m_input.setSafeArea(s.safe);
        events.insert(events.end(), s.events.begin(), s.events.end());
        s.events.clear();
        if (s.answered) {
            answered = true;
            answerOk = s.answerOk;
            answer = std::move(s.answer);
            s.answered = false;
            s.answer.clear();
        }
    }
    // The text dialog: opened when a text input starts being edited, its answer typed in as if from a keyboard (as on Android)
    if (m_textActive && !state->wasActive && !state->dialogOpen) {
        state->dialogOpen = true;
        state->shownText = m_textCurrent;
        ios::showTextDialog(m_textCurrent, m_textMax);
    }
    state->wasActive = m_textActive;
    if (answered) {
        state->dialogOpen = false;
        if (m_textActive) {
            if (answerOk) { // replace the field: erase what it had, type the answer, confirm
                m_input.setTextReplaces();
                for (const char c : state->shownText)
                    if ((static_cast<u8>(c) & 0xC0) != 0x80) m_input.addText(8);
                for (size_t i = 0; i < answer.size();) {
                    const u8 c = static_cast<u8>(answer[i]);
                    const size_t len = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
                    u32 cp = len == 1 ? c : c & (0xFFu >> (len + 1));
                    for (size_t k = 1; k < len && i + k < answer.size(); ++k) cp = (cp << 6) | (static_cast<u8>(answer[i + k]) & 0x3F);
                    m_input.addText(cp);
                    i += len;
                }
            }
            const u8 vk = answerOk ? key::Enter : key::Escape;
            events.push_back({EventKind::Key, true, vk});
            events.push_back({EventKind::Key, false, vk});
        }
    }
    // A button, finger or key released in the same frame it went down (a quick tap) is released next frame, so pressed checks see it
    bool buttonNow[3] = {}, keyNow[256] = {};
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
            state->later.insert(state->later.end(), events.begin() + static_cast<std::ptrdiff_t>(i), events.end());
            break;
        }
        if (button && !e.down) buttonUp[e.value] = true;
        if (finger && !e.down) fingersUp.push_back(e.value);
        if (e.kind == EventKind::Finger) {
            const bool now = std::find(fingersNow.begin(), fingersNow.end(), e.value) != fingersNow.end();
            if (!e.down && now) {
                state->later.push_back(e);
                continue;
            }
            const std::vector<Finger>& down = m_input.fingers();
            if (e.down && std::none_of(down.begin(), down.end(), [&](const Finger& f) { return f.id == e.value; })) fingersNow.push_back(e.value);
        }
        bool* now = e.kind == EventKind::Button ? &buttonNow[e.value] : e.kind == EventKind::Key ? &keyNow[e.value] : nullptr;
        if (now) {
            if (!e.down && *now) {
                state->later.push_back(e);
                continue;
            }
            if (e.down) *now = true;
        }
        handleMessage(nullptr, static_cast<u32>(e.kind), 0, reinterpret_cast<std::intptr_t>(&e));
    }
    return !m_quit;
}

void Window::close() { m_quit = true; }

bool Window::consumeResize() {
    const bool r = m_resized;
    m_resized = false;
    return r;
}

void Window::setTitle(const char*) {}                                    // the home screen shows the app's name
void Window::setCursorCaptured(bool captured) { m_captured = captured; } // no cursor on a touch screen
void Window::setCursorVisible(bool visible) { m_cursorHidden = !visible; }
void Window::setMode(WindowMode mode, u32, u32) { m_mode = mode; } // always the whole screen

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
    IosState* s = static_cast<IosState*>(m_platform);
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
    }
    return 0;
}

// Asked once by the system, with the text NSMicrophoneUsageDescription in Info.plist
MicrophonePermission microphonePermission(bool request) {
    static std::atomic<bool> waiting{false};
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations" // AVAudioApplication has them since iOS 17
    AVAudioSession* session = AVAudioSession.sharedInstance;
    switch (session.recordPermission) {
    case AVAudioSessionRecordPermissionGranted: return MicrophonePermission::Granted;
    case AVAudioSessionRecordPermissionDenied: return MicrophonePermission::Denied;
    default: break;
    }
    if (request && !waiting.exchange(true)) [session requestRecordPermission:^(BOOL) { waiting = false; }];
#pragma clang diagnostic pop
    return MicrophonePermission::Pending;
}

// Reading what another app copied makes the system ask the player; text is edited in the system's own dialog, which can paste it. Copied text
// goes out to the other apps
namespace {
std::string g_copied;
} // namespace

bool clipboardText(std::string& out) {
    out = g_copied;
    return !out.empty();
}

void setClipboardText(const std::string& text) {
    g_copied = text;
    NSString* string = [NSString stringWithUTF8String:text.c_str()] ?: @"";
    dispatch_async(dispatch_get_main_queue(), ^{ UIPasteboard.generalPasteboard.string = string; });
}

} // namespace mealkit
