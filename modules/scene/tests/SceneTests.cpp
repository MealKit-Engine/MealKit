// Vendored copy of module-scene v0.15.0; change it in that repo (tools\module.ps1 update), not here.
// Unit tests of the scene module, built into the engine's mealkit_tests (engine repo builds only; docs/ENGINE_MODULES.md "Tests").
//   mealkit_tests --only scene
#include <limits>
#include <atomic>

#include "mealkit/core/SystemRegistry.h"
#include "mealkit/core/Composition.h"
#include "mealkit/core/DetMath.h"
#include "mealkit/core/Hash.h"
#include "mealkit/core/Log.h"
#include "mealkit/core/Memory.h"
#include "mealkit/core/Random.h"
#if MEALKIT_TEST_FRONT // front end (bug reports, audio): not in the Linux/macOS headless build
#include "mealkit/platform/ProcessPool.h"
#include <chrono>
#include <thread>
#endif
#include "mealkit/core/Zip.h"
#include "mealkit/jobs/Jobs.h"
#include "mealkit/core/Clock.h"
#include "mealkit/platform/Socket.h"
#include "mealkit/core/Reflect.h"
#include "mealkit/core/TextFormat.h"
#include "mealkit/platform/Input.h"
#include "mealkit/platform/Pack.h"
#include "mealkit/platform/Paths.h"
#include "mealkit/scene/Scene.h"
#include "mealkit/scene/SceneParts.h"

#include "TestRegistry.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

using namespace mealkit;

namespace {

#if MEALKIT_TEST_UI

// Paths (E1): points text round trip, world baking, integer millimeter distances, wrap/clamp sampling, closest point, hash
TEST_CASE(scene, scene_paths) {
    const reflect::TypeInfo* type = scene::findType(scene::kTypePath, nullptr);
    TEST_CHECK(type && type->field("points") && type->field("closed") && !(type->flags & reflect::kObjectCosmetic));
    const std::vector<Vec3> pts = scene::parsePathPoints("0 0 0; 4 0 0;bad; 4 0 3");
    TEST_CHECK(pts.size() == 3 && pts[2].z == 3.0f);
    TEST_CHECK(scene::formatPathPoints(pts) == "0 0 0; 4 0 0; 4 0 3");
    scene::Scene s;
    scene::Entity& e = s.add(scene::kTypePath, "Patrol");
    e.position = {10.0f, 1.0f, 0.0f};
    e.fields = {{"points", "0 0 0; 4 0 0; 4 0 3"}};
    scene::ScenePath open = scene::readPath(e);
    TEST_CHECK(open.valid() && !open.closed && open.length == 7000 && open.distance.size() == 3 && open.distance[1] == 4000);
    Vec3 p = scene::pathPoint(open, 2000);
    TEST_CHECK(p.x == 12.0f && p.y == 1.0f && p.z == 0.0f);
    p = scene::pathPoint(open, 5500);
    TEST_CHECK(p.x == 14.0f && p.z == 1.5f);
    p = scene::pathPoint(open, 99999); // an open path stops at its end
    TEST_CHECK(p.x == 14.0f && p.z == 3.0f);
    TEST_CHECK(scene::pathClosest(open, {13.0f, 1.0f, 2.0f}) == 4000 + 2000 && scene::pathClosest(open, {0.0f, 0.0f, 0.0f}) == 0);
    e.fields.emplace_back("closed", "true");
    scene::ScenePath loop = scene::readPath(e);
    TEST_CHECK(loop.closed && loop.length == 12000 && loop.distance.size() == 4); // 4 + 3 + the way back (5 m)
    p = scene::pathPoint(loop, 12000 + 2000); // a closed path wraps
    TEST_CHECK(p.x == 12.0f && p.z == 0.0f);
    p = scene::pathPoint(loop, 9500); // on the closing segment, halfway from (14, 3) back to (10, 0)
    TEST_CHECK(p.x == 12.0f && p.z == 1.5f);
    e.rotation = quatFromAxisAngle({0.0f, 1.0f, 0.0f}, 3.14159265f * 0.5f);
    scene::ScenePath turned = scene::readPath(e);
    TEST_CHECK(turned.length == loop.length && std::fabs(turned.points[1].z - (-4.0f)) < 1e-4f);
    const u64 base = s.contentHash();
    e.fields[0].second = "0 0 0; 4 0 0; 4 0 4";
    TEST_CHECK(s.contentHash() != base);
    // G14: a smooth path passes through every control point, is finite, close to the straight length and stays integer-measured
    scene::Entity& curve = s.add(scene::kTypePath, "Curve");
    curve.fields = {{"points", "0 0 0; 4 0 0; 4 0 4; 0 0 4"}, {"closed", "true"}};
    const scene::ScenePath straight = scene::readPath(curve);
    curve.fields.emplace_back("smooth", "true");
    curve.fields.emplace_back("smoothSteps", "4");
    const scene::ScenePath smooth = scene::readPath(curve);
    TEST_CHECK(smooth.valid() && smooth.closed && smooth.points.size() == 16 && smooth.distance.size() == 17);
    TEST_CHECK(smooth.points[0].x == 0.0f && smooth.points[4].x == 4.0f && smooth.points[4].z == 0.0f && smooth.points[8].z == 4.0f);
    TEST_CHECK(smooth.length != straight.length && smooth.length > straight.length * 9 / 10 && smooth.length < straight.length * 12 / 10); // the curve bulges past the square
    const Vec3 mid = scene::pathPoint(smooth, smooth.length / 2);
    TEST_CHECK(std::isfinite(mid.x) && std::isfinite(mid.z));
    curve.fields[0].second = "0 0 0; 8 0 0"; // two points stay a straight line
    TEST_CHECK(scene::readPath(curve).points.size() == 2);
    TEST_CHECK(!scene::readPath(s.add(scene::kTypePath, "Empty")).valid());
}
#endif

TEST_CASE(scene, scene_joint) {
    const reflect::TypeInfo* type = scene::findType(scene::kTypeJoint, nullptr);
    TEST_CHECK(type && type->field("bodyA") && type->field("bodyB") && type->field("breakForce") && !(type->flags & reflect::kObjectCosmetic));
    scene::Scene s;
    scene::Entity& e = s.add(scene::kTypeJoint, "Hinge 1");
    e.position = {1.0f, 2.0f, 3.0f};
    e.fields = {{"kind", "Hinge"}, {"bodyA", "Door"}, {"limitMin", "-90"}, {"limitMax", "90"}};
    scene::SceneJoint j = scene::readJoint(e);
    TEST_CHECK(j.fields.bodyA == "Door" && j.fields.bodyB.empty() && !j.fields.dynamicA && j.fields.dynamicB);
    TEST_CHECK(j.pivot.y == 2.0f && j.axis.y == 1.0f && std::abs(j.limitMax - 1.5707964f) < 1.0e-6f);
}

bool near(Vec3 a, Vec3 b) {
    return std::fabs(a.x - b.x) < 1e-4f && std::fabs(a.y - b.y) < 1e-4f && std::fabs(a.z - b.z) < 1e-4f;
}

TEST_CASE(scene, scene_hierarchy) {
    scene::Scene s;
    s.entities.reserve(8); // references returned by add() keep being used
    scene::Entity& parent = s.add(scene::kTypeSolid, "parent");
    parent.position = {10.0f, 0.0f, 0.0f};
    parent.rotation = detYawQuat(kDetHalfPi); // +x → -z ... verified by computation below
    parent.scale = {2.0f, 2.0f, 2.0f};
    scene::Entity& child = s.add(scene::kTypeSolid, "child");
    child.parent = parent.id;
    child.position = {1.0f, 0.0f, 0.0f};
    scene::Entity& grandchild = s.add(scene::kTypeSpawn, "grandchild");
    grandchild.parent = child.id;
    grandchild.position = {0.0f, 1.0f, 0.0f};

    const Vec3 expected = Vec3{10.0f, 0.0f, 0.0f} + rotate(s.entities[0].rotation, Vec3{2.0f, 0.0f, 0.0f});
    const scene::Transform cw = scene::worldTransform(s, s.entities[1]);
    TEST_CHECK(near(cw.position, expected) && near(cw.scale, {2.0f, 2.0f, 2.0f}));
    TEST_CHECK(near(scene::worldTransform(s, s.entities[2]).position, expected + Vec3{0.0f, 2.0f, 0.0f}));

    scene::setWorldTransform(s, s.entities[1], {{0.0f, 4.0f, 0.0f}, {}, {1.0f, 1.0f, 1.0f}});
    TEST_CHECK(near(scene::worldTransform(s, s.entities[1]).position, {0.0f, 4.0f, 0.0f}));

    TEST_CHECK(scene::isDescendant(s, 3, 1) && !scene::isDescendant(s, 1, 3) && scene::subtree(s, 2).size() == 2);
    const scene::Scene flat = scene::flattened(s);
    TEST_CHECK(flat.entities[2].parent == 0 &&
               near(flat.entities[2].position, scene::worldTransform(s, s.entities[2]).position));

    // Save → load: parents kept, invalid parents become top level
    s.entities[0].parent = 99;
    s.environment.post.exposure = -0.5f; // post values too (unrelated to the content hash)
    s.environment.post.lut = "textures/grade warm.cube";
    s.environment.post.bloomTint = {1.0f, 0.5f, 0.25f};
    TEST_CHECK(!s.environment.post.neutral); // a scene that says nothing looks as before
    s.environment.post.neutral = true;
    const std::string path = executableDirectory() + "\\test_hierarchy.scene";
    TEST_CHECK(scene::save(s, path));
    scene::Scene loaded;
    TEST_CHECK(scene::load(loaded, path));
    TEST_CHECK(loaded.name == fileStem(path) && !loaded.name.empty() && scene::flattened(loaded).name == loaded.name); // files baked for the scene go by it
    TEST_CHECK(loaded.entities.size() == 3 && loaded.entities[0].parent == 0 && loaded.entities[2].parent == 2);
    TEST_CHECK(loaded.environment.post.exposure == -0.5f && loaded.environment.post.lut == "textures/grade warm.cube" &&
               loaded.environment.post.bloomTint.y == 0.5f && loaded.environment.post.toneMapping && loaded.environment.post.neutral);
    TEST_CHECK(loaded.contentHash() == [&] {
        s.entities[0].parent = 0;
        return s.contentHash();
    }());
    removeFile(path);
}

// Reverb zones are view-only areas: fields read back, and adding one doesn't change the content hash (multiplayer peers may differ)
// A placed particle effect is a view-only marker: in the list of what isn't drawn, never in the content hash, and its file name survives a round trip
TEST_CASE(scene, scene_effect) {
    scene::Scene s;
    const u64 empty = s.contentHash();
    scene::Entity& e = s.add(scene::kTypeEffect, "Fire");
    e.position = {1, 2, 3};
    e.fields = {{"effect", "fire"}};
    TEST_CHECK(s.contentHash() == empty);
    TEST_CHECK(!scene::visibleInGame(e, nullptr));
    TEST_CHECK(scene::undrawnObjects(s, nullptr).entities.size() == 1);
    TEST_CHECK(scene::readObject<scene::EffectFields>(e).effect == "fire");
}

TEST_CASE(scene, scene_reverb_zone) {
    scene::Scene s;
    s.add(scene::kTypeSolid, "floor");
    const u64 before = s.contentHash();
    scene::Entity& zone = s.add(scene::kTypeReverbZone, "hall");
    zone.fields = {{"roomSize", "0.9"}, {"wet", "0.5"}};
    TEST_CHECK(s.contentHash() == before);
    const reflect::TypeInfo* type = scene::findType(scene::kTypeReverbZone, nullptr);
    TEST_CHECK(type && (type->flags & reflect::kObjectArea) && (type->flags & reflect::kObjectCosmetic));
    const scene::ReverbZoneFields f = scene::readObject<scene::ReverbZoneFields>(s.entities[1]);
    TEST_CHECK(f.roomSize == 0.9f && f.wet == 0.5f && f.damping == 0.5f && f.fade == 0.8f);
    TEST_CHECK(!scene::visibleInGame(s.entities[1], nullptr));
}

// Rooms of sound: the room name of a zone and the doors between rooms are view only too
// A scatter layer's placement rules are MkRender's: the game keeps them, draws only `file`, and they never reach the content hash
TEST_CASE(scene, scene_scatter_rules) {
    scene::Scene s;
    s.add(scene::kTypeSolid, "floor");
    const u64 before = s.contentHash();
    s.add(scene::kTypeScatter, "trees").fields = {{"rules", "as looks; terrain; slope 0 30; last looks 1.5 models/big tree.glb"}, {"placed", "terrain/a_2_placed.scatter"}};
    const scene::ScatterFields f = scene::readObject<scene::ScatterFields>(s.entities[1]);
    TEST_CHECK(f.rules == "as looks; terrain; slope 0 30; last looks 1.5 models/big tree.glb" && f.placed == "terrain/a_2_placed.scatter" && f.file.empty());
    TEST_CHECK(s.contentHash() == before);
}

// A layer's mix and lean are view only; a scene without them reads as ever
TEST_CASE(scene, scene_scatter_mix) {
    scene::Scene s;
    s.add(scene::kTypeSolid, "floor");
    const u64 before = s.contentHash();
    s.add(scene::kTypeScatter, "grass").fields = {{"model", "models/a.glb"}};
    const scene::ScatterFields old = scene::readObject<scene::ScatterFields>(s.entities[1]);
    TEST_CHECK(old.models.empty() && old.modelWeight == 1.0f && old.align == 0.0f);
    s.entities[1].fields = {{"model", "models/a.glb"}, {"modelWeight", "3"}, {"models", "1 models/big rock.glb|2 models/c.glb"}, {"align", "0.5"}};
    const scene::ScatterFields f = scene::readObject<scene::ScatterFields>(s.entities[1]);
    TEST_CHECK(f.modelWeight == 3.0f && f.models == "1 models/big rock.glb|2 models/c.glb" && f.align == 0.5f);
    TEST_CHECK(s.contentHash() == before);
}

TEST_CASE(scene, scene_sound_rooms) {
    scene::Scene s;
    s.add(scene::kTypeSolid, "floor");
    const u64 before = s.contentHash();
    scene::Entity& hall = s.add(scene::kTypeReverbZone, "hall");
    hall.fields = {{"room", "hall"}, {"wet", "0.5"}};
    scene::Entity& door = s.add(scene::kTypeSoundPortal, "door");
    door.scale = {1.0f, 2.0f, 0.1f};
    TEST_CHECK(scene::readObject<scene::SoundPortalFields>(door).open == 1.0f);
    door.fields = {{"open", "0.25"}};
    TEST_CHECK(s.contentHash() == before);
    const reflect::TypeInfo* type = scene::findType(scene::kTypeSoundPortal, nullptr);
    TEST_CHECK(type && (type->flags & reflect::kObjectArea) && (type->flags & reflect::kObjectCosmetic));
    TEST_CHECK(scene::readObject<scene::ReverbZoneFields>(s.entities[1]).room == "hall" && scene::readObject<scene::ReverbZoneFields>(s.entities[1]).wet == 0.5f);
    TEST_CHECK(scene::readObject<scene::SoundPortalFields>(s.entities[2]).open == 0.25f && !scene::visibleInGame(s.entities[2], nullptr));
}

// Water volumes are areas the simulation reads: not drawn, fields read back, and in the content hash (peers must agree)
TEST_CASE(scene, scene_water) {
    scene::Scene s;
    s.add(scene::kTypeSolid, "floor");
    const u64 before = s.contentHash();
    scene::Entity& pool = s.add(scene::kTypeWater, "pool");
    pool.position = {1.0f, -1.0f, 2.0f};
    pool.scale = {8.0f, 2.0f, 4.0f};
    const u64 added = s.contentHash();
    TEST_CHECK(added != before);
    pool.fields = {{"buoyancy", "2"}, {"linearDrag", "1"}};
    TEST_CHECK(s.contentHash() != added);
    const reflect::TypeInfo* type = scene::findType(scene::kTypeWater, nullptr);
    TEST_CHECK(type && (type->flags & reflect::kObjectArea) && !(type->flags & reflect::kObjectCosmetic));
    const scene::WaterFields f = scene::readObject<scene::WaterFields>(s.entities[1]);
    TEST_CHECK(f.buoyancy == 2.0f && f.linearDrag == 1.0f && f.angularDrag == 0.05f && f.flow.x == 0.0f && f.flow.z == 0.0f);
    pool.fields = {{"flow", "1.5 0 -0.5"}};
    const scene::WaterFields g = scene::readObject<scene::WaterFields>(s.entities[1]);
    TEST_CHECK(g.flow.x == 1.5f && g.flow.z == -0.5f);
    TEST_CHECK(!g.surface); // scenes from before have a model there
    const u64 current = s.contentHash();
    pool.fields.push_back({"surface", "true"}); // the look isn't the peers' business
    TEST_CHECK(s.contentHash() == current && scene::readObject<scene::WaterFields>(s.entities[1]).surface);
    TEST_CHECK(!scene::visibleInGame(s.entities[1], nullptr));
    const scene::Bounds b = scene::areaBounds(s.entities[1]);
    TEST_CHECK(b.min.x == -3.0f && b.max.y == 0.0f && b.max.z == 4.0f);
}

// The lines MkRender keeps in a scene (format 6): read, written in the same order, not in the content hash, dropped from plain copies
TEST_CASE(scene, scene_prefab_link) {
    scene::Scene s;
    scene::Entity& a = s.add(scene::kTypeSolid, "crate");
    a.layer = "Props";
    a.prefab = "40 1 prefabs/crate.prefab";
    a.overrides = {"position", "field:hp"};
    const u32 id = a.id;
    const std::string path = executableDirectory() + "/test_link.scene";
    TEST_CHECK(scene::save(s, path));
    scene::Scene loaded;
    TEST_CHECK(scene::load(loaded, path));
    removeFile(path);
    TEST_CHECK(loaded.entities.size() == 1);
    const scene::Entity& b = loaded.entities[0];
    TEST_CHECK(b.layer == "Props" && b.prefab == "40 1 prefabs/crate.prefab" && b.overrides == std::vector<std::string>({"position", "field:hp"}));
    TEST_CHECK(loaded.nextId > 40); // the instance number stays taken
    scene::Scene plain = loaded;
    plain.entities[0].layer.clear();
    plain.entities[0].prefab.clear();
    plain.entities[0].overrides.clear();
    TEST_CHECK(plain.contentHash() == loaded.contentHash());

    const std::string prefabPath = executableDirectory() + "/test_link.prefab";
    TEST_CHECK(scene::savePrefab(s, {id}, prefabPath));
    scene::Scene prefab;
    TEST_CHECK(scene::loadPrefab(prefab, prefabPath));
    removeFile(prefabPath);
    TEST_CHECK(prefab.entities.size() == 1 && prefab.entities[0].prefab.empty() && prefab.entities[0].overrides.empty() && prefab.entities[0].layer.empty());
    prefab.entities[0].prefab = "7 1 prefabs/inner.prefab"; // a nested one written by MkRender
    const std::vector<u32> placed = scene::placePrefab(s, prefab, {});
    TEST_CHECK(placed.size() == 1 && s.entities.back().prefab.empty());
}

// A scene made of smaller ones, as MkRender writes it: whole objects under a group. The game needs no other file
TEST_CASE(scene, scene_placed_scene) {
    const std::string path = executableDirectory() + "/test_placed.scene";
    TEST_CHECK(writeTextFile(path, "@format scene 6\n"
                                   "\nentity\nid 1\nname West room\nkind group\nprefab 1 4294967295 scenes/room.scene\nposition 10 0 0\nrotation 0 1 0 0\nscale 2 2 2\ncolor FFC8C8C8\nflags 0\nend\n"
                                   "\nentity\nid 2\nname Floor\nkind solid\nparent 1\nprefab 1 1 scenes/room.scene\nposition 1 0 3\nrotation 0 0 0 1\nscale 4 1 4\ncolor FFC8C8C8\nflags 0\nend\n"
                                   "\nentity\nid 3\nname Start\nkind spawn\nparent 1\nprefab 1 2 scenes/room.scene\nposition 0 1 0\nrotation 0 0 0 1\nscale 1 1 1\ncolor FFC8C8C8\nflags 0\nend\n"));
    scene::Scene s;
    TEST_CHECK(scene::load(s, path));
    removeFile(path);
    TEST_CHECK(s.entities.size() == 3 && s.nextId == 4 && s.entities[0].is(scene::kTypeGroup));
    const reflect::TypeInfo* type = scene::findType(scene::kTypeGroup, nullptr);
    TEST_CHECK(type && !scene::visibleInGame(s.entities[0], nullptr) && scene::visibleInGame(s.entities[1], nullptr));
    const scene::Scene flat = scene::flattened(s);
    TEST_CHECK(near(flat.entities[1].position, {8.0f, 0.0f, -6.0f}) && near(flat.entities[1].scale, {8.0f, 2.0f, 8.0f}) && flat.entities[1].parent == 0);
    TEST_CHECK(near(flat.entities[2].position, {10.0f, 2.0f, 0.0f}));
    const u64 before = s.contentHash(); // where the placed scene stands changes the result, where it came from doesn't
    s.entities[0].prefab.clear();
    TEST_CHECK(s.contentHash() == before);
    s.entities[0].position.x = 11.0f;
    TEST_CHECK(s.contentHash() != before);
}

TEST_CASE(scene, scene_prefab) {
    scene::Scene s;
    s.entities.reserve(8);
    s.add(scene::kTypeSolid, "other").position = {50.0f, 0.0f, 0.0f};
    scene::Entity& root = s.add(scene::kTypeSolid, "table");
    root.position = {10.0f, 1.0f, 4.0f};
    root.fields.emplace_back("hp", "3");
    scene::Entity& leg = s.add(scene::kTypeDecoration, "leg");
    leg.parent = root.id;
    leg.position = {0.5f, -0.5f, 0.0f};
    scene::Entity& lamp = s.add(scene::kTypeDecoration, "lamp");
    lamp.position = {12.0f, 2.0f, 4.0f};

    const std::string path = executableDirectory() + "\\test_prefab.prefab";
    TEST_CHECK(scene::savePrefab(s, {root.id, lamp.id}, path));
    scene::Scene prefab;
    TEST_CHECK(scene::loadPrefab(prefab, path));
    removeFile(path);
    // ids from 1, roots relative to the first root's x/z, children kept parent-relative
    TEST_CHECK(prefab.entities.size() == 3 && prefab.entities[0].id == 1 && prefab.entities[1].parent == 1 &&
               prefab.entities[2].parent == 0);
    TEST_CHECK(near(prefab.entities[0].position, {0.0f, 1.0f, 0.0f}) && near(prefab.entities[1].position, {0.5f, -0.5f, 0.0f}) &&
               near(prefab.entities[2].position, {2.0f, 2.0f, 0.0f}));
    TEST_CHECK(prefab.entities[0].fields.size() == 1 && prefab.entities[0].fields[0].second == "3");

    // Placing twice makes independent copies with new ids
    const size_t before = s.entities.size();
    const std::vector<u32> a = scene::placePrefab(s, prefab, {{-5.0f, 0.0f, 0.0f}, {}, {1.0f, 1.0f, 1.0f}});
    const std::vector<u32> b = scene::placePrefab(s, prefab, {{0.0f, 3.0f, 20.0f}, {}, {1.0f, 1.0f, 1.0f}});
    TEST_CHECK(a.size() == 2 && b.size() == 2 && s.entities.size() == before + 6 && a[0] != b[0]);
    const scene::Entity* placed = s.find(b[0]);
    TEST_CHECK(placed && near(placed->position, {0.0f, 4.0f, 20.0f}));
    const scene::Entity& placedLeg = s.entities[before + 4];
    TEST_CHECK(placedLeg.parent == b[0] && near(scene::worldTransform(s, placedLeg).position, {0.5f, 3.5f, 20.0f}));
}

// ---------------------------------------------------------------- Simulation<World> (shadow simulation, rewind)

TEST_CASE(scene, scene_folder_outside_hash) {
    scene::Scene a;
    a.add(scene::kTypeSolid, "Box");
    const u64 before = a.contentHash();
    a.entities[0].folder = "Props/Boxes";
    TEST_CHECK(a.contentHash() == before);
    const std::string path = executableDirectory() + "/test_folder.scene";
    TEST_CHECK(scene::save(a, path));
    scene::Scene b;
    TEST_CHECK(scene::load(b, path));
    TEST_CHECK(b.entities.size() == 1 && b.entities[0].folder == "Props/Boxes");
}

MEALKIT_STRUCT(IceKind) { MEALKIT_FIELD(std::string, surface, {}, "a game's own field of that name, read by its simulation"); };
MEALKIT_STRUCT(PaintKind) { MEALKIT_VIEW_FIELD(std::string, surface, {}, "a view-only one"); };
MEALKIT_STRUCT(PlainKind) { MEALKIT_FIELD(f32, weight, 1.0f, "weight"); };

// The floor material is view only: on any kind, outside the hash (peers may differ), unless the kind itself declares a field of that name
TEST_CASE(scene, scene_surface) {
    scene::TypeList types;
    reflect::TypeInfo ice = reflect::typeOf<IceKind>(), paint = reflect::typeOf<PaintKind>(), plain = reflect::typeOf<PlainKind>();
    ice.name = "ice", paint.name = "paint", plain.name = "plain";
    types = {&ice, &paint, &plain};
    const auto hashes = [&](const char* kind, const scene::TypeList* list) { // without the field, with it, with another value
        scene::Scene s;
        scene::Entity& e = s.add(kind, "floor");
        std::vector<u64> out{s.contentHash(list)};
        e.fields = {{"surface", "wood"}};
        out.push_back(s.contentHash(list));
        e.fields = {{"surface", "dirt"}};
        out.push_back(s.contentHash(list));
        return out;
    };
    for (const char* kind : {scene::kTypeSolid, scene::kTypeTerrain, scene::kTypeTilemap, "paint", "plain"}) {
        const std::vector<u64> h = hashes(kind, &types);
        TEST_CHECK(h[0] == h[1] && h[1] == h[2]);
    }
    for (const auto& h : {hashes("ice", &types), hashes("ice", nullptr)}) // declared, or nobody can tell: as before the field existed
        TEST_CHECK(h[0] != h[1] && h[1] != h[2]);
    TEST_CHECK(hashes(scene::kTypeSolid, nullptr)[0] == hashes(scene::kTypeSolid, nullptr)[1]);

    // Only the field itself: the ones around it still count
    scene::Scene s;
    s.entities.reserve(4);
    scene::Entity& floor = s.add("plain", "floor");
    floor.fields = {{"weight", "2"}};
    const u64 before = s.contentHash(&types);
    floor.fields = {{"surface", "wood"}, {"weight", "2"}};
    TEST_CHECK(s.contentHash(&types) == before);
    floor.fields[0].first = "surfaces";
    TEST_CHECK(s.contentHash(&types) != before);
    floor.fields[0].first = "surface";

    // Scene file round trip, and the kind's own fields are read past it
    const std::string path = executableDirectory() + "/test_surface.scene";
    TEST_CHECK(scene::save(s, path));
    scene::Scene loaded;
    TEST_CHECK(scene::load(loaded, path));
    TEST_CHECK(loaded.entities.size() == 1 && scene::surfaceField(loaded.entities[0]) == "wood" && loaded.contentHash(&types) == before);
    TEST_CHECK(scene::readObject<PlainKind>(loaded.entities[0]).weight == 2.0f && scene::readObject<IceKind>(loaded.entities[0]).surface == "wood");
    TEST_CHECK(log::recentLines().find("unknown field 'surface'") == std::string::npos); // a kind that doesn't declare it says nothing
    TEST_CHECK(scene::isCommonField("surface") && scene::isCommonField("anim") && !scene::isCommonField("weight"));
    TEST_CHECK(scene::surfaceField(scene::Entity{}).empty());
    TEST_CHECK(scene::surfaceField(scene::flattened(loaded).entities[0]) == "wood");
    removeFile(path);

    // A prefab carries it, a child has only its own
    scene::Entity& step = s.add(scene::kTypeSolid, "step");
    step.parent = floor.id;
    const std::string prefabPath = executableDirectory() + "/test_surface.prefab";
    TEST_CHECK(scene::savePrefab(s, {floor.id}, prefabPath));
    scene::Scene prefab;
    TEST_CHECK(scene::loadPrefab(prefab, prefabPath));
    removeFile(prefabPath);
    scene::Scene target;
    const std::vector<u32> placed = scene::placePrefab(target, prefab, {});
    TEST_CHECK(placed.size() == 1 && target.entities.size() == 2 && scene::surfaceField(target.entities[0]) == "wood" &&
               scene::surfaceField(target.entities[1]).empty());
}

// The chosen material is view only, like the floor material
TEST_CASE(scene, scene_material) {
    reflect::TypeInfo plain = reflect::typeOf<PlainKind>();
    plain.name = "plain";
    const scene::TypeList types{&plain};
    scene::Scene s;
    scene::Entity& e = s.add("plain", "crate");
    e.fields = {{"weight", "2"}};
    const u64 before = s.contentHash(&types);
    e.fields.emplace_back("material", "models/props/paint.glb#red");
    TEST_CHECK(s.contentHash(&types) == before && scene::materialField(e) == "models/props/paint.glb#red" && scene::isCommonField("material"));
    TEST_CHECK(scene::readObject<PlainKind>(e).weight == 2.0f);
    TEST_CHECK(log::recentLines().find("unknown field 'material'") == std::string::npos);
    TEST_CHECK(scene::materialField(scene::Entity{}).empty());
}

// What views search every frame: markers and areas only, in world coordinates
TEST_CASE(scene, undrawn_objects) {
    scene::Scene s;
    s.name = "arena";
    s.environment.fogDensity = 0.5f;
    scene::Entity& parent = s.add(scene::kTypeSolid, "Post");
    parent.position = {10, 0, 0};
    const u32 parentId = parent.id;
    scene::Entity& lamp = s.add(scene::kTypePointLight, "Lamp");
    lamp.parent = parentId;
    lamp.position = {0, 2, 0};
    const u32 lampId = lamp.id;
    s.add(scene::kTypeDecoration, "Bush");
    s.add(scene::kTypeProbe, "Probe");
    const scene::Scene areas = scene::undrawnObjects(s, nullptr);
    TEST_CHECK(areas.entities.size() == 2 && areas.name == "arena" && areas.environment.fogDensity == 0.5f);
    TEST_CHECK(areas.entities[0].id == lampId && areas.entities[0].parent == 0);
    TEST_CHECK(areas.entities[0].position.x == 10.0f && areas.entities[0].position.y == 2.0f);
}

MEALKIT_STRUCT(SceneKind) { MEALKIT_FIELD(f32, weight, 1.0f, "weight"); }; // object kind of the source line test

TEST_CASE(scene, scene_source_line) {
    // A loaded object remembers the line of its `entity` line, so readObject's warning can name file and line
    const std::string path = executableDirectory() + "/test_source.scene";
    TEST_CHECK(writeTextFile(path, "# test\n\nentity\nid 1\nname A\nkind solid\nend\n\nentity\nid 2\nname B\nkind testkind\nfield weigth 3\nend\n"));
    scene::Scene loaded;
    TEST_CHECK(scene::load(loaded, path));
    TEST_CHECK(loaded.entities.size() == 2);
    TEST_CHECK(loaded.entities[1].source == path + ":9");
    const SceneKind kind = scene::readObject<SceneKind>(loaded.entities[1]); // logs "<path>:9: object 'B' ... did you mean 'weight'?" once
    TEST_CHECK(kind.weight == 1.0f);
    scene::Scene copy;
    TEST_CHECK(copy.add(scene::kTypeSolid, "C").source.empty()); // created in memory: no source
}

} // namespace
