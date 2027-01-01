#pragma once

#include "sim/World.h"
#include "view/Camera.h"

#include "mealkit/input/Actions.h"

// Local controls (input actions move/jump, assets/input.bindings) → GameInput (8 bytes).
// The move direction is computed relative to the camera and quantized as a world direction (outside the simulation, so trig is fine).
namespace sandbox {

struct LocalInput {
    bool jumpLatch = false;
    bool actionLatch = false;

    // Every frame: remembers buttons briefly pressed between ticks until the next tick
    void poll(const mealkit::input::Actions& actions) {
        jumpLatch |= actions.pressed("jump");
        actionLatch |= actions.pressed("action");
    }
    // Every tick: turns the current controls into input. Call clearLatches() after
    GameInput sample(const mealkit::input::Actions& actions, const GameCamera& camera) const;
    void clearLatches() { jumpLatch = actionLatch = false; }
};

} // namespace sandbox
