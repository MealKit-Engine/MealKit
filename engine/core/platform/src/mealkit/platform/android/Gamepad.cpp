// Android gamepads: pad buttons arrive as key events and sticks, triggers and the hat as joystick motion events on the activity's
// input queue. platform/android/Window.cpp's onInputEvent fills padInput(); this copies it each frame. The NDK reports no
// connect/disconnect, so a pad counts as connected from its first event on. One pad (slot 0): events carry a device id, but
// games on a phone use the one pad the player holds.
#include "mealkit/platform/Gamepad.h"

#include "Android.h"

namespace mealkit {

namespace android {
PadState& padInput() {
    static PadState state;
    return state;
}
} // namespace android

void Gamepads::update(f64) {
    for (PadState& p : m_pads) p = {};
    m_pads[0] = android::padInput();
}

// No rumble here yet: Windows and Linux have it
void Gamepads::rumble(u32, f32, f32) {}
Gamepads::~Gamepads() = default;

const PadState& Gamepads::first() const {
    static const PadState none{};
    return m_pads[0].connected ? m_pads[0] : none;
}

u32 Gamepads::connectedCount() const { return m_pads[0].connected ? 1u : 0u; }

} // namespace mealkit
