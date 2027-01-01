#include "view/Characters.h"

#include "mealkit/asset/Retarget.h"
#include "mealkit/core/Log.h"

#include <algorithm>
#include <cmath>

using namespace mealkit;

namespace sandbox {
namespace {

constexpr u64 kWeapon = 1ull << 63; // the weapon's own key beside its owner's

// Where the weapon goes: the model's attach point, else its right hand
bool weaponPoint(const asset::Model& model, const std::string& name, asset::AttachPoint& out) {
    if (const asset::AttachPoint* point = model.attachPoint(name)) return out = *point, true;
    const i32 bone = asset::humanBoneNamed("rightHand");
    if (bone < 0 || static_cast<size_t>(bone) >= model.skeleton.human.size() || model.skeleton.human[static_cast<size_t>(bone)] < 0) return false;
    out = {name, model.skeleton.joints[static_cast<size_t>(model.skeleton.human[static_cast<size_t>(bone)])].name, {}, {}};
    return true;
}

// Without animation states: the clip called idle, else the first one
void plainPose(const asset::Model& model, f64 seconds, std::vector<asset::JointPose>& pose) {
    const asset::AnimationClip* clip = asset::findClip(model.clips, "idle");
    if (!clip && !model.clips.empty()) clip = &model.clips.front();
    if (clip) asset::samplePose(model.skeleton, *clip, static_cast<f32>(std::fmod(seconds, 4096.0)), true, pose);
    else asset::restPose(model.skeleton, pose);
}

} // namespace

void Characters::start() {
    m_states.load();
    m_deforms.clear();
    m_figures.clear();
    m_events.clear();
    m_told.clear();
    m_seconds = -1.0;
}

Characters::Figure& Characters::figure(u64 key, u32 life) {
    Figure& f = m_figures[key];
    if (f.life != life) f = {};
    f.life = life;
    f.seen = m_seconds;
    return f;
}

void Characters::hear(const World& world, const GameEvent& event) {
    if (event.player < world.state.playerCount && playerPawn(world.state, event.player))
        figure(playerKey(event.player), lifeOf(world.state.slots[event.player].pawn)).params.trigger(reflect::enumName(event.kind));
}

void Characters::hear(const World& world, const rules::Event& event) {
    const std::string& name = world.rules.eventNames()[event.kind];
    if (event.player >= 0 && playerPawn(world.state, static_cast<u32>(event.player)))
        figure(playerKey(static_cast<u32>(event.player)), lifeOf(world.state.slots[event.player].pawn)).params.trigger(name);
    else if (event.thingKind >= 0)
        figure(thingKey(static_cast<u32>(event.thingKind), event.thingSlot), event.thingGeneration).params.trigger(name);
}

void Characters::begin(f64 seconds, Vec3 wind) {
    m_dt = m_seconds < 0.0 ? 0.0f : static_cast<f32>(std::clamp(seconds - m_seconds, 0.0, 0.1));
    m_seconds = seconds;
    std::erase_if(m_figures, [&](const auto& entry) { return seconds - entry.second.seen > 1.0; });
    m_deforms.begin(seconds, wind);
    m_events.clear();
}

void Characters::draw(asset::ModelCache& models, const asset::Model& model, const std::string& animation, const std::string& weapon,
                      const CharacterLook& look, const Who& who, const rules::Rules::Values& values, render::DrawList& out) {
    Figure& f = figure(who.key, who.life);
    if (model.clips.empty() && std::find(m_told.begin(), m_told.end(), model.path) == m_told.end()) {
        MEALKIT_WARN("%s has no animations, so it stands still: give it an animation file in MkRender (Inspector, Animations)", model.path.c_str());
        m_told.push_back(model.path);
    }

    const f32 speed = std::sqrt(who.velocity.x * who.velocity.x + who.velocity.z * who.velocity.z);
    Quat facing = who.rotation;
    if (who.turns) {
        if (speed > look.turnMinSpeed) {
            const Quat goal = quatFromAxisAngle({0, 1, 0}, std::atan2(who.velocity.x, who.velocity.z));
            f.facing = f.fresh ? goal : nlerp(f.facing, goal, 1.0f - std::exp(-look.turnRate * m_dt));
        }
        facing = f.facing;
    }
    f.fresh = false;

    for (const auto& [name, value] : values) f.params.set(name, static_cast<f32>(value));
    f.params.set("speed", speed); // measured, also where the rules have a field of this name
    f.params.set("grounded", who.grounded);

    thread_local std::vector<asset::JointPose> pose;
    thread_local std::vector<asset::BoneMatrix> palette;
    thread_local std::vector<f32> weights;
    thread_local std::vector<std::string> events;
    const i32 set = m_states.findSet(animation);
    bool lying = who.down;
    if (set >= 0) {
        for (const asset::AnimStates::State& state : m_states.set(static_cast<u32>(set)).states) lying = lying && state.name != "down";
        events.clear();
        asset::updateAnim(m_states, set, model.clips, f.anim, f.params, m_dt, &events);
        for (std::string& event : events) m_events.emplace_back(std::move(event), who.foot);
        asset::animPose(m_states, model.skeleton, model.clips, f.anim, pose);
        asset::animMorphs(m_states, model.morphs, model.clips, f.anim, weights);
    } else {
        f.params.triggers.clear();
        plainPose(model, m_seconds, pose);
        asset::restMorphs(model.morphs, weights);
    }
    asset::setMorph(model.morphs, weights, "blink", who.down ? 1.0f : asset::blinkWeight(m_seconds, static_cast<u32>(who.key)));
    asset::skinPalette(model.skeleton, pose, palette);

    Vec3 foot = who.foot;
    if (lying) { // on its back, with its middle where it stood
        const f32 height = model.boundsMax.y - model.boundsMin.y;
        foot = foot + rotate(facing, Vec3{0, 0, height * look.scale * 0.5f}) + Vec3{0, look.lyingHeight, 0};
        facing = facing * quatFromAxisAngle({1, 0, 0}, -1.5707963f);
    }
    const Vec3 scale = Vec3{1, 1, 1} * look.scale;
    render::addDeformed(out, model, {foot, who.color, facing, scale, 0}, palette, &weights, m_deforms.at(who.key), m_seconds, m_deforms.wind(), nullptr, who.foot.y,
                        &f.anim);

    // The weapon of view.tuning. One that is only out at times is a `hold` line of the model instead, which addDeformed draws
    const asset::Model* held = weapon.empty() ? nullptr : models.view(weapon);
    asset::AttachPoint point;
    Vec3 at;
    Quat turn;
    if (!held || !weaponPoint(model, look.weaponPoint, point) || !asset::attachPlace(model.skeleton, pose, point, foot, facing, scale, at, turn)) return;
    thread_local std::vector<asset::BoneMatrix> rest;
    rest.clear();
    if (held->skinned()) asset::restPose(held->skeleton, pose), asset::skinPalette(held->skeleton, pose, rest);
    render::addDeformed(out, *held, {at, 0xFFFFFFFFu, turn, scale, 0}, rest, nullptr, m_deforms.at(who.key | kWeapon), m_seconds, m_deforms.wind(), nullptr, who.foot.y,
                        &f.anim); // its own trails and effects go by the character's animation events
}

} // namespace sandbox
