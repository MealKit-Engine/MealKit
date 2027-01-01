#include "view/Draw.h"

#include "mealkit/render/SceneLights.h"

#include <string>
#include <utility>
#include <vector>

using namespace mealkit;

namespace luautrial {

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
               render::DrawList& out) {
    const render::MeshId box = models.boxMesh();
    for (auto [id, pawn] : current.pawns) {
        const Pawn* before = previous.pawns.get(id); // nullptr when it appeared this tick
        const Vec3 at = lerp(before ? before->position : pawn.position, pawn.position, alpha);
        Vec3 size = look.pawnSize;
        Vec3 center = at;
        if (world.rules.loaded() && world.rules.number(current.cells.data(), ("player." + std::to_string(pawn.player) + ".down").c_str()) != 0.0) {
            center.y -= size.y * 0.4f; // lying down
            std::swap(size.x, size.y);
        }
        out.add(box, {center, look.playerColors[pawn.player % look.playerColors.size()].value, Quat{}, size, 0});
    }
    if (!world.rules.loaded()) return;
    // What the rules spawned: a box in the colour and size the rules file gives
    std::vector<luaurules::ThingView> now, before;
    world.rules.things(current.cells.data(), now);
    world.rules.things(previous.cells.data(), before);
    size_t b = 0;
    for (const luaurules::ThingView& t : now) {
        while (b < before.size() && (before[b].kind < t.kind || (before[b].kind == t.kind && before[b].slot < t.slot))) ++b;
        Vec3 at{static_cast<f32>(t.x), 0.0f, static_cast<f32>(t.z)};
        if (b < before.size() && before[b].kind == t.kind && before[b].slot == t.slot && before[b].generation == t.generation)
            at = lerp(Vec3{static_cast<f32>(before[b].x), 0.0f, static_cast<f32>(before[b].z)}, at, alpha);
        const luaurules::KindInfo& kind = world.rules.kinds()[t.kind];
        at.y = kind.size * 0.5f;
        out.add(box, {at, kind.color, Quat{}, Vec3{kind.size, kind.size, kind.size}, 0});
    }
}

} // namespace luautrial
