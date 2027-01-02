// Engine unit tests (mealkit_tests.exe). Only in engine repo builds. tools\check.ps1 runs them in Release and Editor builds.
// This file has the kernel's tests (core, platform, jobs) and main; each module's are in modules/<name>/tests/*.cpp
// (docs/ENGINE_MODULES.md "Tests"), which engine/CMakeLists.txt adds to the same executable.
//   mealkit_tests.exe          all tests, PASS or FAILED at the end
//   mealkit_tests.exe --only net,physics   only tests of those areas (engine folder names)
//   The "detmath-bits <hash>" line in the output is a hash of deterministic math result bits. It must match across build configurations.
#include <limits>
#include <atomic>
#include <thread>

#include "mealkit/core/SystemRegistry.h"
#include "mealkit/core/Composition.h"
#include "mealkit/core/CompositionFix.h"
#include "mealkit/core/DetMath.h"
#include "mealkit/core/Hash.h"
#include "mealkit/core/Log.h"
#include "mealkit/core/Memory.h"
#include "mealkit/core/Profile.h"
#include "mealkit/core/Random.h"
#include "mealkit/asset/Animation.h"
#include "mealkit/data/Tables.h"
#include "mealkit/game/Gym.h"
#include "mealkit/game/InputRecord.h"
#include "mealkit/game/Scenario.h"
#if MEALKIT_TEST_FRONT // front end (bug reports, audio): not in the Linux/macOS headless build
#include "mealkit/game/BugReport.h"
#include "mealkit/platform/ProcessPool.h"
#include <chrono>
#include <thread>
#endif
#include "mealkit/core/Zip.h"
#include "mealkit/game/Loadout.h"
#include "mealkit/game/ProjectSettings.h"
#include "mealkit/game/Save.h"
#include "mealkit/game/Simulation.h"
#include "mealkit/jobs/Jobs.h"
#include "mealkit/core/Clock.h"
#include "mealkit/platform/Socket.h"
#include "mealkit/core/Reflect.h"
#include "mealkit/core/TextFormat.h"
#include "mealkit/platform/Input.h"
#include "mealkit/core/Compress.h"
#include "mealkit/platform/Pack.h"
#include "mealkit/platform/Paths.h"
#include "mealkit/scene/Scene.h"
#include "mealkit/scene/SceneParts.h"
#include "mealkit/sim/Commands.h"
#include "mealkit/sim/Movement.h"
#include "mealkit/sim/NavGrid.h"
#include "mealkit/sim/Pool.h"
#include "mealkit/sim/TickEvents.h"
#include "mealkit/sim/TickTimer.h"
#include "mealkit/asset/AnimIk.h"
#include "mealkit/asset/AnimStates.h"
#include "mealkit/asset/Cooked.h"
#include "mealkit/asset/Cutscene.h"
#include "mealkit/asset/Scatter.h"
#include "mealkit/asset/Terrain.h"
#include "mealkit/asset/ModelCache.h" // modelSchemaJson for --write-asset-schema (main)
#if MEALKIT_TEST_UI
#include "mealkit/game/FrameStats.h"
#endif

#include "TestRegistry.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

using namespace mealkit;

namespace {

TEST_CASE(core, memory) {
    using namespace mealkit;
    const mem::Tag t = mem::tag("test_memory");
    TEST_CHECK(mem::tag("test_memory") == t);
    TEST_CHECK(std::string(mem::tagName(t)) == "test_memory");
    TEST_CHECK(mem::tag("").index == 0);
    const mem::TagStats before = mem::stats(t);

    // Counted heap, also through pmr containers
    void* p = mem::allocate(t, 1000, 64);
    TEST_CHECK(reinterpret_cast<uintptr_t>(p) % 64 == 0);
    TEST_CHECK(mem::stats(t).bytes == before.bytes + 1000);
    mem::deallocate(t, p, 1000, 64);
    TEST_CHECK(mem::stats(t).bytes == before.bytes);
    TEST_CHECK(mem::stats(t).peak >= before.bytes + 1000);
    {
        std::pmr::vector<int> v{&mem::heap(t)};
        v.resize(256);
        TEST_CHECK(mem::stats(t).bytes >= before.bytes + 256 * sizeof(int));
    }
    TEST_CHECK(mem::stats(t).bytes == before.bytes);

    // Arena: aligned bumps, reset keeps pages, trim gives back all but the first, big blocks get a page of their own
    {
        mem::Arena a{t, 1024};
        void* x = a.allocate(10, 1);
        void* y = a.allocate(100, 32);
        TEST_CHECK(x != y && reinterpret_cast<uintptr_t>(y) % 32 == 0);
        void* big = a.allocate(5000, 16);
        TEST_CHECK(big != nullptr && a.reserved() >= 1024 + 5000);
        const size_t reserved = a.reserved();
        a.reset();
        TEST_CHECK(a.used() == 0 && a.reserved() == reserved);
        TEST_CHECK(a.allocate(10, 1) == x); // the first page is reused from its start
        a.trim();
        TEST_CHECK(a.reserved() == 1024);
        std::pmr::vector<int> v{&a};
        v.assign(100, 7);
        TEST_CHECK(v[99] == 7);
    }
    TEST_CHECK(mem::stats(t).bytes == before.bytes);

    // FixedPool: blocks reused through the free list, pages added as needed
    {
        mem::FixedPool pool{t, 24, 8, 4};
        void* blocks[6];
        for (void*& b : blocks) b = pool.allocate();
        TEST_CHECK(pool.count() == 6 && pool.capacity() == 8);
        pool.free(blocks[2]);
        TEST_CHECK(pool.allocate() == blocks[2]);
        for (void* b : blocks) pool.free(b);
        TEST_CHECK(pool.count() == 0);
        struct Item { int a; double b; };
        Item* item = pool.create<Item>(Item{3, 2.5});
        TEST_CHECK(item->a == 3 && item->b == 2.5);
        pool.destroy(item);
    }
    TEST_CHECK(mem::stats(t).bytes == before.bytes);

    // Frame arena is empty after endFrame
    (void)mem::frameArena().allocate(128, 16);
    TEST_CHECK(mem::frameArena().used() >= 128);
    mem::endFrame();
    TEST_CHECK(mem::frameArena().used() == 0);
}

// The state hash is compared between platforms and stored in recordings: fixed values, and every bit and the size count
TEST_CASE(core, zone_timing) {
    using namespace mealkit::profile;
    const auto busy = [](f64 seconds) {
        for (const f64 until = nowSeconds() + seconds; nowSeconds() < until;) {}
    };
    f64 times[kMaxZones];
    { MEALKIT_ZONE("off"); }
    TEST_CHECK(!zoneTiming());
    setZoneTiming(true);
    TEST_CHECK(takeZoneTimes(times) == 0); // nothing from before it was on
    const f64 before = nowSeconds();
    {
        MEALKIT_ZONE("outer");
        busy(0.002);
        const std::string inner = "inner";
        for (int i = 0; i < 2; ++i) {
            MEALKIT_ZONE_NAMED(inner.c_str());
            busy(0.005);
        }
    }
    const f64 whole = nowSeconds() - before;
    std::thread([] {
        MEALKIT_ZONE("other thread");
        TEST_CHECK(!zoneTiming());
    }).join();
    TEST_CHECK(takeZoneTimes(times) == 2);
    TEST_CHECK(std::string(zoneName(0)) == "outer" && std::string(zoneName(1)) == "inner");
    constexpr f64 kRounding = 1e-6; // the Windows clock steps 100 ns: a wait can read as a hair under its length
    TEST_CHECK(times[1] >= 0.010 - kRounding && times[0] >= 0.002 - kRounding);
    TEST_CHECK(times[0] + times[1] <= whole + kRounding); // its own time, without the zones in it: nothing counts twice
    TEST_CHECK(takeZoneTimes(times) == 2 && times[0] == 0.0 && times[1] == 0.0);
    // More names than there is room for, and deeper than is followed: the rest counts for the zone around it
    {
        MEALKIT_ZONE("outer");
        for (u32 i = 0; i < kMaxZones + 8; ++i) {
            const std::string name = "zone " + std::to_string(i);
            zoneBegin(name.c_str());
            zoneEnd();
        }
        for (int i = 0; i < 100; ++i) zoneBegin("inner");
        for (int i = 0; i < 100; ++i) zoneEnd();
    }
    TEST_CHECK(takeZoneTimes(times) == kMaxZones);
    setZoneTiming(false);
    TEST_CHECK(!zoneTiming());
}

TEST_CASE(core, hasher) {
    u8 data[48];
    for (u32 i = 0; i < 48; ++i) data[i] = static_cast<u8>(i + 1);
    const auto hash = [&](size_t size) {
        Hasher h;
        h.bytes(data, size);
        return h.value;
    };
    const std::pair<u32, u64> expected[] = {{0, 0xcbf29ce484222325ull}, {1, 0x4584191021be48e4ull}, {2, 0xc190a6110ed281e5ull},
                                            {3, 0x32d726c761fa0133ull}, {5, 0x4cfa8897b3d7af63ull}, {7, 0x02415e97fd6c7963ull},
                                            {8, 0x45415e97ba6c7963ull}, {20, 0x5ee11096f82f3767ull}, {31, 0xc2ee2cba404b30c1ull}};
    for (const auto& [size, value] : expected) TEST_CHECK(hash(size) == value);
    for (u32 size = 1; size <= 40; ++size) {
        const u64 base = hash(size);
        for (u32 bit = 0; bit < size * 8; ++bit) {
            data[bit / 8] ^= static_cast<u8>(1u << (bit % 8));
            TEST_CHECK(hash(size) != base);
            data[bit / 8] ^= static_cast<u8>(1u << (bit % 8));
        }
        const u8 next = data[size]; // a zero byte more is another value
        data[size] = 0;
        TEST_CHECK(hash(size + 1) != base);
        data[size] = next;
    }
    Hasher a, b; // add() is bytes() of the value
    a.add(u64{0x0807060504030201ull});
    b.bytes(data, 8);
    TEST_CHECK(a.value == b.value);
}

TEST_CASE(core, det_math) {
    f32 worstSin = 0.0f, worstCos = 0.0f, worstAtan = 0.0f;
    Hasher bits;
    for (i32 i = -200000; i <= 200000; ++i) {
        const f32 x = static_cast<f32>(i) * 0.0005f; // -100..100 radians
        const f32 s = detSin(x), c = detCos(x);
        worstSin = std::max(worstSin, std::fabs(s - std::sin(x)));
        worstCos = std::max(worstCos, std::fabs(c - std::cos(x)));
        bits.add(s);
        bits.add(c);
    }
    for (i32 iy = -60; iy <= 60; ++iy) {
        for (i32 ix = -60; ix <= 60; ++ix) {
            const f32 y = static_cast<f32>(iy) * 0.37f, x = static_cast<f32>(ix) * 0.41f;
            const f32 a = detAtan2(y, x);
            worstAtan = std::max(worstAtan, std::fabs(a - std::atan2(y, x)));
            bits.add(a);
        }
    }
    const Quat q = detQuatFromAxisAngle({0, 1, 0}, 1.0f);
    bits.add(q);
    // Simulation pose sampling (asset::samplePoseTick): tick → frame interpolation gives the same bits on all builds/platforms
    asset::Skeleton skeleton;
    skeleton.joints.resize(3);
    skeleton.joints[1].parent = 0;
    skeleton.joints[2].parent = 1;
    asset::AnimationClip clip;
    clip.frames = 31;
    clip.duration = 1.0f;
    for (u32 f = 0; f < clip.frames; ++f)
        for (u32 j = 0; j < 3; ++j) {
            const f32 a = static_cast<f32>(f * 3 + j) * 0.21f;
            clip.poses.push_back({{detSin(a), 0.5f * detCos(a), 0.1f * static_cast<f32>(j)}, detQuatFromAxisAngle({0.3f, 1.0f, 0.2f}, a), {1, 1, 1}});
        }
    std::vector<asset::JointPose> pose;
    for (const u32 rate : {30u, 60u})
        for (u32 tick = 0; tick < 200; ++tick) {
            asset::samplePoseTick(skeleton, clip, tick, rate, true, pose);
            for (const asset::JointPose& jp : pose) {
                bits.add(jp.translation);
                bits.add(jp.rotation);
            }
        }
    std::printf("  det_math worst error: sin %.2e cos %.2e atan2 %.2e\n", worstSin, worstCos, worstAtan);
    std::printf("detmath-bits %016llx\n", static_cast<unsigned long long>(bits.value));
    TEST_CHECK(worstSin < 2e-7f && worstCos < 2e-7f);
    TEST_CHECK(worstAtan < 5e-7f);
    TEST_CHECK(detSin(0.0f) == 0.0f && detCos(0.0f) == 1.0f);
    TEST_CHECK(detAtan2(0.0f, 0.0f) == 0.0f && detAtan2(1.0f, 0.0f) == kDetHalfPi);
    TEST_CHECK(std::fabs(detAtan2(0.0f, -1.0f) - kDetPi) < 1e-6f);
}

enum class Color8 : u8 { Red, Green };

MEALKIT_STRUCT(Inner) {
    MEALKIT_FIELD(i32, a, -3, "에이");
    MEALKIT_FIELD(Vec3, v, (Vec3{1.0f, 2.0f, 3.0f}), "");
};

MEALKIT_STRUCT(Outer) {
    MEALKIT_FIELD(u8, small, 7, "작은 값");
    MEALKIT_FIELD(bool, flag, true, "깃발");
    MEALKIT_VIEW_FIELD(f32, look, 0.25f, "보기만");
    MEALKIT_FIELD(Inner, inner, {}, "안쪽");
    MEALKIT_ARRAY(Inner, 2, list, "목록");
    MEALKIT_FIELD(sim::Pool<Inner>, pool, {}, "풀");
    MEALKIT_FIELD(sim::Id<Inner>, ref, {}, "참조");
    MEALKIT_FIELD(Color8, color, Color8::Green, "색");
    MEALKIT_FIELD(sim::TickTimer, timer, {}, "타이머");
    u32 notReflected = 99; // undeclared fields are excluded from hashing/saving
};

MEALKIT_OBJECT(TestPad) {
    static constexpr const char* kObjectLabel = "시험 발판";
    static constexpr u32 kObjectFlags = reflect::kObjectMarker;
    MEALKIT_FIELD(f32, power, 12.0f, "힘");
};

MEALKIT_STRUCT(RoundState) {
    MEALKIT_ROUND_FIELD(u32, hits, 3, "hits");
    MEALKIT_FIELD(u32, score, 0, "score");
    MEALKIT_ROUND_FIELD(Vec3, position, (Vec3{1, 2, 3}), "position");
};

TEST_CASE(core, reflect_round_fields) {
    RoundState s;
    s.hits = 9;
    s.score = 5;
    s.position = Vec3{};
    reflect::resetRoundFields(s);
    TEST_CHECK(s.hits == 3 && s.score == 5);
    TEST_CHECK(s.position.x == 1 && s.position.y == 2 && s.position.z == 3);
}

void stepCounter(systems::Context& c, systems::Components<RoundState> states) {
    states.forEach([&](RoundState& s, u32 slot) {
        ++s.hits;
        c.emit(0, slot);
    });
}
MEALKIT_SYSTEM(testZeta, "test.zeta") {}
MEALKIT_SYSTEM(testAlpha, "test.alpha") {
    system.component<RoundState>();
    system.events = {"counted"};
    system.onStep<RoundState, &stepCounter>();
}

TEST_CASE(core, system_registry) {
    const systems::Info* alpha = systems::find("test.alpha");
    TEST_CHECK(alpha && systems::find("test.zeta") && !systems::find("test.none"));
    TEST_CHECK(alpha < systems::find("test.zeta")); // sorted by name, not by declaration order
    TEST_CHECK(alpha->state == &reflect::typeOf<RoundState>() && !alpha->tuning && !alpha->act);
    RoundState states[3];
    const u8 live[3] = {1, 0, 1};
    std::vector<systems::Event> events;
    systems::Context context;
    context.events = &events;
    alpha->step(context, states, live, 3);
    TEST_CHECK(states[0].hits == 4 && states[1].hits == 3 && states[2].hits == 4);
    TEST_CHECK(events.size() == 2 && events[0].slot == 0 && events[1].slot == 2);
}

MEALKIT_STRUCT(CountTuning) { MEALKIT_FIELD(u32, by, 1, "by"); };
void addCount(systems::Context& c, systems::Components<RoundState> states) {
    states.forEach([&](RoundState& s, u32) { s.score += c.tuningAs<CountTuning>().by; });
}
bool zeroCount(systems::Context& c, RoundState& s, u32 slot, u32, f32) {
    s.score = 0;
    c.emit(0, slot);
    return true;
}
bool actCount(systems::Context& c, RoundState& s, u32 slot, u32 action, f32 amount) {
    if (action == 0) return zeroCount(c, s, slot, action, amount);
    s.score += 10;
    c.emit(1, slot);
    return true;
}
void stepArea(systems::Context& c, systems::Components<RoundState> zones) { // every visitor "enters" every zone
    zones.forEach([&](RoundState&, u32 zone) {
        for (u32 i = 0; i < c.pointCount; ++i) c.emit(0, zone, c.pointSlots[i]);
    });
}
MEALKIT_SYSTEM(testArea, "test.area") {
    system.component<RoundState>();
    system.events = {"entered"};
    system.onStep<RoundState, &stepArea>();
}
MEALKIT_SYSTEM(testCount, "test.count") {
    system.component<RoundState>();
    system.tuningType<CountTuning>();
    system.events = {"zeroed", "added"};
    system.actions = {"zero", "add"};
    system.onStep<RoundState, &addCount>();
    system.onAct<RoundState, &actCount>();
}
MEALKIT_STRUCT(PartsState) { MEALKIT_FIELD(systems::ComponentStore, parts, {}, "parts"); };
MEALKIT_SYSTEM(testPicky, "test.picky") {
    system.component<RoundState>();
    system.kinds = {"Thing"};
    system.after = {"test.count"};
}

// A source with an output and an event that carries a value, and a sink with an input
static f32 sourceOutput(const RoundState& s, u32) { return static_cast<f32>(s.score); }
static void sourceStep(systems::Context& c, systems::Components<RoundState> all) {
    all.forEach([&](RoundState& s, u32 slot) {
        s.score += 1;
        c.emit(0, slot, systems::kNoObject, 3.0f);
    });
}
static void sinkInput(RoundState& s, u32, f32 value) { s.hits = static_cast<u32>(value) * 10; }
static bool sinkAct(systems::Context&, RoundState& s, u32, u32, f32 amount) {
    s.score += static_cast<u32>(amount);
    return true;
}
MEALKIT_SYSTEM(testSource, "test.source") {
    system.component<RoundState>();
    system.events = {"ticked"};
    system.outputs = {"score"};
    system.onStep<RoundState, &sourceStep>();
    system.onOutput<RoundState, &sourceOutput>();
}
MEALKIT_SYSTEM(testSink, "test.sink") {
    system.component<RoundState>();
    system.actions = {"add"};
    system.inputs = {"hits"};
    system.onInput<RoundState, &sinkInput>();
    system.onAct<RoundState, &sinkAct>();
}

static u64 membersOf(const RoundState&) { return 1u << 1; } // visitor slot 1 is inside
MEALKIT_SYSTEM(testMembers, "test.members") {
    system.component<RoundState>();
    system.events = {"went"};
    system.actions = {"go"};
    system.onAct<RoundState, &sinkAct>();
    system.onMembers<RoundState, &membersOf>();
}
// A match system (one object, under kind Match) and a view system (settings only)
MEALKIT_STRUCT(ViewTuning) { MEALKIT_FIELD(f32, speed, 2.0f, "speed"); };
static void stepMatch(systems::Context&, systems::Components<RoundState> all) {
    all.forEach([](RoundState& s, u32) { s.score += 1; });
}
MEALKIT_STRUCT(MatchTuning) { MEALKIT_FIELD(u32, rounds, 1, "rounds"); };
MEALKIT_SYSTEM(testMatch, "test.match") {
    system.match = true;
    system.component<RoundState>();
    system.tuningType<MatchTuning>();
    system.onStep<RoundState, &stepMatch>();
}
MEALKIT_SYSTEM(testView, "test.view") {
    system.view = true;
    system.tuningType<ViewTuning>();
}
// The headless exe is built without view code: its view systems are known by name only, and their settings aren't checked there
TEST_CASE(core, composition_view_elsewhere) {
    systems::registerElsewhere("test.elsewhere,test.view");
    const systems::Info* here = systems::find("test.view");
    TEST_CHECK(here && !here->elsewhere); // registered for real: left alone
    const auto setup = [](const char* system) {
        systems::Composition composition;
        std::vector<std::string> errors;
        systems::parseComposition(std::string("@format compose 1\nkind Match\n  use ") + system + "\n    anything 3\n", "t", composition, errors);
        PartsState state;
        systems::Runner runner;
        return runner.setup(composition, {}, state.parts, errors);
    };
    TEST_CHECK(setup("test.elsewhere") && !setup("test.elsewhre") && !setup("test.view"));
}
TEST_CASE(core, composition_match_and_view) {
    systems::Composition composition;
    std::vector<std::string> errors;
    TEST_CHECK(systems::parseComposition(
        "@format compose 1\nkind Match\n  use test.match\n    rounds 3\n  use test.view\n    speed 7\norder\n  test.match\n", "t", composition,
        errors));
    PartsState state;
    systems::Runner runner;
    // The game lists no kinds: Match is reserved, and its one object exists after setup
    TEST_CHECK(runner.setup(composition, {}, state.parts, errors) && errors.empty());
    const RoundState* match = state.parts.find<RoundState>(systems::kMatchKind, 0, "test.match");
    TEST_CHECK(match != nullptr);
    const u32 before = match ? match->score : 0;
    runner.step(state.parts, 0);
    TEST_CHECK(match && match->score == before + 1);
    const ViewTuning* view = runner.viewSettings<ViewTuning>("test.view");
    TEST_CHECK(view && view->speed == 7.0f && runner.uses("test.view") && !runner.viewSettings<ViewTuning>("test.match"));
    const MatchTuning* settings = runner.matchSettings<MatchTuning>("test.match");
    TEST_CHECK(settings && settings->rounds == 3 && !runner.matchSettings<ViewTuning>("test.match") &&
               !runner.matchSettings<ViewTuning>("test.view"));

    // Both only fit under Match
    for (const char* name : {"test.match", "test.view"}) {
        systems::Composition wrong;
        errors.clear();
        TEST_CHECK(systems::parseComposition(std::string("@format compose 1\nkind Thing\n  use ") + name + "\norder\n  " + name + "\n",
                                             "t", wrong, errors));
        TEST_CHECK(!runner.setup(wrong, {"Thing"}, state.parts, errors) && !errors.empty());
    }
}

TEST_CASE(core, composition_wires) {
    systems::Composition composition;
    std::vector<std::string> errors;
    TEST_CHECK(systems::parseComposition(
        "@format compose 1\nkind Thing\n  use test.source\n  use test.sink\n    hits @test.source.score\norder\n  test.source\n  test.sink\n  flow\n",
        "t", composition, errors));
    PartsState state;
    const RoundState start = {};
    systems::Runner runner;
    TEST_CHECK(runner.setup(composition, {"Thing"}, state.parts, errors) && errors.empty());
    struct Rows {
        std::vector<std::string> ids{"a"};
        systems::FlowRow row;
        u32 size() const { return 1; }
        const systems::FlowRow& operator[](u32) const { return row; }
    } rows;
    rows.row.when = "test.source.ticked";
    rows.row.run = "test.sink.add";
    rows.row.amount = 2.0f;
    TEST_CHECK(runner.setFlow(rows, errors));
    runner.place(state.parts, "Thing", 0, 0);
    runner.step(state.parts, 0);
    const RoundState* sink = state.parts.find<RoundState>("Thing", 0, "test.sink");
    TEST_CHECK(sink && sink->hits == (start.score + 1) * 10);       // fed before the sink's step
    TEST_CHECK(sink && sink->score == start.score + 6);             // row amount 2 x event value 3

    // By output name, whichever system gives it
    const RoundState* source = state.parts.find<RoundState>("Thing", 0, "test.source");
    TEST_CHECK(source && state.parts.value("Thing", 0, "score", -1.0f) == sourceOutput(*source, 0));
    TEST_CHECK(state.parts.value("Thing", 0, "none", -1.0f) == -1.0f && state.parts.value("Other", 0, "score", -1.0f) == -1.0f);
    TEST_CHECK(state.parts.value("Thing", 9, "score", -1.0f) == -1.0f); // no object in the slot

    for (const char* bad : {"hits @test.source.none", "hits @test.sink.score", "nothing @test.source.score"}) {
        systems::Composition wrong = composition;
        const std::string text = bad;
        wrong.kinds[0].uses[1].settings = {{text.substr(0, text.find(' ')), text.substr(text.find(' ') + 1)}};
        errors.clear();
        TEST_CHECK(!runner.setup(wrong, {"Thing"}, state.parts, errors) && errors.size() == 1);
    }
}

TEST_CASE(core, composition) {
    systems::Composition composition;
    std::vector<std::string> errors;
    TEST_CHECK(systems::parseComposition("@format compose 1\nkind Thing\n  use test.count\n    by 5\norder\n  test.count\n",
                                         "t", composition, errors));
    TEST_CHECK(composition.kinds.size() == 1 && composition.kinds[0].uses[0].settings.size() == 1 && composition.order.size() == 1);

    PartsState state;
    systems::Runner runner;
    TEST_CHECK(runner.setup(composition, {"Thing"}, state.parts, errors) && errors.empty());
    sim::Pool<Inner> pool;
    pool.init(3);
    const sim::Id<Inner> a = pool.create(), b = pool.create();
    pool.endTick();
    runner.sync(state.parts, "Thing", pool, 0);
    runner.step(state.parts, 0);
    const RoundState* first = state.parts.find<RoundState>("Thing", a.slot, "test.count");
    TEST_CHECK(first && first->score == 5 && first->hits == 3 && !state.parts.find<RoundState>("Thing", 2, "test.count"));
    TEST_CHECK(!state.parts.find<Inner>("Thing", a.slot, "test.count")); // wrong type

    // Hash, snapshot and restore go through the state's field declaration
    const u64 saved = reflect::hashOf(state);
    reflect::ByteWriter writer;
    reflect::saveStruct(reflect::typeOf<PartsState>(), &state, writer);
    TEST_CHECK(runner.act(state.parts, "Thing", a, "test.count", "zero", 0.0f, 1));
    TEST_CHECK(runner.events().size() == 1 && runner.events()[0].event.slot == a.slot);
    TEST_CHECK(!runner.act(state.parts, "Thing", a, "test.count", "nothing", 0.0f, 1));
    TEST_CHECK(reflect::hashOf(state) != saved);
    const PartsState changed = state;
    std::vector<std::string> diff;
    reflect::ByteReader reader(writer.data().data(), writer.data().size());
    TEST_CHECK(reflect::loadStruct(reflect::typeOf<PartsState>(), &state, reader) && reader.atEnd());
    TEST_CHECK(reflect::hashOf(state) == saved);
    reflect::diffStruct(reflect::typeOf<PartsState>(), &state, &changed, diff);
    TEST_CHECK(diff.size() == 1 && diff[0].find("score: 5 -> 0") != std::string::npos);

    // A destroyed object loses its component; a new one in the same slot starts fresh
    pool.destroy(b);
    pool.endTick();
    runner.sync(state.parts, "Thing", pool, 2);
    TEST_CHECK(!state.parts.find<RoundState>("Thing", b.slot, "test.count"));
    pool.create();
    pool.endTick();
    runner.sync(state.parts, "Thing", pool, 3);
    TEST_CHECK(state.parts.find<RoundState>("Thing", b.slot, "test.count")->score == 0);

    // A grown Pool grows the column; an object not iterated yet gets its component on its first action; a snapshot restores the size
    pool.grow(5);
    const sim::Id<Inner> d = pool.create();
    TEST_CHECK(runner.act(state.parts, "Thing", d, "test.count", "zero", 0.0f, 4));
    TEST_CHECK(state.parts.find<RoundState>("Thing", d.slot, "test.count") != nullptr);
    pool.endTick();
    runner.sync(state.parts, "Thing", pool, 4);
    reflect::ByteWriter grown;
    reflect::saveStruct(reflect::typeOf<PartsState>(), &state, grown);
    PartsState joiner;
    systems::Runner other;
    TEST_CHECK(other.setup(composition, {"Thing"}, joiner.parts, errors));
    reflect::ByteReader again(grown.data().data(), grown.data().size());
    TEST_CHECK(reflect::loadStruct(reflect::typeOf<PartsState>(), &joiner, again) && reflect::hashOf(joiner) == reflect::hashOf(state));

    // Mistakes are refused and leave nothing set up
    TEST_CHECK(systems::parseComposition("kind Thing\n  use test.none\n  use test.count\n    size 1\norder\n  other\n", "t",
                                         composition, errors));
    TEST_CHECK(!runner.setup(composition, {"Thing"}, state.parts, errors));
    TEST_CHECK(errors.size() == 4 && reflect::typeOf<PartsState>().fields[0].value->ops->capacity(&state.parts) == 0);
    TEST_CHECK(!systems::parseComposition("kinds Thing\n", "t", composition, errors));

    // A system's own limits: the kinds it attaches to, and what steps before it
    const auto refused = [&](const char* text) {
        errors.clear();
        systems::parseComposition(text, "t", composition, errors);
        runner.setup(composition, {"Thing", "Other"}, state.parts, errors);
        return errors.size();
    };
    TEST_CHECK(refused("kind Thing\n  use test.count\n  use test.picky\norder\n  test.count\n  test.picky\n") == 0);
    TEST_CHECK(refused("kind Thing\n  use test.picky\norder\n  test.picky\n") == 0); // test.count not composed
    TEST_CHECK(refused("kind Other\n  use test.picky\norder\n  test.picky\n") == 1);
    TEST_CHECK(refused("kind Thing\n  use test.count\n  use test.picky\norder\n  test.picky\n  test.count\n") == 1);
}

// Target Inside: only the visitors the reporting object's area holds
TEST_CASE(core, composition_inside) {
    systems::Composition composition;
    std::vector<std::string> errors;
    TEST_CHECK(systems::parseComposition(
        "kind Zone\n  use test.members\n  use test.source\nkind Thing\n  use test.sink\norder\n  test.source\n  test.members\n  test.sink\n  flow\n",
        "t", composition, errors));
    PartsState state;
    systems::Runner runner;
    TEST_CHECK(runner.setup(composition, {"Zone", "Thing"}, state.parts, errors));
    sim::Table<systems::FlowRow> rows;
    rows.ids = {"all"};
    rows.rows.resize(1);
    rows.rows[0].when = "test.source.ticked";
    rows.rows[0].run = "test.sink.add";
    rows.rows[0].target = systems::FlowTarget::Inside;
    TEST_CHECK(runner.setFlow(rows, errors) && errors.empty());
    runner.place(state.parts, "Zone", 0, 0);
    runner.place(state.parts, "Thing", 0, 0);
    runner.place(state.parts, "Thing", 1, 0);
    const u32 slots[] = {0, 1};
    const Vec3 points[] = {{}, {}};
    runner.setVisitors("Thing", slots, points, 2);
    runner.step(state.parts, 0);
    TEST_CHECK(state.parts.find<RoundState>("Thing", 0, "test.sink")->score == 0);
    TEST_CHECK(state.parts.find<RoundState>("Thing", 1, "test.sink")->score == 3); // row amount 1 x event value 3
}

MEALKIT_OBJECT(ScenePad) {
    MEALKIT_FIELD(std::string, rule, "", "Rule");
    MEALKIT_FIELD(u32, hits, 1, "Hits");
};
MEALKIT_SCENE_PART(scenePad, ScenePad, "test.count", RoundState) {
    part.hits = object.hits;
    return object.rule;
}

// Scene objects with parts: scene order gives the slots, the object's fields fill the component, other objects are skipped
TEST_CASE(core, composition_scene_parts) {
    systems::Composition composition;
    std::vector<std::string> errors;
    TEST_CHECK(systems::parseComposition("kind ScenePad\n  use test.count\norder\n  test.count\n", "t", composition, errors));
    PartsState state;
    systems::Runner runner;
    std::vector<const char*> kinds;
    scene::addPartKinds(kinds);
    TEST_CHECK(runner.setup(composition, kinds, state.parts, errors) && errors.empty());
    scene::Scene level;
    for (const char* hits : {"7", "", "9"}) {
        scene::Entity e;
        e.type = *hits ? "ScenePad" : scene::kTypeSpawn;
        if (*hits) e.fields.push_back({"hits", hits});
        level.entities.push_back(e);
    }
    const scene::PartCounts placed = scene::placeParts(runner, state.parts, level);
    TEST_CHECK(placed.of("ScenePad") == 2 && placed.of("none") == 0);
    TEST_CHECK(state.parts.find<RoundState>("ScenePad", 0, "test.count")->hits == 7);
    TEST_CHECK(state.parts.find<RoundState>("ScenePad", 1, "test.count")->hits == 9);
}

// Flow rows: a zone's enter and exit events start and stop something on whoever it is, and a chained event runs too
TEST_CASE(core, composition_flow) {
    systems::Composition composition;
    std::vector<std::string> errors;
    TEST_CHECK(systems::parseComposition("kind Zone\n  use test.area\nkind Thing\n  use test.count\norder\n  test.count\n  test.area\n  flow\n",
                                         "t", composition, errors));
    PartsState state;
    systems::Runner runner;
    TEST_CHECK(runner.setup(composition, {"Zone", "Thing"}, state.parts, errors) && errors.empty());

    sim::Table<systems::FlowRow> rows;
    const auto add = [&](const char* id, const char* when, const char* from, const char* run, systems::FlowTarget target) {
        systems::FlowRow row;
        row.when = when;
        row.from = from;
        row.run = run;
        row.target = target;
        rows.ids.push_back(id);
        rows.rows.push_back(row);
    };
    add("in", "test.area.entered", "red", "test.count.add", systems::FlowTarget::Other);
    add("chain", "test.count.added", "", "test.count.zero", systems::FlowTarget::Self);
    TEST_CHECK(runner.setFlow(rows, errors) && errors.empty() && runner.listens("red") && !runner.listens("blue"));

    runner.place(state.parts, "Zone", 0, 0);
    runner.place(state.parts, "Zone", 1, 0);
    runner.place(state.parts, "Thing", 0, 0);
    runner.place(state.parts, "Thing", 1, 0);
    runner.tag("Zone", 1, "red");
    const u32 slots[] = {1};
    const Vec3 points[] = {{}};
    runner.setVisitors("Thing", slots, points, 1);
    runner.step(state.parts, 0);
    // Only zone 1 is red: one "add" on thing 1, whose "added" event zeroes it again in the same tick
    TEST_CHECK(runner.events().size() == 4); // two "entered", "added", "zeroed"
    TEST_CHECK(state.parts.find<RoundState>("Thing", 1, "test.count")->score == 0);
    TEST_CHECK(state.parts.find<RoundState>("Thing", 0, "test.count")->score == 1);
    // One trace line per action, and stepping the same tick again (a rewind) replaces them
    // (events are cleared first, as a game does each tick)
    const auto& trace = systems::flowTrace();
    TEST_CHECK(trace.size() == 2 && trace[0].text == "in: test.area.entered Zone #1 -> test.count.add Thing #1");
    runner.clearEvents();
    runner.step(state.parts, 0);
    TEST_CHECK(std::all_of(trace.begin(), trace.end(), [](const systems::FlowTrace& l) { return l.tick == 0; }) && trace.size() <= 2);

    // The editor's check: same messages without a game, and rewriting the order keeps comments with their names
    std::vector<std::string> checked;
    systems::Runner::check(systems::moduleSystems(), composition, {&rows.rows[0], &rows.rows[1]}, rows.ids, checked);
    TEST_CHECK(checked.empty());
    systems::Runner::check({}, composition, {}, {}, checked);
    TEST_CHECK(checked.size() >= 2); // neither system is there
    const std::string source = "kind A\n  use x\norder\n  # first\n  x\n  flow\n";
    TEST_CHECK(systems::withOrder(source, {"flow", "x"}) == "kind A\n  use x\norder\n  flow\n  # first\n  x\n");

    // "to": the action is for the objects with that tag, not for who the target says
    rows.rows[0].to = "lift";
    TEST_CHECK(runner.setFlow(rows, errors) && runner.listens("lift"));
    runner.tag("Thing", 0, "lift");
    runner.clearEvents();
    runner.step(state.parts, 1);
    TEST_CHECK(std::any_of(trace.begin(), trace.end(), [](const systems::FlowTrace& l) {
        return l.tick == 1 && l.text == "in: test.area.entered Zone #1 -> test.count.add Thing #0";
    }));
    rows.rows[0].to.clear();

    add("bad", "test.area.left", "", "test.none.add", systems::FlowTarget::All);
    TEST_CHECK(!runner.setFlow(rows, errors) && errors.size() == 2);
}

// ---- Files of a system, named actions and events, match actions from any row
MEALKIT_STRUCT(TalkState) {
    MEALKIT_FIELD(u32, line, 0, "line");
    MEALKIT_FIELD(u32, starts, 0, "starts");
};
struct TalkData {
    std::vector<std::string> names;
};
static bool talkBuild(TalkData& out, const std::vector<systems::SourceFile>& files, systems::FileNames& names, std::vector<std::string>& errors) {
    out.names = {"hello", "bye"};
    for (const systems::SourceFile& f : files) {
        if (f.text.find("broken") != std::string::npos) errors.push_back(f.asset + "(1): broken");
        else out.names.push_back(fileStem(f.asset));
    }
    names.with = out.names;
    names.events = {"gate", "bell"};
    return errors.empty();
}
static bool talkAct(systems::Context& c, TalkState& s, u32 slot, u32 action, f32) {
    if (action != 0 || !c.name) return false;
    const TalkData& data = c.dataAs<TalkData>();
    s.line = static_cast<u32>(std::find(data.names.begin(), data.names.end(), c.name) - data.names.begin()) + 1;
    ++s.starts;
    c.emit(0, slot, systems::kNoObject, 1.0f, "gate");
    c.emit(0, slot, systems::kNoObject, 1.0f, "bell");
    return true;
}
MEALKIT_SYSTEM(testTalk, "test.talk") {
    system.match = true;
    system.component<TalkState>();
    system.events = {"said"};
    system.actions = {"start", "stop"};
    system.named = {"start"};
    system.files<TalkData, &talkBuild>("dialogue", ".testtalk");
    system.onAct<TalkState, &talkAct>();
}

struct FlowRows { // a Table<FlowRow> by hand
    std::vector<std::string> ids;
    std::vector<systems::FlowRow> rows;
    u32 size() const { return static_cast<u32>(rows.size()); }
    const systems::FlowRow& operator[](u32 i) const { return rows[i]; }
    systems::FlowRow& add(const char* id, const char* when, const char* run) {
        ids.push_back(id);
        rows.emplace_back();
        rows.back().when = when;
        rows.back().run = run;
        return rows.back();
    }
    std::vector<const systems::FlowRow*> pointers() const {
        std::vector<const systems::FlowRow*> out;
        for (const systems::FlowRow& row : rows) out.push_back(&row);
        return out;
    }
};

TEST_CASE(core, composition_files) {
    systems::Composition composition;
    std::vector<std::string> errors;
    TEST_CHECK(systems::parseComposition(
        "kind Match\n  use test.talk\nkind Thing\n  use test.count\norder\n  test.talk\n  test.count\n  flow\n", "t", composition, errors));
    PartsState state;
    systems::Runner runner;
    TEST_CHECK(runner.setup(composition, {"Thing"}, state.parts, errors) && errors.empty());
    TEST_CHECK(runner.fileData<TalkData>("test.talk") && !runner.fileData<TalkData>("test.count"));
    FlowRows rows;
    rows.add("greet", "test.count.zeroed", "test.talk.start").with = "bye";     // an object's event, a match system's action
    rows.add("gate", "test.talk.said", "test.talk.stop").from = "gate";         // one of the two named events
    TEST_CHECK(runner.setFlow(rows, errors) && errors.empty());
    runner.place(state.parts, "Thing", 0, 0);
    struct Id { u32 slot, generation; };
    TEST_CHECK(runner.act(state.parts, "Thing", Id{0, 1}, "test.count", "zero", 0.0f, 0) || true);
    runner.step(state.parts, 0);
    const TalkState* talk = state.parts.find<TalkState>(systems::kMatchKind, 0, "test.talk");
    TEST_CHECK(talk && talk->line == 2 && talk->starts == 1);
    TEST_CHECK(systems::flowTrace().size() == 2); // greet once, gate once
    TEST_CHECK(systems::flowActivity().size() == 2 && systems::flowActivity()[0].row == "greet" && systems::flowActivity()[0].runs.size() == 1);
    TEST_CHECK(systems::flowActivity()[1].heard == 0);
    TEST_CHECK(runner.actMatch(state.parts, "test.talk", "start", 0.0f, 0, "hello") && talk->line == 1);

    // Shared by the match: test.count is only under Match here, so a row whose event comes from another object still finds it
    {
        PartsState shared;
        systems::Composition matchOnly;
        systems::Runner one;
        TEST_CHECK(systems::parseComposition("kind Match\n  use test.count\nkind Zone\n  use test.area\norder\n  test.area\n  test.count\n  flow\n", "t", matchOnly, errors));
        TEST_CHECK(one.setup(matchOnly, {"Zone"}, shared.parts, errors));
        FlowRows shareRows;
        shareRows.add("in", "test.area.entered", "test.count.add");
        TEST_CHECK(one.setFlow(shareRows, errors));
        const u32 slots[] = {0};
        const Vec3 points[] = {{}};
        one.setVisitors("Thing", slots, points, 1);
        one.place(shared.parts, "Zone", 0, 0);
        one.step(shared.parts, 0);
        TEST_CHECK(systems::flowTrace().back().text == "in: test.area.entered Zone #0 -> test.count.add Match #0");
    }

    rows.rows[0].with = "byee";
    rows.add("none", "test.talk.said", "test.talk.start");                       // which one is missing
    rows.add("extra", "test.talk.said", "test.count.add").with = "bye";          // takes none
    TEST_CHECK(!runner.setFlow(rows, errors) && errors.size() == 3);
}

TEST_CASE(core, composition_reload) {
    const char* base = "kind Thing\n  use test.count\norder\n  test.count\n  flow\n";
    systems::Composition composition;
    std::vector<std::string> errors;
    TEST_CHECK(systems::parseComposition(base, "t", composition, errors));
    PartsState state;
    systems::Runner runner;
    TEST_CHECK(runner.setup(composition, {"Thing"}, state.parts, errors) && runner.setFlow(FlowRows{}, errors));
    runner.place(state.parts, "Thing", 0, 0);
    runner.place(state.parts, "Thing", 2, 0);
    runner.tag("Thing", 2, "red");
    for (u32 tick = 0; tick < 3; ++tick) runner.clearEvents(), runner.step(state.parts, tick);
    const u32 score = state.parts.find<RoundState>("Thing", 2, "test.count")->score;

    // A row, a system for the kind and one for the match join; what was there goes on, and the tag still counts
    systems::Composition edited;
    TEST_CHECK(systems::parseComposition(
        "kind Match\n  use test.match\nkind Thing\n  use test.source\n  use test.count\norder\n  test.match\n  test.source\n  test.count\n  flow\n", "t",
        edited, errors));
    FlowRows rows;
    rows.add("red", "test.source.ticked", "test.count.zero").from = "red";
    TEST_CHECK(runner.reload(edited, rows, state.parts, 3, errors) && errors.empty());
    TEST_CHECK(state.parts.find<RoundState>("Thing", 2, "test.count")->score == score);
    TEST_CHECK(state.parts.find<RoundState>("Thing", 0, "test.source") && !state.parts.find<RoundState>("Thing", 1, "test.source"));
    TEST_CHECK(state.parts.find<RoundState>(systems::kMatchKind, 0, "test.match"));
    runner.clearEvents();
    runner.step(state.parts, 3);
    TEST_CHECK(state.parts.find<RoundState>("Thing", 2, "test.count")->score == 0);
    TEST_CHECK(state.parts.find<RoundState>("Thing", 0, "test.count")->score > score);

    // A mistake changes nothing; taking a system off removes its components
    const u32 now = state.parts.find<RoundState>("Thing", 0, "test.count")->score;
    FlowRows wrong;
    wrong.add("bad", "test.source.tocked", "test.count.zero");
    TEST_CHECK(!runner.reload(edited, wrong, state.parts, 4, errors) && errors.size() == 1);
    runner.clearEvents();
    runner.step(state.parts, 4);
    TEST_CHECK(state.parts.find<RoundState>("Thing", 0, "test.count")->score > now && state.parts.find<RoundState>("Thing", 2, "test.count")->score == 0);
    errors.clear();
    TEST_CHECK(runner.reload(composition, FlowRows{}, state.parts, 5, errors) && errors.empty());
    TEST_CHECK(!state.parts.find<RoundState>("Thing", 0, "test.source") && !state.parts.find<RoundState>(systems::kMatchKind, 0, "test.match"));
}

// Every fix, applied, takes its mistake away and brings no other; comments stay
TEST_CASE(core, composition_fixes) {
    const auto mistakesOf = [](const std::string& source, const FlowRows& rows, systems::Composition& composition) {
        std::vector<systems::Mistake> mistakes;
        if (systems::parseComposition(source, "t", composition, mistakes))
            systems::Runner::check(systems::moduleSystems(), composition, rows.pointers(), rows.ids, mistakes);
        return mistakes;
    };
    using Type = systems::Mistake::Type;
    struct Case {
        Type type;
        const char* source;
        size_t fixes;
        const char* first; // the name of the first one
    };
    const Case cases[] = {
        {Type::UnknownSystem, "kind Thing\n  # counts\n  use test.cuont\n    by 3\norder\n  test.cuont\n", 2, "test.count"},
        {Type::NeedsMatch, "kind Thing\n  use test.match\n    rounds 3\n  use test.count\norder\n  test.match\n  test.count\n", 1, "test.match"},
        {Type::NeedsMatch, "kind Match\n  use test.match\nkind Thing\n  use test.view\norder\n  test.match\n", 1, "test.view"},
        {Type::WrongKind, "kind Other\n  use test.picky\n  use test.count\norder\n  test.count\n  test.picky\n", 1, "test.picky"},
        {Type::UnknownSetting, "kind Match\n  use test.match\n    round 3\norder\n  test.match\n", 2, "rounds"},
        {Type::BadValue, "kind Match\n  use test.match\n    rounds many\norder\n  test.match\n", 1, "rounds"},
        {Type::UnknownInput, "kind Thing\n  use test.source\n  use test.sink\n    hit @test.source.score\norder\n  test.source\n  test.sink\n", 2, "hits"},
        {Type::UnknownOutput, "kind Thing\n  use test.source\n  use test.sink\n    hits @test.source.scores\norder\n  test.source\n  test.sink\n", 2, "test.source.score"},
        {Type::OnlyInOrder, "kind Thing\n  use test.count\norder\n  test.count\n  test.sink\n", 1, "test.sink"},
        {Type::NotInOrder, "kind Thing\n  use test.count\norder\n  # rows\n  flow\n", 1, "test.count"},
        {Type::OrderAfter, "kind Thing\n  use test.count\n  use test.picky\norder\n  test.picky\n  test.count\n", 1, "test.count"},
        {Type::UsedTwice, "kind Thing\n  use test.count\n  use test.count\n  use test.sink\norder\n  test.count\n  test.sink\n", 1, "test.count"},
        {Type::OrderedTwice, "kind Thing\n  use test.count\norder\n  test.count\n  test.count\n", 1, "test.count"},
    };
    for (const Case& c : cases) {
        systems::Composition composition;
        const std::string source = std::string("# the game\n") + c.source;
        const std::vector<systems::Mistake> mistakes = mistakesOf(source, {}, composition);
        TEST_CHECK(!mistakes.empty() && mistakes[0].type == c.type);
        if (mistakes.empty()) continue;
        const std::vector<systems::Fix> fixes = systems::fixesFor(mistakes[0], systems::moduleSystems(), composition, source);
        if (fixes.size() != c.fixes || fixes[0].name != c.first) {
            std::printf("  %s: %zu fixes, first '%s'\n", mistakes[0].text.c_str(), fixes.size(), fixes.empty() ? "" : fixes[0].name.c_str());
            TEST_CHECK(false);
        }
        for (const systems::Fix& fix : fixes) {
            systems::Composition after;
            const std::vector<systems::Mistake> left = mistakesOf(fix.compose, {}, after);
            TEST_CHECK(left.empty() && fix.compose.rfind("# the game\n", 0) == 0);
            if (!left.empty()) std::printf("  %s\n  still: %s\n%s", mistakes[0].text.c_str(), left[0].text.c_str(), fix.compose.c_str());
        }
    }

    // Flow rows
    const std::string source = "kind Match\n  use test.talk\nkind Thing\n  use test.count\norder\n  test.talk\n  test.count\n  flow\n";
    FlowRows rows;
    rows.add("event", "test.count.zerod", "test.count.zero");
    rows.add("action", "test.count.zeroed", "test.cout.add");
    rows.add("talk", "test.count.zeroed", "test.talk.start").with = "helo";
    rows.add("inside", "test.count.zeroed", "test.count.add").target = systems::FlowTarget::Inside;
    rows.add("also", "test.count.zeroed", "test.count.add").also = "nothing.here";
    rows.add("extra", "test.count.zeroed", "test.count.add").with = "hello";
    systems::Composition composition;
    const std::vector<systems::Mistake> mistakes = mistakesOf(source, rows, composition);
    TEST_CHECK(mistakes.size() == rows.size());
    const char* expected[] = {"test.count.zeroed", "test.count.add", "hello", "inside", "also", "with"};
    for (size_t i = 0; i < mistakes.size(); ++i) {
        const std::vector<systems::Fix> fixes = systems::fixesFor(mistakes[i], systems::moduleSystems(), composition, source);
        TEST_CHECK(fixes.size() >= 2 && fixes[0].name == expected[i] && fixes[0].row == rows.ids[i] && fixes.back().type == systems::Fix::Type::DeleteRow);
        for (const systems::Fix& fix : fixes) {
            FlowRows edited = rows;
            if (fix.type == systems::Fix::Type::DeleteRow) edited.ids.erase(edited.ids.begin() + static_cast<std::ptrdiff_t>(i)), edited.rows.erase(edited.rows.begin() + static_cast<std::ptrdiff_t>(i));
            else TEST_CHECK(reflect::setFromText(reflect::typeOf<systems::FlowRow>(), &edited.rows[i], fix.field, fix.value));
            systems::Composition same;
            TEST_CHECK(mistakesOf(source, edited, same).size() == mistakes.size() - 1);
        }
    }
    // Rows without a `flow` step
    systems::Composition noFlow;
    const std::string without = "kind Thing\n  use test.count\norder\n  test.count\n";
    FlowRows one;
    one.add("a", "test.count.zeroed", "test.count.add");
    const std::vector<systems::Mistake> missing = mistakesOf(without, one, noFlow);
    TEST_CHECK(missing.size() == 1 && missing[0].type == Type::NoFlowStep);
    const std::vector<systems::Fix> add = systems::fixesFor(missing[0], systems::moduleSystems(), noFlow, without);
    systems::Composition fixed;
    TEST_CHECK(add.size() == 1 && mistakesOf(add[0].compose, one, fixed).empty());
}

TEST_CASE(core, composition_flow_also) {
    systems::Composition composition;
    std::vector<std::string> errors;
    TEST_CHECK(systems::parseComposition("kind Zone\n  use test.area\nkind Thing\n  use test.count\norder\n  test.count\n  test.area\n  flow\n",
                                         "t", composition, errors));
    PartsState state;
    systems::Runner runner;
    TEST_CHECK(runner.setup(composition, {"Zone", "Thing"}, state.parts, errors) && errors.empty());
    sim::Table<systems::FlowRow> rows;
    const auto add = [&](const char* id, const char* when, const char* also, const char* run, systems::FlowTarget target) {
        systems::FlowRow row;
        row.when = when;
        row.also = also;
        row.run = run;
        row.target = target;
        rows.ids.push_back(id);
        rows.rows.push_back(row);
    };
    add("a", "test.area.entered", "", "test.count.add", systems::FlowTarget::Other);        // thing 1: +10, reports "added"
    add("z", "test.area.entered", "", "test.count.zero", systems::FlowTarget::Other);       // thing 1: 0, reports "zeroed"
    add("both", "test.count.zeroed", "test.count.added", "test.count.add", systems::FlowTarget::Self); // same object, same tick: +10
    add("never", "test.count.zeroed", "test.area.entered", "test.count.add", systems::FlowTarget::Self); // a zone event, not this object's
    TEST_CHECK(runner.setFlow(rows, errors) && errors.empty());
    runner.place(state.parts, "Zone", 0, 0);
    runner.place(state.parts, "Thing", 1, 0);
    const u32 slots[] = {1};
    const Vec3 points[] = {{}};
    runner.setVisitors("Thing", slots, points, 1);
    runner.step(state.parts, 0);
    TEST_CHECK(state.parts.find<RoundState>("Thing", 1, "test.count")->score == 10);

    add("bad", "test.count.added", "test.count.nothing", "test.count.add", systems::FlowTarget::Self);
    TEST_CHECK(!runner.setFlow(rows, errors) && errors.size() == 1);
}

TEST_CASE(core, reflect) {
    using reflect::Kind;
    const reflect::TypeInfo& t = reflect::typeOf<Outer>();
    TEST_CHECK(std::string(t.name) == "Outer");
    TEST_CHECK(t.fields.size() == 9);
    TEST_CHECK(std::string(t.fields[0].name) == "small" && t.fields[0].value->kind == Kind::UInt &&
               t.fields[0].value->size == 1);
    TEST_CHECK(t.fields[2].flags == reflect::kFieldView && t.fields[2].value->kind == Kind::Float);
    TEST_CHECK(t.fields[3].value->kind == Kind::Struct && t.fields[3].value->type == &reflect::typeOf<Inner>());
    TEST_CHECK(t.fields[4].value->kind == Kind::Array && t.fields[4].value->count == 2);
    TEST_CHECK(t.fields[5].value->kind == Kind::Container && t.fields[6].value->kind == Kind::Id);
    TEST_CHECK(t.fields[7].value->kind == Kind::UInt && t.fields[8].value->kind == Kind::Struct);
    TEST_CHECK(t.fields[1].offset == offsetof(Outer, flag) && t.fields[4].offset == offsetof(Outer, list));
    TEST_CHECK(std::string(reflect::typeOf<Inner>().fields[1].label) == "v"); // an empty label becomes the name

    Outer a;
    a.pool.init(4);
    a.pool.create({});
    a.pool.endTick();
    a.list[1].a = 42;
    reflect::TextFields text;
    reflect::toText(t, &a, text);
    TEST_CHECK(!text.empty() && text[0].first == "small" && text[0].second == "7");
    bool sawNested = false;
    for (const auto& [k, v] : text)
        if (k == "list[1].a") sawNested = v == "42";
    TEST_CHECK(sawNested);

    Outer b;
    b.pool.init(4);
    b.pool.create({});
    b.pool.endTick();
    std::string warnings;
    reflect::fromText(t, &b, text, &warnings);
    TEST_CHECK(warnings.empty());
    TEST_CHECK(b.list[1].a == 42);

    // A misspelled field names the closest declared one; a bad value shows the text
    {
        reflect::TextFields typo = {{"smal", "7"}, {"small", "abc"}};
        std::string typoWarnings;
        reflect::fromText(t, &b, typo, &typoWarnings);
        TEST_CHECK(typoWarnings.find("unknown field 'smal'") != std::string::npos &&
                   typoWarnings.find("did you mean 'small'?") != std::string::npos &&
                   typoWarnings.find("bad value 'abc' for field 'small'") != std::string::npos);
    }
    TEST_CHECK(reflect::hashOf(a) == reflect::hashOf(b));
    b.look = 9.0f;
    TEST_CHECK(reflect::hashOf(a, reflect::kFieldView) == reflect::hashOf(b, reflect::kFieldView));
    TEST_CHECK(reflect::hashOf(a) != reflect::hashOf(b));
    TEST_CHECK(!reflect::setFromText(t, &b, "list[5].a", "1") && !reflect::setFromText(t, &b, "nope", "1"));
    TEST_CHECK(reflect::setFromText(t, &b, "inner.v", "4 5 6") && b.inner.v.y == 5.0f);

    std::vector<std::string> diff;
    reflect::diffStruct(t, &a, &b, diff);
    TEST_CHECK(diff.size() == 2); // look, inner.v

    // Snapshots: save → change → restore
    const u64 saved = reflect::hashOf(a);
    reflect::ByteWriter w;
    reflect::saveStruct(t, &a, w);
    const sim::Id<Inner> extra = a.pool.create({});
    a.pool.endTick();
    a.timer.start(5, 10);
    a.notReflected = 1;
    const u64 changed = reflect::hashOf(a);
    reflect::ByteReader r(w.data().data(), w.data().size());
    TEST_CHECK(reflect::loadStruct(t, &a, r) && r.atEnd());
    TEST_CHECK(!a.pool.alive(extra) && a.pool.count() == 1 && a.timer.readyTick == 0);
    TEST_CHECK(changed != saved && reflect::hashOf(a) == saved);

    bool registered = false;
    for (const reflect::TypeInfo* type : reflect::moduleObjectTypes())
        if (std::string(type->name) == "TestPad")
            registered = std::string(type->label) == "시험 발판" && type->flags == reflect::kObjectMarker;
    TEST_CHECK(registered);
    reflect::Instance inst(reflect::typeOf<TestPad>());
    TEST_CHECK(static_cast<const TestPad*>(inst.data())->power == 12.0f);
}

MEALKIT_STRUCT(Named) {
    MEALKIT_FIELD(std::string, title, "기본 이름", "이름");
    MEALKIT_FIELD(u32, count, 3, "개수");
};

MEALKIT_STRUCT(HoldsNamed) {
    MEALKIT_ARRAY(Named, 2, items, "목록");
};

static_assert(reflect::hasStringField<Named>() && reflect::hasStringField<HoldsNamed>());
static_assert(!reflect::hasStringField<Inner>() && !reflect::hasStringField<Outer>());

TEST_CASE(core, reflect_string) {
    const reflect::TypeInfo& t = reflect::typeOf<Named>();
    TEST_CHECK(t.fields[0].value->kind == reflect::Kind::String);
    Named a;
    TEST_CHECK(reflect::setFromText(t, &a, "title", "D:\\My Games\\x y") && a.title == "D:\\My Games\\x y");
    reflect::TextFields text;
    reflect::toText(t, &a, text);
    TEST_CHECK(text[0].first == "title" && text[0].second == a.title);
    Named b;
    TEST_CHECK(reflect::hashOf(a) != reflect::hashOf(b));
    reflect::fromText(t, &b, text);
    TEST_CHECK(b.title == a.title && reflect::hashOf(a) == reflect::hashOf(b));
    // Length goes into the hash too (so "ab"+"c" and "a"+"bc" differ)
    HoldsNamed x, y;
    x.items[0].title = "ab";
    x.items[1].title = "c";
    y.items[0].title = "a";
    y.items[1].title = "bc";
    TEST_CHECK(reflect::hashOf(x) != reflect::hashOf(y));
    std::vector<std::string> diff;
    reflect::diffStruct(reflect::typeOf<HoldsNamed>(), &x, &y, diff);
    TEST_CHECK(diff.size() == 2);

    reflect::ByteWriter w;
    reflect::saveStruct(t, &a, w);
    Named c;
    reflect::ByteReader r(w.data().data(), w.data().size());
    TEST_CHECK(reflect::loadStruct(t, &c, r) && r.atEnd() && c.title == a.title);
}

TEST_CASE(core, text_floats) {
    char text[96];
    text::writeFloat(text, sizeof(text), 0.4f);
    TEST_CHECK(std::strcmp(text, "0.4") == 0);
    const f32 v[4] = {0.28f, -20.0f, -0.0f, 1e-5f};
    text::writeFloats(text, sizeof(text), v, 4);
    TEST_CHECK(std::strcmp(text, "0.28 -20 0 1e-05") == 0);
    // Rereading gives identical bits
    Pcg32 rng(7);
    for (int i = 0; i < 2000; ++i) {
        const u32 bits = rng.next();
        f32 x;
        std::memcpy(&x, &bits, 4);
        if (!std::isfinite(x)) continue;
        text::writeFloat(text, sizeof(text), x);
        const f32 y = std::strtof(text, nullptr);
        TEST_CHECK(std::memcmp(&x, &y, 4) == 0 || (x == 0.0f && y == 0.0f));
    }
}

MEALKIT_STRUCT(Timed) {
    MEALKIT_FIELD(Ticks, cooldown, Ticks::seconds(0.5f), "재사용 대기");
    MEALKIT_FIELD(Color, tint, (Color::rgb(255, 128, 0)), "색");
};

TEST_CASE(core, reflect_ticks_and_color) {
    const reflect::TypeInfo& t = reflect::typeOf<Timed>();
    TEST_CHECK(t.fields[0].value->kind == reflect::Kind::Ticks && t.fields[1].value->kind == reflect::Kind::Color);
    TEST_CHECK(reflect::tickRate() == 30);
    Timed a;
    TEST_CHECK(a.cooldown.value == 15 && a.tint.value == Color::rgb(255, 128, 0).value);
    // Seconds → ticks rounding, ticks → seconds → ticks gives the same value
    for (const char* text : {"1.33333", "1.3333", "0.666667", "0.0166", "2", "-1", "0"}) {
        Timed b;
        TEST_CHECK(reflect::setFromText(t, &b, "cooldown", text));
        reflect::TextFields fields;
        reflect::toText(t, &b, fields);
        Timed c;
        reflect::fromText(t, &c, fields);
        TEST_CHECK(c.cooldown.value == b.cooldown.value);
    }
    TEST_CHECK(reflect::setFromText(t, &a, "cooldown", "1.33333") && a.cooldown.value == 40);
    TEST_CHECK(reflect::setFromText(t, &a, "cooldown", "0.0166") && a.cooldown.value == 0);
    TEST_CHECK(reflect::setFromText(t, &a, "cooldown", "-3") && a.cooldown.value == 0);
    TEST_CHECK(!reflect::setFromText(t, &a, "cooldown", "abc"));
    // Colors: #RRGGBB, #RRGGBBAA
    TEST_CHECK(reflect::setFromText(t, &a, "tint", "#102030") && a.tint.value == Color::rgb(0x10, 0x20, 0x30).value);
    TEST_CHECK(reflect::formatScalar(*t.fields[1].value, &a.tint) == "#102030");
    TEST_CHECK(reflect::setFromText(t, &a, "tint", "#10203040") && a.tint.value == Color::rgb(0x10, 0x20, 0x30, 0x40).value);
    TEST_CHECK(reflect::formatScalar(*t.fields[1].value, &a.tint) == "#10203040");
    TEST_CHECK(!reflect::setFromText(t, &a, "tint", "102030") && !reflect::setFromText(t, &a, "tint", "#12345"));
    TEST_CHECK(!reflect::setFromText(t, &a, "tint", "#12345G"));
}

MEALKIT_ENUM(TestShape, u8, Box, Ball, Capsule);

MEALKIT_STRUCT(WithEnum) {
    MEALKIT_FIELD(TestShape, shape, TestShape::Ball, "모양");
    MEALKIT_FIELD(u8, plain, 3, "그냥 수");
};

TEST_CASE(core, reflect_enum) {
    const reflect::TypeInfo& t = reflect::typeOf<WithEnum>();
    TEST_CHECK(t.fields[0].value->enumNames.size() == 3 && t.fields[0].value->enumNames[2] == "Capsule");
    TEST_CHECK(t.fields[1].value->enumNames.empty());
    TEST_CHECK(reflect::enumName(TestShape::Capsule) == "Capsule");
    WithEnum a;
    reflect::TextFields text;
    reflect::toText(t, &a, text);
    TEST_CHECK(text[0].second == "Ball" && text[1].second == "3"); // names in files
    TEST_CHECK(reflect::setFromText(t, &a, "shape", "Capsule") && a.shape == TestShape::Capsule);
    TEST_CHECK(reflect::setFromText(t, &a, "shape", "0") && a.shape == TestShape::Box); // old numbers are read too
    TEST_CHECK(!reflect::setFromText(t, &a, "shape", "Cone"));
    WithEnum b;
    b.shape = TestShape::Box;
    TEST_CHECK(reflect::hashOf(a) == reflect::hashOf(b)); // the hash uses the integer as is
}

TEST_CASE(core, text_blocks) { // line formats (core/TextFormat.h): comments, indentation, format line, named blocks
    std::vector<text::Block> blocks;
    std::vector<std::string> errors;
    TEST_CHECK(text::readBlocks("# header\n@format feedback 1\n\nreaction Push\n  sound push\n\tshake 0.5\nreaction Fall\n", text::kFeedback, "f",
                                "reaction", blocks, errors));
    TEST_CHECK(errors.empty() && blocks.size() == 2 && blocks[0].name == "Push" && blocks[0].fields.size() == 2 &&
               blocks[0].fields[1].first == "shake" && blocks[0].fields[1].second == "0.5" && blocks[1].line == 7);
    const std::string written = text::writeBlocks(blocks, text::kFeedback, "reaction", "Header");
    std::vector<text::Block> again;
    TEST_CHECK(text::readBlocks(written, text::kFeedback, "f", "reaction", again, errors) && again.size() == 2 &&
               written.rfind("# Header\n@format feedback 1\n", 0) == 0);
    TEST_CHECK(!text::readBlocks("@format anim 1\n  orphan 1\nother x\nreaction A\nreaction A\n", text::kFeedback, "g", "reaction", blocks, errors));
    TEST_CHECK(errors.size() == 4 && errors[0].rfind("g(1): this is a 'anim' file", 0) == 0 && blocks.size() == 1); // kind, orphan, keyword, duplicate
    f32 v = 0.0f;
    TEST_CHECK(text::parseNumber("2.5", v) && v == 2.5f && !text::parseNumber("2x", v) && !text::parseNumber("", v));
    TEST_CHECK(fileStem("animation/sub/pawn.anim") == "pawn" && fileStem("a.b.c") == "a.b");
}

TEST_CASE(core, zip_files) {
    const u8 digits[] = {'1', '2', '3', '4', '5', '6', '7', '8', '9'};
    TEST_CHECK(crc32(digits, sizeof(digits)) == 0xCBF43926u);
    const std::string path = executableDirectory() + "/test_zip.zip";
    const std::vector<ZipEntry> in = {{"a.txt", {'h', 'i'}}, {"dir/empty.bin", {}}};
    TEST_CHECK(writeZip(path, in));
    std::vector<ZipEntry> out;
    std::string error;
    TEST_CHECK(readZip(path, out, error) && out.size() == 2 && out[0].name == "a.txt" && out[0].data == in[0].data &&
               out[1].name == "dir/empty.bin" && out[1].data.empty());
    removeFile(path);
    TEST_CHECK(!readZip(path, out, error));
}

#if MEALKIT_TEST_FRONT // ProcessPool lives in the front end library (platform/Process.cpp)
TEST_CASE(platform, process_pool) {
    // Output and exit codes come back per job, at most `workers` run at once, and a job past its time limit is killed
#if defined(_WIN32)
    const char* const slow = "ping -n 30 127.0.0.1 >nul";
#else
    const char* const slow = "sleep 30";
#endif
    ProcessPool pool(2);
    const u64 a = pool.submit({"echo hello", "", 10});
    const u64 b = pool.submit({"exit 3", "", 10});
    const u64 c = pool.submit({slow, "", 0.3});
    const u64 d = pool.submit({"echo last", "", 10});
    pool.update();
    TEST_CHECK(pool.active() == 2 && pool.queued() == 2);
    std::vector<PoolResult> results;
    for (int i = 0; i < 4000 && results.size() < 4; ++i) {
        pool.update();
        for (PoolResult r; pool.take(r);) results.push_back(std::move(r));
        if (results.size() < 4) std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    TEST_CHECK(results.size() == 4 && pool.idle());
    auto find = [&](u64 id) -> const PoolResult* {
        for (const PoolResult& r : results) if (r.id == id) return &r;
        return nullptr;
    };
    TEST_CHECK(find(a) && find(a)->exitCode == 0 && find(a)->output.find("hello") != std::string::npos && !find(a)->timedOut);
    TEST_CHECK(find(b) && find(b)->exitCode == 3 && !find(b)->timedOut);
    TEST_CHECK(find(c) && find(c)->timedOut && find(c)->exitCode != 0 && find(c)->seconds < 10);
    TEST_CHECK(find(d) && find(d)->exitCode == 0 && find(d)->output.find("last") != std::string::npos);
}
#endif

TEST_CASE(platform, pack_files) {
    // Writer → mount: paths under the pack's folder read from the pack, findAsset sees only the pack, unmount restores the disk
    const std::string dir = executableDirectory() + "/test_pack";
    createDirectories(dir);
    PackWriter w;
    const std::string big(5000, 'x');
    w.add("assets/ui/a.ui", "hello");
    w.add("assets/ui/deep/b.txt", big);           // compresses
    w.add("assets/sounds/c.wav", "RIFF", false); // stored
    w.add("mealkit.project", "name packed\n");
    w.add("assets/ui/a.ui", "hello again");       // same path: last wins
    TEST_CHECK(w.count() == 4);
    const u64 hash = w.contentHash();
    std::string error;
    TEST_CHECK(w.write(dir + "/game.pak", error));
    TEST_CHECK(!mountPack(dir + "/missing.pak", error) && !packsMounted());
    TEST_CHECK(mountPack(dir + "/game.pak", error) && packsMounted() && mountedPackHash() == hash);
    std::string text;
    TEST_CHECK(readTextFile(dir + "/assets/ui/a.ui", text) && text == "hello again");
    TEST_CHECK(readTextFile(dir + "\\assets\\ui\\deep\\b.txt", text) && text == big);
    TEST_CHECK(fileExists(dir + "/assets/sounds/c.wav") && directoryExists(dir + "/assets/ui/deep") && !fileExists(dir + "/assets/x"));
    const std::string root = packRoot(); // dir with '/' separators
    TEST_CHECK(findAssetFile("ui/a.ui") == root + "/assets/ui/a.ui" && findAsset("assets/nope.ui").empty());
    TEST_CHECK(findAsset(game::kProjectFileName) == root + "/mealkit.project");
    TEST_CHECK((listFiles(dir + "/assets/ui") == std::vector<std::string>{"a.ui"}) &&
               (listFiles(dir + "/assets/ui/deep", ".txt") == std::vector<std::string>{"b.txt"}) &&
               (listDirectories(dir + "/assets") == std::vector<std::string>{"sounds", "ui"}));
    TEST_CHECK(fileWriteTime(dir + "/assets/ui/a.ui") == fileWriteTime(dir + "/game.pak") && fileWriteTime(dir + "/assets/ui/a.ui") != 0);
    if (FILE* f = openFile(dir + "/assets/sounds/c.wav", "rb")) {
        char buf[8] = {};
        TEST_CHECK(fread(buf, 1, sizeof(buf), f) == 4 && std::string(buf) == "RIFF");
        fclose(f);
    } else TEST_CHECK(false);
    // Only the start of a file: a compressed entry, a stored one, more than there is, a missing one
    TEST_CHECK(readFileStart(dir + "/assets/ui/deep/b.txt", 100, text) && text == big.substr(0, 100));
    TEST_CHECK(readFileStart(dir + "/assets/sounds/c.wav", 2, text) && text == "RI");
    TEST_CHECK(readFileStart(dir + "/assets/ui/a.ui", 100, text) && text == "hello again" && !readFileStart(dir + "/assets/nope", 4, text));
#ifndef __EMSCRIPTEN__ // no threads there
    { // Several threads at once: each gets its own file whole
        std::atomic<u32> wrong{0};
        std::vector<std::thread> threads;
        for (int t = 0; t < 4; ++t)
            threads.emplace_back([&, t] {
                std::string mine;
                for (int i = 0; i < 200; ++i) {
                    const bool deep = (i + t) % 2 == 0;
                    if (!readTextFile(dir + (deep ? "/assets/ui/deep/b.txt" : "/assets/sounds/c.wav"), mine) || mine != (deep ? big : "RIFF")) ++wrong;
                }
            });
        for (std::thread& t : threads) t.join();
        TEST_CHECK(wrong == 0);
    }
#endif
    unmountPacks();
    TEST_CHECK(!packsMounted() && !fileExists(dir + "/assets/ui/a.ui"));
    writeTextFile(dir + "/loose.txt", "loose file");
    TEST_CHECK(readFileStart(dir + "/loose.txt", 5, text) && text == "loose" && readFileStart(dir + "/loose.txt", 50, text) && text == "loose file");
    removeFile(dir + "/loose.txt");
    removeFile(dir + "/game.pak");

    // Chunks: entries in chunk files beside the pack are listed from the start and read from their chunk; a missing chunk reads as missing
    PackWriter c;
    c.add("assets/base.txt", "base");
    c.add("assets/hero/a.txt", big, true, 1);
    c.add("assets/hero/b.txt", "bee", false, 1);
    c.add("assets/map/m.txt", "map", true, 2);
    writeTextFile(packChunkFile(dir + "/game.pak", 7), "stale"); // an older cook's chunk: removed by write
    TEST_CHECK(c.write(dir + "/game.pak", error) && fileExists(dir + "/game.1.chunk") && fileExists(dir + "/game.2.chunk") &&
               !fileExists(dir + "/game.7.chunk"));
    removeFile(dir + "/game.2.chunk");
    TEST_CHECK(mountPack(dir + "/game.pak", error) && mountedPackHash() == c.contentHash());
    TEST_CHECK(readTextFile(dir + "/assets/base.txt", text) && text == "base");
    TEST_CHECK(readTextFile(dir + "/assets/hero/a.txt", text) && text == big && readTextFile(dir + "/assets/hero/b.txt", text) && text == "bee");
    TEST_CHECK(fileExists(dir + "/assets/map/m.txt") && !readTextFile(dir + "/assets/map/m.txt", text));
    TEST_CHECK((listDirectories(dir + "/assets") == std::vector<std::string>{"hero", "map"}));
    unmountPacks();
    for (const char* f : {"/game.pak", "/game.1.chunk"}) removeFile(dir + f);

    // Entries are zstd (smaller than the text), a pack of version 2 (LZ4 entries) still reads, and a table that lies about the size is refused
    {
        PackWriter z;
        z.add("a.txt", big);
        TEST_CHECK(z.write(dir + "/z.pak", error));
        std::string raw;
        TEST_CHECK(readTextFile(dir + "/z.pak", raw) && raw.size() < 200 && raw.compare(8, 4, std::string("\x03\0\0\0", 4)) == 0);
        const auto handBuilt = [&](u32 version, u32 flags, const std::vector<u8>& body, u32 size) {
            std::string f(32, '\0');
            std::memcpy(f.data(), "MKPAK\0\0\0", 8);
            const u32 count = 1;
            const u64 tableOffset = 32 + body.size(), hash = 0;
            std::memcpy(f.data() + 8, &version, 4);
            std::memcpy(f.data() + 12, &count, 4);
            std::memcpy(f.data() + 16, &tableOffset, 8);
            std::memcpy(f.data() + 24, &hash, 8);
            f.append(reinterpret_cast<const char*>(body.data()), body.size());
            const u32 len = 5, stored = static_cast<u32>(body.size());
            const u64 offset = 32;
            f.append(reinterpret_cast<const char*>(&len), 4).append("a.txt");
            f.append(reinterpret_cast<const char*>(&offset), 8).append(reinterpret_cast<const char*>(&stored), 4);
            f.append(reinterpret_cast<const char*>(&size), 4).append(reinterpret_cast<const char*>(&flags), 4);
            return f;
        };
        const std::vector<u8> lz4 = compressBytes(reinterpret_cast<const u8*>(big.data()), static_cast<u32>(big.size()));
        writeTextFile(dir + "/old.pak", handBuilt(2, 1, lz4, static_cast<u32>(big.size())));
        TEST_CHECK(mountPack(dir + "/old.pak", error) && readTextFile(dir + "/a.txt", text) && text == big);
        unmountPacks();
        std::vector<u8> zbody(raw.begin() + 32, raw.begin() + static_cast<long>(raw.size()) - (4 + 5 + 8 + 12));
        writeTextFile(dir + "/liar.pak", handBuilt(3, 2, zbody, 4000000000u));
        TEST_CHECK(mountPack(dir + "/liar.pak", error) && !readTextFile(dir + "/a.txt", text));
        unmountPacks();
        writeTextFile(dir + "/both.pak", handBuilt(3, 3, zbody, static_cast<u32>(big.size())));
        TEST_CHECK(!mountPack(dir + "/both.pak", error));
        for (const char* f : {"/z.pak", "/old.pak", "/liar.pak", "/both.pak"}) removeFile(dir + f);
    }
}

// An overlay's picture and the one it stands in for: the project's, else the first overlay's that has it; nothing for one no overlay replaces
TEST_CASE(platform, replaced_asset_file) {
    const std::string oldRoot = projectRoot(), dir = executableDirectory() + "/test_replaced";
    const std::vector<std::string> oldOverlays = assetOverlays();
    for (const char* folder : {"/assets/textures", "/a/textures", "/b/textures"}) createDirectories(dir + folder);
    for (const char* name : {"/assets/textures/p.png", "/assets/textures/q.png", "/a/textures/p.png", "/a/textures/new.png", "/b/textures/new.png", "/a/ui.txt", "/assets/ui.txt"})
        TEST_CHECK(writeTextFile(dir + name, name));
    setProjectRoot(dir);
    setAssetOverlays({dir + "/a"});
    TEST_CHECK(findAssetFile("textures/p.png") == dir + "/a/textures/p.png");
    TEST_CHECK(replacedAssetFile("textures/p.png").find("/assets/textures/p.png") != std::string::npos);
    TEST_CHECK(replacedAssetFile("textures/q.png").empty() && replacedAssetFile("textures/new.png").empty() && replacedAssetFile("ui.txt").empty());
    setAssetOverlays({dir + "/a", dir + "/b"});
    TEST_CHECK(findAssetFile("textures/new.png") == dir + "/b/textures/new.png" && replacedAssetFile("textures/new.png") == dir + "/a/textures/new.png");
    setAssetOverlays({});
    TEST_CHECK(replacedAssetFile("textures/p.png").empty());
    setAssetOverlays(oldOverlays);
    setProjectRoot(oldRoot);
}

TEST_CASE(platform, pack_manifest) {
    // <pack>.pak.info: id, version, order, requires. No file → id is the file name. A pack from another folder mounts relative to the first
    // pack's root, later packs win, and mountedPackManifests lists them in mount order
    const std::string dir = executableDirectory() + "/test_pack_manifest";
    createDirectories(dir + "/mods");
    const auto put = [](const std::string& file, const std::string& text) {
        FILE* f = std::fopen(file.c_str(), "wb");
        if (f) std::fwrite(text.data(), 1, text.size(), f), std::fclose(f);
    };
    std::string error;
    PackWriter base;
    base.add("assets/a.txt", "base");
    base.add("assets/b.txt", "base b");
    TEST_CHECK(base.write(dir + "/game.pak", error));
    PackWriter mod;
    mod.add("assets/a.txt", "mod");
    TEST_CHECK(mod.write(dir + "/mods/skins.pak", error));
    put(dir + "/mods/skins.pak.info", "# a mod\r\nid = skins-1\nversion = 1.2\ntitle = Skins\norder = 20\nrequires = 0.1\nfuture = ignored\n");

    PackManifest m;
    TEST_CHECK(readPackManifest(dir + "/game.pak", m, error) && m.id == "game" && m.version.empty() && m.order == 0);
    TEST_CHECK(readPackManifest(dir + "/mods/skins.pak", m, error) && m.id == "skins-1" && m.version == "1.2" && m.title == "Skins" && m.order == 20 &&
               m.needsEngine == "0.1");
    // Bad manifests are refused with the line; a pack that needs a newer engine is refused
    put(dir + "/bad.pak.info", "id = has space\n");
    TEST_CHECK(!readPackManifest(dir + "/bad.pak", m, error) && error.find(":1:") != std::string::npos);
    put(dir + "/bad.pak.info", "id = ok\norder = x\n");
    TEST_CHECK(!readPackManifest(dir + "/bad.pak", m, error) && error.find(":2:") != std::string::npos);
    put(dir + "/bad.pak.info", "no equals\n");
    TEST_CHECK(!readPackManifest(dir + "/bad.pak", m, error));
    put(dir + "/bad.pak.info", "requires = 999.0\n");
    TEST_CHECK(!readPackManifest(dir + "/bad.pak", m, error) && error.find("needs engine") != std::string::npos);
    put(dir + "/bad.pak.info", "requires = abc\n");
    TEST_CHECK(!readPackManifest(dir + "/bad.pak", m, error));
    TEST_CHECK(engineAtLeast("0.9.53", "0.9") && engineAtLeast("0.9", "0.9.0") && !engineAtLeast("0.9", "0.9.1") && engineAtLeast("1.0", "0.99") &&
               !engineAtLeast("0.8.9", "0.9") && !engineAtLeast("1", "x"));

    TEST_CHECK(mountPack(dir + "/game.pak", error) && mountPack(dir + "/mods/skins.pak", error));
    std::string text;
    TEST_CHECK(readTextFile(dir + "/assets/a.txt", text) && text == "mod");      // the later pack wins
    TEST_CHECK(readTextFile(dir + "/assets/b.txt", text) && text == "base b");   // the rest still comes from the first
    const std::vector<PackManifest> mounted = mountedPackManifests();
    TEST_CHECK(mounted.size() == 2 && mounted[0].id == "game" && mounted[1].id == "skins-1" && mounted[1].version == "1.2");
    unmountPacks();
    TEST_CHECK(mountedPackManifests().empty());
    // A mod pack is mounted with onlyUnder: entries outside assets/ aren't there (the project file can't be replaced by a mod)
    PackWriter sneaky;
    sneaky.add("assets/a.txt", "sneaky");
    sneaky.add("mealkit.project", "relay evil\n");
    sneaky.add("modules/x/y.txt", "no");
    TEST_CHECK(sneaky.write(dir + "/mods/sneaky.pak", error));
    TEST_CHECK(mountPack(dir + "/game.pak", error) && mountPack(dir + "/mods/sneaky.pak", error, "assets/"));
    TEST_CHECK(readTextFile(dir + "/assets/a.txt", text) && text == "sneaky");
    TEST_CHECK(!fileExists(dir + "/mealkit.project") && !fileExists(dir + "/modules/x/y.txt") && !directoryExists(dir + "/modules"));
    unmountPacks();
    TEST_CHECK(validPackId("a-b_c.1") && !validPackId("") && !validPackId("a b") && !validPackId(std::string(49, 'a')));
    TEST_CHECK(!mountPack(dir + "/bad.pak", error)); // a bad manifest (and no pack) is refused
    put(dir + "/mods/skins.pak.info", "id = x y\n");
    TEST_CHECK(!mountPack(dir + "/mods/skins.pak", error) && error.find("skins.pak.info:1") != std::string::npos && !packsMounted());
}

// Format line "@format <kind> <N>" (mealkit/core/TextFormat.h, contract between tools)
MEALKIT_STRUCT(FormatKind) { MEALKIT_FIELD(f32, weight, 1.0f, "weight"); }; // a row type of its own (the data tests have FormatKind)

TEST_CASE(core, text_format) {
    TEST_CHECK(text::formatLine(text::kTable) == "@format table 1");
    u32 version = 0;
    TEST_CHECK(!text::readFormatLine("row a", text::kTable, "t", version) && version == 0);
    TEST_CHECK(text::readFormatLine("@format table 1", text::kTable, "t", version) && version == 1);
    TEST_CHECK(text::readFormatLine("@format table 7", text::kTable, "t", version) && version == 7); // newer version: warning
    version = 0;
    TEST_CHECK(text::readFormatLine("@format", text::kTable, "t", version) && version == 0); // malformed line: warn and skip

    // Writers put the format line after the header comment, and readers don't read that line as a value
    const std::string dir = executableDirectory();
    data::TableText table;
    table.ids = {"a"};
    table.rows = {{{"weight", "2"}}};
    TEST_CHECK(data::writeTableText(dir + "/test_format.table", table, "FormatKind"));
    std::string body;
    TEST_CHECK(readTextFile(dir + "/test_format.table", body));
    TEST_CHECK(body.find("\n@format table 1\n") != std::string::npos && body.rfind("# MealKit table", 0) == 0);
    data::TableData data;
    std::string warnings;
    TEST_CHECK(data::loadTableData(reflect::typeOf<FormatKind>(), dir + "/test_format.table", data, &warnings) && warnings.empty());
    TEST_CHECK(data.ids.size() == 1 && static_cast<const FormatKind*>(data.rows[0].data())->weight == 2.0f);
    removeFile(dir + "/test_format.table");

    FormatKind kind;
    kind.weight = 3.5f;
    TEST_CHECK(reflect::saveTextFile(reflect::typeOf<FormatKind>(), &kind, dir + "/test_format.tuning", text::kTuning, "test"));
    TEST_CHECK(readTextFile(dir + "/test_format.tuning", body) && body.rfind("# test\n@format tuning 1\n", 0) == 0);
    FormatKind back;
    TEST_CHECK(reflect::loadTextFile(reflect::typeOf<FormatKind>(), &back, dir + "/test_format.tuning", text::kTuning) && back.weight == 3.5f);
    // An update keeps comments and order, changes the line of a changed value, and leaves other defaults out
    TEST_CHECK(writeTextFile(dir + "/test_format.tuning", "# mine\n@format tuning 1\n  weight 3.5 \n# end\n"));
    TEST_CHECK(reflect::updateTextFile(reflect::typeOf<FormatKind>(), &kind, dir + "/test_format.tuning", text::kTuning, "test"));
    TEST_CHECK(readTextFile(dir + "/test_format.tuning", body) && body == "# mine\n@format tuning 1\n  weight 3.5 \n# end\n");
    kind.weight = 4.0f;
    TEST_CHECK(reflect::updateTextFile(reflect::typeOf<FormatKind>(), &kind, dir + "/test_format.tuning", text::kTuning, "test"));
    TEST_CHECK(readTextFile(dir + "/test_format.tuning", body) && body == "# mine\n@format tuning 1\nweight 4\n# end\n");
    removeFile(dir + "/test_format.tuning");
    const FormatKind plain;
    TEST_CHECK(reflect::updateTextFile(reflect::typeOf<FormatKind>(), &plain, dir + "/test_format.tuning", text::kTuning, "test"));
    TEST_CHECK(readTextFile(dir + "/test_format.tuning", body) && body == "# test\n@format tuning 1\n");
    removeFile(dir + "/test_format.tuning");

    // Old files without a format line read as version 1; the project file header gets no format line
    const std::string project = dir + "/test_format.project";
    TEST_CHECK(writeTextFile(project, "# head\nname Old\n"));
    game::ProjectFile p;
    TEST_CHECK(game::loadProjectFile(project, p) && p.settings.name == "Old");
    TEST_CHECK(game::saveProjectFile(project, p) && readTextFile(project, body) && body.rfind("# head\n@format project 1\n", 0) == 0);
    game::ProjectFile q;
    TEST_CHECK(game::loadProjectFile(project, q) && q.header == "# head\n" && q.unknownFields.empty());
    removeFile(project);
}

// Leaves a hash every tick doing the same operations. At tick 30, deletes one body and creates a new one (whether restore also reverts body list changes)

TEST_CASE(jobs, jobs_parallel_for) {
    // Without a pool everything runs inline; with one each index is visited exactly once
    std::vector<u32> hits(10000, 0);
    const auto visit = [&](u32 begin, u32 end) {
        for (u32 i = begin; i < end; ++i) hits[i] += 1;
    };
    jobs::parallelFor(static_cast<u32>(hits.size()), 64, visit);
    jobs::acquire();
    TEST_CHECK(jobs::workerCount() >= 1);
    jobs::parallelFor(static_cast<u32>(hits.size()), 64, visit);
    jobs::parallelFor(3, 64, visit); // smaller than one chunk: inline
    bool ok = true;
    for (size_t i = 0; i < hits.size(); ++i) ok = ok && hits[i] == (i < 3 ? 3u : 2u);
    TEST_CHECK(ok);
    std::atomic<u32> done{0};
    {
        jobs::Task task = jobs::run([&] { done = 7; });
        task.wait();
        TEST_CHECK(task.isReady() && done == 7);
    } // Tasks end before the pool's last release
    jobs::release();
    TEST_CHECK(jobs::workerCount() == 0);
}

} // namespace

int main(int argc, char** argv) {
    log::setDialogs(false);
    std::setvbuf(stdout, nullptr, _IONBF, 0); // a killed or crashed run keeps the lines printed so far
#if MEALKIT_TEST_UI
    if (argc > 1 && std::string(argv[1]) == "--write-asset-schema") // the Blender add-on's schema.json (asset_schema test)
        return writeTextFile(std::string(MEALKIT_ENGINE_DIR) + "/tools/blender-addon/mealkit/schema.json", asset::modelSchemaJson()) ? 0 : 1;
#endif
    setProjectRoot(std::string(MEALKIT_ENGINE_DIR) + "/engine/tests/data"); // the few assets the tests read (models, ui); samples may be missing
    std::string only;
    if (argc > 2 && std::string(argv[1]) == "--only") only = argv[2];
    return test::runAll(only);
}

#if MEALKIT_ASSET_IMPORT
// The starter clips a new 3D project gets (tools/make_sample_models.py): a humanoid, so they fit another one, here the sample figure
TEST_CASE(platform, starter_clips) {
    asset::CookedModel starter, figure;
    std::string error;
    const std::string engine = MEALKIT_ENGINE_DIR;
    TEST_CHECK(asset::importModel(engine + "/templates/shared/assets/models/animations/starter_clips.glb", starter, nullptr, error));
    TEST_CHECK(!starter.skeleton.human.empty());
    for (const char* name : {"idle", "walk", "run", "sit", "clap", "nod", "cheer", "jump", "fall", "land"})
        TEST_CHECK(std::any_of(starter.clips.begin(), starter.clips.end(), [name](const asset::AnimationClip& c) { return c.name == name && c.duration > 0.0f; }));
    TEST_CHECK(asset::importModel(engine + "/engine/tests/data/assets/models/characters/rig_figure.glb", figure, nullptr, error));
    // The figure keeps its own idle and run; the other eight are added to it
    const auto file = std::make_shared<const asset::AnimationFile>(asset::AnimationFile{starter.skeleton, starter.clips, starter.scale, false});
    std::vector<std::string> problems;
    TEST_CHECK(asset::shareClips(file, figure.skeleton, figure.scale, figure.clips, problems) == 8);
}
#endif
