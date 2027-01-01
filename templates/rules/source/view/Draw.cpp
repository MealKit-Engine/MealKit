#include "view/Draw.h"

#include "mealkit/render/ModelDraw.h"
#include "mealkit/render/SceneLights.h"

#include <cmath>
#include <string>
#include <utility>
#include <vector>

using namespace mealkit;

namespace sandbox {

void applyEnvironment(const scene::Environment& env, asset::ModelCache& models, render::FrameParams& frame) {
    frame.sunDirection = env.sunDirection;
    frame.sunColor = env.sunColor;
    frame.skyColor = env.skyColor;
    frame.groundColor = env.groundColor;
    frame.fogColor = env.fogColor;
    frame.fogDensity = env.fogDensity;
    frame.environment = models.environment(env.hdri);
    frame.environmentIntensity = env.hdriIntensity;
    frame.environmentRotation = env.hdriRotation * (3.14159265f / 180.0f);
    frame.post = render::postParams(models, env.post);
    render::heightFog(frame, env.post);
}

void applyLights(const scene::Scene& scene, std::vector<render::PointLight>& lights, render::SpriteTextures& pictures, render::FrameParams& frame) {
    lights.clear();
    render::addSceneLights(scene, lights, &pictures);
    frame.lights = lights.data();
    frame.lightCount = static_cast<u32>(lights.size());
}

void applyProbes(const scene::Scene& scene, asset::ModelCache& models, std::vector<render::ReflectionProbe>& probes,
                 render::FrameParams& frame) {
    render::probes(models, scene, probes);
    frame.probes = probes.data();
    frame.probeCount = static_cast<u32>(probes.size());
}

void drawWorld(const World& world, const WorldState& previous, const WorldState& current, f32 alpha, const ViewTuning& look, asset::ModelCache& models,
               Characters& characters, render::DrawList& out) {
    const render::MeshId box = models.boxMesh();
    const CharacterLook& cl = look.character;
    const asset::Model* figure = cl.model.empty() ? nullptr : models.view(cl.model);
    if (figure && !figure->skinned()) figure = nullptr;
    rules::Rules::Values values; // the rules' own fields, for the animation states
    for (auto [id, pawn] : current.pawns) {
        const Pawn* before = previous.pawns.get(id); // nullptr when it appeared this tick
        const Vec3 at = lerp(before ? before->position : pawn.position, pawn.position, alpha);
        const u32 color = look.playerColors[pawn.player % look.playerColors.size()].value;
        // A player field "down" of the rules, if there is one: lying on the ground
        const bool down = world.rules.loaded() && world.rules.number(current.cells.data(), "player." + std::to_string(pawn.player) + ".down") == 1.0;
        if (figure) {
            if (world.rules.loaded()) world.rules.playerValues(current.cells.data(), pawn.player, values);
            Characters::Who who;
            who.key = Characters::playerKey(pawn.player);
            who.life = Characters::lifeOf(id);
            who.foot = at - Vec3{0, cl.footOffset, 0};
            who.velocity = pawn.velocity;
            who.grounded = pawn.mover.grounded != 0;
            who.down = down;
            if (cl.playerColor && !figure->vrm.valid()) who.color = color;
            characters.draw(models, *figure, cl.animation, cl.weapon, cl, who, values, out);
            continue;
        }
        Vec3 size = look.pawnSize;
        Vec3 center = at;
        if (down) {
            center.y -= (size.y - size.x) * 0.5f;
            std::swap(size.x, size.y);
        }
        out.add(box, {center, color, Quat{}, size, 0});
    }
    if (!world.rules.loaded()) return;
    // rules.things: a model, or a box in the color and size the rules give. Both lists are sorted by kind and slot
    std::vector<rules::ThingView> now, before;
    world.rules.things(current.cells.data(), now);
    world.rules.things(previous.cells.data(), before);
    size_t b = 0;
    for (const rules::ThingView& t : now) {
        while (b < before.size() && (before[b].kind < t.kind || (before[b].kind == t.kind && before[b].slot < t.slot))) ++b;
        Vec3 at = t.position;
        Quat rotation = t.rotation;
        Vec3 velocity;
        if (b < before.size() && before[b].kind == t.kind && before[b].slot == t.slot && before[b].generation == t.generation) {
            at = lerp(before[b].position, t.position, alpha);
            rotation = nlerp(before[b].rotation, t.rotation, alpha);
            velocity = (t.position - before[b].position) / world.tickDt;
            if (lengthSq(velocity) > 2500.0f) velocity = {}; // const-ok: 50 m/s, put somewhere else by the rules
        }
        const rules::KindInfo& kind = world.rules.kinds()[t.kind];
        const asset::Model* model = kind.model.empty() ? nullptr : models.view(kind.model);
        if (model) { // as big as it was made, standing on the underside of the thing
            const Vec3 foot = at - rotate(rotation, Vec3{0.0f, kind.size.y * 0.5f, 0.0f});
            if (model->skinned()) { // animated like a player; it looks where it goes unless the physics turns it
                world.rules.thingValues(current.cells.data(), t, values);
                Characters::Who who;
                who.key = Characters::thingKey(t.kind, t.slot);
                who.life = t.generation;
                who.foot = foot;
                who.velocity = velocity;
                who.grounded = std::abs(velocity.y) < 1.0f; // const-ok: m/s, walking over uneven ground
                who.turns = kind.body == rules::Shape::None || kind.upright;
                who.rotation = rotation;
                who.color = kind.color.value;
                characters.draw(models, *model, kind.animation.empty() ? cl.animation : kind.animation, {}, cl, who, values, out);
                continue;
            }
            render::addModel(out, *model, model->lods[0], {foot, kind.color.value, rotation, {1.0f, 1.0f, 1.0f}, 0}, {}, characters.deforms().seconds(), characters.deforms(), Characters::thingKey(t.kind, t.slot));
        } else out.add(box, {at, kind.color.value, rotation, kind.size, 0});
    }
}

} // namespace sandbox
