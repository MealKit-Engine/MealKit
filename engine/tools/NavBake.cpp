// mealkit_navbake --project <folder> --scene <file> [--check]: bakes assets/navmesh/<scene>.navmesh without a built game (docs/DECISIONS.md
// 2027-01-01 "mealkit_navbake"). MkRender runs it when the project has no <game>_headless.
//
// It makes the collision the project templates make at match start (templates/*/source/sim/World.cpp loadScene: solid objects, tilemaps and
// terrains, in scene order) and then runs the same code as <game>_headless --bake-navmesh, so a game that keeps to those rules gets the same
// bytes. What a game's own code adds can't be known here: the "NAVMESH without" line names the scene's objects only that code understands.
//
//   NAVMESH without <kind>:<count> ...      only when there are such objects
//   NAVMESH baked <asset> polygons <n> ...  (Headless.h bakeSceneNavMesh); errors are [ERROR] lines, exit code 1, --check: 2 when out of date
#include "mealkit/asset/ModelCache.h"
#include "mealkit/asset/ModelCollision.h"
#include "mealkit/asset/Terrain.h"
#include "mealkit/core/Log.h"
#include "mealkit/game/Headless.h"
#include "mealkit/game/ProjectSettings.h"
#include "mealkit/physics/PhysicsWorld.h"
#include "mealkit/platform/Paths.h"
#include "mealkit/scene/Scene.h"

#include <algorithm>
#include <cstdio>
#include <map>
#include <string>
#include <vector>

using namespace mealkit;

namespace {

// Friction isn't set: it doesn't change a triangle
void addCollision(physics::PhysicsWorld& world, const scene::Scene& flat, asset::ModelCache& models) {
    for (const scene::Entity& e : flat.entities) {
        physics::BodyDesc d;
        d.motion = physics::Motion::Static;
        d.position = e.position;
        if (e.is(scene::kTypeSolid)) {
            d.rotation = e.rotation;
            asset::createModelBody(world, e.model.empty() ? nullptr : models.get(e.model), e.scale, d);
        } else if (e.is(scene::kTypeTilemap)) {
            for (const scene::TileBox& box : scene::tilemapBoxes(e)) {
                d.position = box.center;
                world.createBox(box.size * 0.5f, d);
            }
        } else if (e.is(scene::kTypeTerrain)) { // rotation ignored: terrain is axis-aligned
            const asset::Terrain* terrain = models.terrain(scene::terrainFile(e));
            if (!terrain) continue;
            std::vector<f32> heights;
            asset::terrainHeights(terrain->map, e.scale.y, heights);
            const f32 cells = static_cast<f32>(terrain->map.size - 1);
            world.createHeightField(heights.data(), terrain->map.size, e.scale * -0.5f, e.scale.x / cells, e.scale.z / cells, d);
        }
    }
    world.optimize();
}

// Kinds only the game's code turns into something: its own, and joints (a game may let a joint's solids move)
std::string gameObjects(const scene::Scene& flat) {
    std::map<std::string, u32> counts;
    for (const scene::Entity& e : flat.entities) {
        const auto& known = scene::builtinTypes();
        const bool builtin = std::any_of(known.begin(), known.end(), [&](const reflect::TypeInfo* t) { return e.type == t->name; });
        if (!builtin || e.is(scene::kTypeJoint)) ++counts[e.type];
    }
    std::string out;
    for (const auto& [kind, count] : counts) out += " " + kind + ":" + std::to_string(count);
    return out;
}

int usage() {
    std::printf("usage: mealkit_navbake --project <folder> --scene <file> [--check]\n"
                "  bakes assets/navmesh/<scene>.navmesh from the scene's solid objects, tilemaps and terrains, without the game's code.\n"
                "  <file> is a path in the project (assets/scenes/arena.scene) or a full one. --check: exit 2 when the file is out of date\n");
    return 1;
}

} // namespace

int main(int argc, char** argv) {
    log::setDialogs(false);
    std::string project, sceneFile;
    bool check = false;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--project" && i + 1 < argc) project = argv[++i];
        else if (a == "--scene" && i + 1 < argc) sceneFile = argv[++i];
        else if (a == "--check") check = true;
        else return usage();
    }
    if (project.empty() || sceneFile.empty()) return usage();
    setProjectRoot(project);

    game::ProjectFile settings;
    if (!game::loadGameProject(settings, nullptr, nullptr)) { // other settings would bake another mesh
        MEALKIT_ERROR("Cannot read %s/mealkit.project", project.c_str());
        return 1;
    }
    game::applyTickRate(settings.settings);
    const std::string path = isAbsolutePath(sceneFile) ? sceneFile : findAsset(sceneFile);
    scene::Scene scene;
    std::string error = "no such file";
    if (path.empty() || !scene::load(scene, path, &error)) {
        MEALKIT_ERROR("Cannot load scene %s: %s", sceneFile.c_str(), error.c_str());
        return 1;
    }
    const scene::Scene flat = scene::flattened(scene);
    if (const std::string left = gameObjects(flat); !left.empty()) std::printf("NAVMESH without%s\n", left.c_str());

    asset::ModelCache models; // CPU data only (no renderer)
    asset::ModelKindSettings kinds[asset::kModelKindCount];
    game::modelKindSettings(settings.settings, kinds);
    models.setKindSettings(kinds);
    physics::PhysicsWorld world;
    world.init(4096, 1); // as the templates do
    addCollision(world, flat, models);
    return game::bakeSceneNavMesh(world, scene.name, settings.settings.navmesh, check);
}
