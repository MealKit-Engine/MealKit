// Tests of code the reference samples have in headers (samples/ is fetched from samples.lock: tools/sample.ps1 sync). Built into mealkit_tests.
// A test is left out while the locked sample doesn't have its header yet.
#include "TestRegistry.h"

#if __has_include("../../samples/coop/view/CameraRay.h")
#include "../../samples/coop/view/CameraRay.h"

#include <cmath>

using namespace mealkit;

// The co-op camera's follow point is just above the ragdoll hero's head. A solid that holds it (a tree's hull over the hero) or the hero's own
// head must not count as a wall at distance 0, which put the camera inside the head
TEST_CASE(physics, coop_camera_ray) {
    physics::PhysicsWorld world;
    world.init(64, 1);
    constexpr u32 kGroup = 1;
    physics::BodyDesc fixed;
    fixed.motion = physics::Motion::Static;
    fixed.position = {0.0f, 2.0f, 0.0f};
    const physics::BodyId crown = world.createBox({1.0f, 1.0f, 1.0f}, fixed); // holds the follow point
    fixed.position = {10.0f, 2.0f, 0.0f};
    const physics::BodyId wall = world.createBox({0.5f, 2.0f, 2.0f}, fixed); // further along the arm: its face is at x 9.5
    physics::BodyDesc part;
    part.group = kGroup;
    part.position = {0.0f, 2.0f, 0.0f};
    const physics::BodyId pelvis = world.createSphere(0.1f, part);
    part.position = {3.0f, 2.0f, 0.0f};
    world.createSphere(0.2f, part); // a limb stretched out along the arm
    world.optimize();

    const Vec3 from{0.0f, 2.0f, 0.0f}, to{20.0f, 2.0f, 0.0f};
    physics::RayHit hit;
    TEST_CHECK(world.castRay(from, to - from, hit, pelvis, kGroup) && hit.body == crown && hit.fraction <= 0.0f);
    f32 fraction = -1.0f;
    TEST_CHECK(coop::cameraRay(world, from, to, pelvis, kGroup, fraction));
    TEST_CHECK(std::fabs(fraction - 9.5f / 20.0f) < 1e-3f); // the wall behind, not the solid around the start nor the hero's limb

    // From outside every solid the nearest one counts, as before
    TEST_CHECK(coop::cameraRay(world, {0.0f, 5.0f, 0.0f}, {0.0f, -5.0f, 0.0f}, pelvis, kGroup, fraction));
    TEST_CHECK(std::fabs(fraction - 0.2f) < 1e-3f);

    // Nothing but the solid around the start: no wall
    world.destroy(wall);
    TEST_CHECK(!coop::cameraRay(world, from, to, pelvis, kGroup, fraction));
}
#endif
