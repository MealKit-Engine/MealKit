#include "view/Draw.h"

#include "mealkit/render/SceneLights.h"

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

void drawWorld(const WorldState& previous, const WorldState& current, f32 alpha, const ViewTuning& look, asset::ModelCache& models,
               render::DrawList& out) {
    const render::MeshId box = models.boxMesh();
    for (auto [id, pawn] : current.pawns) {
        const Pawn* before = previous.pawns.get(id); // nullptr when it appeared this tick
        const Vec3 at = lerp(before ? before->position : pawn.position, pawn.position, alpha);
        out.add(box, {at, look.playerColors[pawn.player % look.playerColors.size()].value, Quat{}, look.pawnSize, 0});
    }
}

} // namespace sandbox
