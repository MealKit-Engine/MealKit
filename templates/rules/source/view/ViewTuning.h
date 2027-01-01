#pragma once

#include "sim/World.h"

#include "mealkit/core/Reflect.h"
#include "mealkit/scene/Scene.h"

#include <array>
#include <string>

// View tuning: assets/view.tuning (edited in the "View" tab of the editor [Tuning] panel). Holds display-only values (camera, colors).
// Not in the content hash, so it changes immediately even during multiplayer play. The view side reads it with ctx.viewTuning<ViewTuning>().
// Can't be read from sim/ (SimCheck blocks view/ headers). Game rule values are in sim/Tuning.h.
namespace sandbox {

using mealkit::Color;

// Third-person camera when the scene has no active virtual camera (scene virtual_camera objects override it)
inline mealkit::scene::VirtualCameraFields defaultFollowCamera() {
    mealkit::scene::VirtualCameraFields f;
    f.yaw = 45.0f;
    f.pitch = 30.0f;
    f.collisionRadius = 0.3f;
    return f;
}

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

MEALKIT_STRUCT(CameraTuning) {
    MEALKIT_FIELD(f32, nearPlane, 0.1f, "Near plane (m)");
    MEALKIT_FIELD(f32, farPlane, 1000.0f, "Far plane (m)");
    MEALKIT_FIELD(mealkit::scene::VirtualCameraFields, fallback, defaultFollowCamera(), "Default camera (scenes without a virtual camera)");
    MEALKIT_FIELD(mealkit::scene::VirtualCameraFields, menu, defaultMenuCamera(), "Camera before the match starts");
};

// The model files have no defaults here on purpose: an export packs what assets/view.tuning names
MEALKIT_STRUCT(CharacterLook) {
    MEALKIT_FIELD(std::string, model, "", "Character model (with a skeleton: .vrm, .glb or .gltf. Empty: a box)");
    MEALKIT_FIELD(std::string, animation, "character", "Animation states (assets/animation/<name>.anim), also for things without their own");
    MEALKIT_FIELD(std::string, weapon, "", "Weapon model (empty: none)");
    MEALKIT_FIELD(std::string, weaponPoint, "grip", "Attach point that holds the weapon (without one of this name: the right hand)");
    MEALKIT_FIELD(bool, playerColor, false, "Player color on the model (not on VRM avatars)");
    MEALKIT_FIELD(f32, scale, 1.0f, "Size of the model (1: as it was made)");
    MEALKIT_FIELD(f32, footOffset, 0.9f, "Body center to the feet (m)");
    MEALKIT_FIELD(f32, turnRate, 14.0f, "How fast it turns to where it goes");
    MEALKIT_FIELD(f32, turnMinSpeed, 0.5f, "Slowest speed that turns the character (m/s)");
    MEALKIT_FIELD(f32, lyingHeight, 0.2f, "How high it lies when down (m, animations without a state \"down\")");
};

using PlayerColors = std::array<Color, mealkit::session::kMaxPlayers>;

MEALKIT_STRUCT(ViewTuning) {
    MEALKIT_FIELD(CameraTuning, camera, {}, "Camera");
    MEALKIT_FIELD(CharacterLook, character, {}, "Character");
    MEALKIT_FIELD(Vec3, pawnSize, (Vec3{0.8f, 1.8f, 0.8f}), "Character size (m, drawn as a box without a model)");
    MEALKIT_FIELD(PlayerColors, playerColors,
                  (PlayerColors{Color::rgb(66, 135, 245), Color::rgb(235, 64, 52), Color::rgb(52, 199, 89),
                                Color::rgb(250, 204, 21), Color::rgb(168, 85, 247), Color::rgb(236, 72, 153),
                                Color::rgb(20, 184, 166), Color::rgb(249, 115, 22)}),
                  "Player color");
};

} // namespace sandbox
