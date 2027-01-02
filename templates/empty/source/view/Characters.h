#pragma once

#include "sim/World.h"
#include "view/ViewTuning.h"

#include "mealkit/asset/AnimStates.h"
#include "mealkit/asset/Deform.h"
#include "mealkit/render/DrawList.h"
#include "mealkit/render/ModelDraw.h"

#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

// The players as characters with a skeleton (.vrm, .glb, .gltf). Nothing here needs a change for another one: drop the model into MkRender and its
// Character Setup fills in the model in assets/view.tuning (CharacterLook), its animation files and what swings beside it (<model>.import).
// How it moves is assets/animation/<set>.anim. Its states can ask about speed (m/s over the ground) and grounded ("-> move if speed > 0.6"), and wait
// for the game's events ("-> wave on Jump": the names of GameEvent in sim/World.h). More to ask about: m_params.set() in draw().
// View only: reads the simulation, never writes it.
namespace sandbox {

class Characters {
public:
    void start(); // a match begins: reads the animation files, forgets who was there
    void update(mealkit::f64 dt) { m_states.poll(dt); } // saved animation files apply while playing
    void hear(const GameEvent& event); // events of a tick, before it is drawn

    // Every frame: the view clock and the wind, then one call per character. at: its body's center
    void begin(mealkit::f64 seconds, Vec3 wind);
    void draw(const mealkit::asset::Model& model, const CharacterLook& look, Id<Pawn> id, const Pawn& pawn, Vec3 at, u32 color, mealkit::render::DrawList& out);

    // Events of the animations drawn since begin ("event 0.25 Footstep"): reactions of assets/game.feedback by that name
    const std::vector<std::pair<std::string, Vec3>>& events() const { return m_events; }
    mealkit::asset::DeformStates& deforms() { return m_deforms; } // also for the scene's models (by entity id)

private:
    struct Figure {
        Id<Pawn> life; // another one: somebody new in the same place
        mealkit::f64 seen = 0.0;
        mealkit::Quat facing;
        mealkit::asset::AnimInstance anim;
        mealkit::asset::AnimParams params;
    };
    mealkit::asset::AnimStates m_states;
    mealkit::asset::DeformStates m_deforms; // hair, skirts, trails and held models
    std::unordered_map<u32, Figure> m_figures; // by player
    std::vector<std::pair<std::string, Vec3>> m_events;
    mealkit::f64 m_seconds = -1.0;
    f32 m_dt = 0.0f;
};

} // namespace sandbox
