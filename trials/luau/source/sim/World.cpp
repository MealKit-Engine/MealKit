#include "sim/World.h"

#include "sim/Systems.h"

#include "mealkit/asset/ModelCollision.h"
#include "mealkit/core/Hash.h"
#include "mealkit/core/Log.h"
#include "mealkit/core/Profile.h"

#include <cstring>

namespace luautrial {
namespace {

using mealkit::physics::BodyDesc;
using mealkit::physics::Motion;
namespace scene = mealkit::scene;

// The scene's collision objects (static: box, or what the model's import settings say, the convex hull by default), terrain, spawn points.
// Game object kinds (sim/Objects.h) are read here with scene::readObject<T>(entity).
void loadScene(World& world, const scene::Scene& scene, mealkit::asset::ModelCache& models) {
    for (const scene::Entity& e : scene.entities) {
        if (e.is(scene::kTypeSolid)) {
            BodyDesc d;
            d.motion = Motion::Static;
            d.position = e.position;
            d.rotation = e.rotation;
            d.friction = world.tuning.solidFriction;
            const mealkit::asset::Model* model = e.model.empty() ? nullptr : models.get(e.model);
            mealkit::asset::createModelBody(world.physics, model, e.scale, d);
        } else if (e.is(scene::kTypeTerrain)) { // heightmap (rotation ignored: terrain is axis-aligned)
            const mealkit::asset::Terrain* terrain = models.terrain(scene::terrainFile(e));
            if (!terrain) continue;
            const mealkit::asset::Heightmap& map = terrain->map;
            std::vector<f32> heights;
            mealkit::asset::terrainHeights(map, e.scale.y, heights);
            BodyDesc d;
            d.position = e.position;
            d.friction = world.tuning.solidFriction;
            const f32 cells = static_cast<f32>(map.size - 1);
            world.physics.createHeightField(heights.data(), map.size, e.scale * -0.5f, e.scale.x / cells, e.scale.z / cells, d);
        } else if (e.is(scene::kTypeSpawn)) {
            world.spawns.push_back(e.position);
        }
    }
    world.physics.optimize();
}

} // namespace

void World::reset(u64 seed, u32 playerCount, const Tuning& tuningValue, const scene::Scene& scene,
                  mealkit::asset::ModelCache& models, const std::string& rulesSource, u32 tickRateValue, u32 physicsThreads) {
    physics.init(4096, physicsThreads);
    tickRate = tickRateValue ? tickRateValue : 30u;
    tickDt = 1.0f / static_cast<f32>(tickRate);
    tuning = tuningValue;
    physics.setGravity(tuning.gravity);
    spawns.clear();
    state = WorldState{};
    events.clear();

    // Fixed body creation order: scene → characters
    loadScene(*this, scene, models);
    state.playerCount = playerCount;
    for (u32 i = 0; i < playerCount; ++i) state.slots[i].connected = true;
    state.pawns.init(mealkit::session::kMaxPlayers * 2); // with a 0-tick respawn wait, the old and new character coexist within one tick
    respawnPawns(*this);
    state.pawns.endTick();
    sensePawns(*this);
    if (rules.load(rulesSource, "main.luau", kRuleCells)) startRules(*this, seed);
    else MEALKIT_ERROR("Rules: %s", rules.error().c_str());
    events.clear(); // spawn events of the first characters aren't sent
}

bool World::reloadRules(const std::string& source, std::string& error) {
    luaurules::RulesVm old;
    std::vector<u64> before(state.cells.begin(), state.cells.end());
    const bool had = rules.loaded();
    rules.swap(old);
    if (!rules.load(source, "main.luau", kRuleCells)) {
        error = rules.error();
        rules.swap(old);
        return false;
    }
    if (had) rules.migrate(old, before.data(), state.cells.data());
    else startRules(*this, state.tick);
    return true;
}

void World::setTuning(const Tuning& value) {
    tuning = value;
    physics.setGravity(tuning.gravity);
}

void World::step(const mealkit::session::TickInputs& tickInputs) {
    MEALKIT_ZONE("World::step");
    for (u32 i = 0; i < state.playerCount; ++i) std::memcpy(&inputs[i], tickInputs.players[i].bytes, sizeof(GameInput));
    events.clear();

    applyCommands(*this, tickInputs); // confirmed commands: player index → send order
    respawnPawns(*this);
    movePawns(*this);
    physics.step(tickDt, 2); // splits a tick into 2 physics substeps for stability
    removeFallenPawns(*this);
    sensePawns(*this);
    stepRules(*this);
    // End of tick: delete bodies of characters removed this tick, and put ones created this tick into iteration from the next tick
    state.pawns.endTick([this](Pawn& pawn) { mealkit::sim::destroyMover(physics, pawn.mover); });
    ++state.tick;
}

u64 World::hash() const {
    mealkit::Hasher h;
    mealkit::reflect::hashStruct(mealkit::reflect::typeOf<WorldState>(), &state, h); // all declared state fields
    physics.hashState(h);
    return h.value;
}

} // namespace luautrial
