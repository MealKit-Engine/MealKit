// macOS gamepads: not read yet (the GameController framework comes later). No pads.
#include "mealkit/platform/Gamepad.h"

namespace mealkit {

void Gamepads::update(f64) {
    for (PadState& p : m_pads) p = {};
}

const PadState& Gamepads::first() const {
    static const PadState none{};
    return none;
}

u32 Gamepads::connectedCount() const { return 0; }

} // namespace mealkit
