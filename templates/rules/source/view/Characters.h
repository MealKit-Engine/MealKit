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

// Characters with a skeleton: the players, and things of the rules whose model has one. All of it is data, nothing here needs a change for another
// character: the model, its animation states and a weapon are in assets/view.tuning (CharacterLook), the states in assets/animation/<set>.anim, and
// animation files, attach points, trails and held models are beside the model (<model>.import, set in MkRender).
//
// What the animation states can ask about ("-> run if speed > 0.5"):
//   speed (m/s over the ground), grounded, and every field the rules declare for the player or thing (down, hearts ...: true is 1)
// and what starts one ("-> attack on Attack"): an event the rules emit for that player or thing (emit("Attack", p)), and Spawn and Jump.
// View only: reads the simulation, never writes it.
namespace sandbox {

class Characters {
public:
    void start(); // a match begins: reads the animation files, forgets who was there
    void update(mealkit::f64 dt) { m_states.poll(dt); } // saved animation files apply while playing
    // Events of a tick, before it is drawn
    void hear(const World& world, const GameEvent& event);
    void hear(const World& world, const mealkit::rules::Event& event);

    // Every frame: the view clock and the wind, then one call per character
    void begin(mealkit::f64 seconds, Vec3 wind);
    struct Who {
        mealkit::u64 key = 0;    // playerKey or thingKey
        u32 life = 0;            // another number: somebody new in the same place
        Vec3 foot;               // where it stands
        Vec3 velocity;           // m/s
        bool grounded = true;
        bool turns = true;       // looks where it goes; else `rotation`
        mealkit::Quat rotation;
        u32 color = 0xFFFFFFFFu; // multiplies the model's own
        bool down = false;       // lies on the ground, unless the animation has a state for it ("state down")
    };
    void draw(mealkit::asset::ModelCache& models, const mealkit::asset::Model& model, const std::string& animation, const std::string& weapon,
              const CharacterLook& look, const Who& who, const mealkit::rules::Rules::Values& values, mealkit::render::DrawList& out);

    static mealkit::u64 playerKey(u32 player) { return 1ull << 48 | player; }
    static mealkit::u64 thingKey(u32 kind, u32 slot) { return 2ull << 48 | static_cast<mealkit::u64>(kind) << 32 | slot; }
    static u32 lifeOf(const Id<Pawn>& pawn) { return pawn.generation << 16 ^ pawn.slot; }

    // Events of the animations drawn since begin ("event 0.25 Footstep"): reactions of assets/game.feedback by that name
    const std::vector<std::pair<std::string, Vec3>>& events() const { return m_events; }
    mealkit::asset::DeformStates& deforms() { return m_deforms; } // also for the scene's models (by entity id)

private:
    struct Figure {
        u32 life = 0;
        bool fresh = true;
        mealkit::f64 seen = 0.0;
        mealkit::Quat facing;
        mealkit::asset::AnimInstance anim;
        mealkit::asset::AnimParams params;
    };
    Figure& figure(mealkit::u64 key, u32 life);

    mealkit::asset::AnimStates m_states;
    mealkit::asset::DeformStates m_deforms; // hair, skirts, trails and held models
    std::unordered_map<mealkit::u64, Figure> m_figures;
    std::vector<std::pair<std::string, Vec3>> m_events;
    std::vector<std::string> m_told; // models that can't be animated: said once
    mealkit::f64 m_seconds = -1.0;
    f32 m_dt = 0.0f;
};

} // namespace sandbox
