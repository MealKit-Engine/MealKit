#pragma once

#include "sim/World.h"

#include "mealkit/core/Reflect.h"
#include "mealkit/scene/Scene.h"

#include <array>

// View tuning: assets/view.tuning (edited in the "View" tab of the editor [Tuning] panel). Holds display-only values (camera, colors).
// Not in the content hash, so it changes immediately even during multiplayer play. The view side reads it with ctx.viewTuning<ViewTuning>().
// Can't be read from sim/ (SimCheck blocks view/ headers). Game rule values are in sim/Tuning.h.
namespace sandbox {

using mealkit::Color;

// Camera before the match starts: slowly circles the scene center
inline mealkit::scene::VirtualCameraFields defaultMenuCamera() {
    mealkit::scene::VirtualCameraFields f;
    f.body = mealkit::scene::CameraBody::Orbit;
    f.distance = 20.0f;
    f.yaw = 45.0f;
    f.pitch = 30.0f;
    f.orbitSpeed = 4.0f;
    return f;
}

// 2D side view: orthographic, looking along +z at the XY plane from a fixed point (the camrig module has a follow camera)
MEALKIT_STRUCT(CameraTuning) {
    MEALKIT_FIELD(f32, halfHeight, 7.0f, "Half the height of the view (m, orthographic)");
    MEALKIT_FIELD(f32, pixelsPerUnit, 0.0f, "Pixels of your pixel art per meter (0: no pixel snapping). With snapping the zoom is a whole number and the camera moves on the screen's pixels");
    MEALKIT_FIELD(mealkit::Vec3, center, (mealkit::Vec3{0.0f, 4.0f, 0.0f}), "Middle of the view (m, on the plane)");
    MEALKIT_FIELD(f32, nearPlane, -100.0f, "Near plane (m, may be negative as the view is orthographic)");
    MEALKIT_FIELD(f32, farPlane, 200.0f, "Far plane (m)");
    MEALKIT_FIELD(mealkit::scene::VirtualCameraFields, menu, defaultMenuCamera(), "Camera before the match starts");
};

using PlayerColors = std::array<Color, mealkit::session::kMaxPlayers>;

MEALKIT_STRUCT(ViewTuning) {
    MEALKIT_FIELD(CameraTuning, camera, {}, "Camera");
    MEALKIT_FIELD(PlayerColors, playerColors,
                  (PlayerColors{Color::rgb(66, 135, 245), Color::rgb(235, 64, 52), Color::rgb(52, 199, 89),
                                Color::rgb(250, 204, 21), Color::rgb(168, 85, 247), Color::rgb(236, 72, 153),
                                Color::rgb(20, 184, 166), Color::rgb(249, 115, 22)}),
                  "Player color");
};

} // namespace sandbox
