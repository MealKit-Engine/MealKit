#include "view/Characters.h"

#include <algorithm>
#include <cmath>

using namespace mealkit;

namespace sandbox {

void Characters::start() {
    m_states.load();
    m_deforms.clear();
    m_figures.clear();
    m_events.clear();
    m_seconds = -1.0;
}

void Characters::hear(const GameEvent& event) {
    if (const auto f = m_figures.find(event.player); f != m_figures.end()) f->second.params.trigger(reflect::enumName(event.kind));
}

void Characters::begin(f64 seconds, Vec3 wind) {
    m_dt = m_seconds < 0.0 ? 0.0f : static_cast<f32>(std::clamp(seconds - m_seconds, 0.0, 0.1));
    m_seconds = seconds;
    std::erase_if(m_figures, [&](const auto& entry) { return seconds - entry.second.seen > 1.0; });
    m_deforms.begin(seconds, wind);
    m_events.clear();
}

void Characters::draw(const asset::Model& model, const CharacterLook& look, Id<Pawn> id, const Pawn& pawn, Vec3 at, u32 color, render::DrawList& out) {
    // It turns to where it goes
    const f32 speed = std::sqrt(pawn.velocity.x * pawn.velocity.x + pawn.velocity.z * pawn.velocity.z);
    const Quat goal = quatFromAxisAngle({0, 1, 0}, std::atan2(pawn.velocity.x, pawn.velocity.z));
    Figure& f = m_figures[pawn.player];
    if (f.life != id) f = {.life = id};
    f.seen = m_seconds;
    if (speed > look.turnMinSpeed) f.facing = nlerp(f.facing, goal, 1.0f - std::exp(-look.turnRate * m_dt));

    // What the animation states can ask about
    f.params.set("speed", speed);
    f.params.set("grounded", pawn.mover.grounded != 0);

    thread_local std::vector<asset::JointPose> pose;
    thread_local std::vector<asset::BoneMatrix> palette;
    thread_local std::vector<f32> weights; // of the expressions
    thread_local std::vector<std::string> events;
    events.clear();
    const Vec3 foot = at - Vec3{0, look.footOffset, 0};
    if (const i32 set = m_states.findSet(look.animation); set >= 0) {
        asset::updateAnim(m_states, set, model.clips, f.anim, f.params, m_dt, &events);
        for (std::string& event : events) m_events.emplace_back(std::move(event), foot);
        asset::animPose(m_states, model.skeleton, model.clips, f.anim, pose);
        asset::animMorphs(m_states, model.morphs, model.clips, f.anim, weights);
    } else {
        f.params.triggers.clear();
        asset::restPose(model.skeleton, pose);
        asset::restMorphs(model.morphs, weights);
    }
    asset::setMorph(model.morphs, weights, "blink", asset::blinkWeight(m_seconds, pawn.player));
    asset::skinPalette(model.skeleton, pose, palette);
    // The scene's models have their numbers in m_deforms too, far below the players'
    render::addDeformed(out, model, {foot, color, f.facing, Vec3{1, 1, 1} * look.scale, 0}, palette, &weights, m_deforms.at(1ull << 48 | pawn.player), m_seconds, m_deforms.wind(), nullptr,
                        foot.y, &f.anim);
}

} // namespace sandbox
