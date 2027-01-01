// macOS and iOS gamepads: the GameController framework (GCController, extended gamepad profile: Xbox, PlayStation, Switch Pro and MFi pads).
// Polled each frame like the other platforms; the framework tracks connections, so no per-slot check interval is needed.
// Pads send input only while the app is in front (the framework's default). Built with ARC (-fobjc-arc, engine/CMakeLists.txt).
#include "mealkit/platform/Gamepad.h"

#import <GameController/GameController.h>

namespace mealkit {
namespace {

void setButton(PadState& p, u16 bit, bool down) {
    if (down) p.buttons |= bit;
}

void read(GCExtendedGamepad* g, PadState& p) {
    p.connected = true;
    setButton(p, pad::A, g.buttonA.isPressed); // the layout is by position: A is the bottom face button on every brand
    setButton(p, pad::B, g.buttonB.isPressed);
    setButton(p, pad::X, g.buttonX.isPressed);
    setButton(p, pad::Y, g.buttonY.isPressed);
    setButton(p, pad::LeftShoulder, g.leftShoulder.isPressed);
    setButton(p, pad::RightShoulder, g.rightShoulder.isPressed);
    setButton(p, pad::Start, g.buttonMenu.isPressed);
    setButton(p, pad::DPadUp, g.dpad.up.isPressed);
    setButton(p, pad::DPadDown, g.dpad.down.isPressed);
    setButton(p, pad::DPadLeft, g.dpad.left.isPressed);
    setButton(p, pad::DPadRight, g.dpad.right.isPressed);
    if (@available(macOS 10.14.1, iOS 13.0, *)) { // optional buttons (nil on pads without them)
        if (g.buttonOptions) setButton(p, pad::Back, g.buttonOptions.isPressed);
        if (g.leftThumbstickButton) setButton(p, pad::LeftThumb, g.leftThumbstickButton.isPressed);
        if (g.rightThumbstickButton) setButton(p, pad::RightThumb, g.rightThumbstickButton.isPressed);
    }
    p.leftX = g.leftThumbstick.xAxis.value; // y is + upward in the framework too
    p.leftY = g.leftThumbstick.yAxis.value;
    p.rightX = g.rightThumbstick.xAxis.value;
    p.rightY = g.rightThumbstick.yAxis.value;
    p.leftTrigger = g.leftTrigger.value;
    p.rightTrigger = g.rightTrigger.value;
}

} // namespace

void Gamepads::update(f64) {
    for (PadState& p : m_pads) p = {};
    u32 slot = 0;
    for (GCController* c in [GCController controllers]) {
        if (slot >= kSlots) break;
        GCExtendedGamepad* g = c.extendedGamepad; // nil for pads without the full layout (a Siri Remote): skipped
        if (g) read(g, m_pads[slot++]);
    }
}

// No rumble here yet: Windows and Linux have it
void Gamepads::rumble(u32, f32, f32) {}
Gamepads::~Gamepads() = default;

const PadState& Gamepads::first() const {
    static const PadState none{};
    for (const PadState& p : m_pads)
        if (p.connected) return p;
    return none;
}

u32 Gamepads::connectedCount() const {
    u32 n = 0;
    for (const PadState& p : m_pads) n += p.connected ? 1u : 0u;
    return n;
}

} // namespace mealkit
