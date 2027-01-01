#pragma once

#include "mealkit/core/Math.h"
#include "mealkit/core/Reflect.h"
#include "mealkit/sim/Movement.h"

// Game tuning values: assets/game.tuning (edited in the editor [Tuning] panel). The World copies it at match start and reads it as world.tuning.
// In multiplayer it's fixed at match start and goes into the content hash (peers using different values are rejected).
// Values that differ per map go in scene objects (sim/Objects.h), display-only values in view/ViewTuning.h (engine docs/CODING_MODEL.md "Where to put numbers").
namespace luautrial {

MEALKIT_STRUCT(Tuning) {
    // Characters (engine movement modes, mealkit/sim/Movement.h)
    MEALKIT_FIELD(mealkit::sim::MoveTuning, move, {}, "Movement");
    MEALKIT_FIELD(mealkit::Vec3, gravity, (mealkit::Vec3{0.0f, -20.0f, 0.0f}), "Gravity (m/s²)");
    MEALKIT_FIELD(mealkit::f32, pawnHalfHeight, 0.9f, "Character half height (m)");
    MEALKIT_FIELD(mealkit::f32, pawnRadius, 0.45f, "Character radius (m)");
    MEALKIT_FIELD(mealkit::f32, pawnMass, 80.0f, "Character mass (kg)");
    MEALKIT_FIELD(mealkit::f32, spawnSpacing, 1.2f, "Step aside this far when there are more players than spawn points (m)");
    MEALKIT_FIELD(mealkit::f32, fallHeight, -20.0f, "Falling below this height respawns (m)");
    MEALKIT_FIELD(mealkit::Ticks, respawn, mealkit::Ticks::seconds(1.5f), "Respawn delay (s)");
    // Scene
    MEALKIT_FIELD(mealkit::f32, solidFriction, 0.8f, "Friction of the scene's solids");
};

} // namespace luautrial
