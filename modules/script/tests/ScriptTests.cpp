// Vendored copy of module-script v0.1.0; change it in that repo (tools\module.ps1 update), not here.
// Unit tests of the script module, built into the engine's mealkit_tests (engine repo builds only; docs/ENGINE_MODULES.md "Tests").
//   mealkit_tests --only script
// The three test scripts are wasm32 modules compiled from small C files with
//   clang --target=wasm32 -nostdlib -O2 -Wl,--no-entry -Wl,--allow-undefined -Wl,-z,stack-size=4096 -fuse-ld=lld
#include "TestRegistry.h"

#if MEALKIT_TEST_SCRIPT
#include "mealkit/script/Script.h"
#if MEALKIT_TEST_UI
#include "mealkit/core/Reflect.h"
#include "mealkit/script/Feedback.h"
#include "mealkit/platform/Pack.h"
#include "mealkit/platform/Paths.h"
#endif

#include <string>
#include <vector>

using namespace mealkit;

namespace {

// good: imports mk.log/set_value/play_feedback/play_effect; exports mk_init, mk_on_frame (3rd frame plays an effect), mk_on_feedback (stores the kind, "Hit" plays feedback "Hit.echo")
const unsigned char k_good[] = {0,97,115,109,1,0,0,0,1,35,6,96,2,127,127,0,96,6,127,127,127,127,127,127,0,96,4,127,127,127,127,0,96,0,0,96,1,127,0,96,3,127,127,127,0,2,61,4,2,109,107,3,108,111,103,0,0,2,109,107,11,112,108,97,121,95,101,102,102,101,99,116,0,1,2,109,107,9,115,101,116,95,118,97,108,117,101,0,2,2,109,107,13,112,108,97,121,95,102,101,101,100,98,97,99,107,0,0,3,4,3,3,4,5,4,5,1,112,1,1,1,5,3,1,0,1,7,51,4,6,109,101,109,111,114,121,2,0,7,109,107,95,105,110,105,116,0,4,11,109,107,95,111,110,95,102,114,97,109,101,0,5,14,109,107,95,111,110,95,102,101,101,100,98,97,99,107,0,6,10,160,1,3,16,0,65,133,160,128,128,0,65,5,16,128,128,128,128,0,11,63,1,1,127,65,0,65,0,40,2,156,160,128,128,0,65,1,106,34,1,54,2,156,160,128,128,0,2,64,32,1,65,3,71,13,0,65,148,160,128,128,0,65,5,65,232,7,65,208,15,65,184,23,65,244,3,16,129,128,128,128,0,11,11,77,0,65,128,160,128,128,0,65,4,32,0,32,1,16,130,128,128,128,0,2,64,32,1,65,3,71,13,0,32,0,45,0,0,65,200,0,71,13,0,32,0,45,0,1,65,233,0,71,13,0,32,0,45,0,2,65,244,0,71,13,0,65,139,160,128,128,0,65,8,16,131,128,128,128,0,11,11,11,33,1,0,65,128,32,11,26,108,97,115,116,0,104,101,108,108,111,0,72,105,116,46,101,99,104,111,0,115,112,97,114,107,0,0,111,4,110,97,109,101,0,10,9,103,111,111,100,46,119,97,115,109,1,80,7,0,6,109,107,95,108,111,103,1,14,109,107,95,112,108,97,121,95,101,102,102,101,99,116,2,12,109,107,95,115,101,116,95,118,97,108,117,101,3,16,109,107,95,112,108,97,121,95,102,101,101,100,98,97,99,107,4,4,105,110,105,116,5,8,111,110,95,102,114,97,109,101,6,5,111,110,95,102,98,9,10,1,0,7,46,114,111,100,97,116,97,0,38,9,112,114,111,100,117,99,101,114,115,1,12,112,114,111,99,101,115,115,101,100,45,98,121,1,5,99,108,97,110,103,6,50,51,46,49,46,55,0,148,1,15,116,97,114,103,101,116,95,102,101,97,116,117,114,101,115,8,43,11,98,117,108,107,45,109,101,109,111,114,121,43,15,98,117,108,107,45,109,101,109,111,114,121,45,111,112,116,43,22,99,97,108,108,45,105,110,100,105,114,101,99,116,45,111,118,101,114,108,111,110,103,43,10,109,117,108,116,105,118,97,108,117,101,43,15,109,117,116,97,98,108,101,45,103,108,111,98,97,108,115,43,19,110,111,110,116,114,97,112,112,105,110,103,45,102,112,116,111,105,110,116,43,15,114,101,102,101,114,101,110,99,101,45,116,121,112,101,115,43,8,115,105,103,110,45,101,120,116};

// spin: mk_on_frame never returns
const unsigned char k_spin[] = {0,97,115,109,1,0,0,0,1,5,1,96,1,127,0,3,2,1,0,4,5,1,112,1,1,1,5,3,1,0,1,6,7,1,127,1,65,128,32,11,7,24,2,6,109,101,109,111,114,121,2,0,11,109,107,95,111,110,95,102,114,97,109,101,0,0,10,40,1,38,1,1,127,35,128,128,128,128,0,65,16,107,34,1,65,0,54,2,12,3,64,32,1,32,1,40,2,12,65,1,106,54,2,12,12,0,11,11,0,50,4,110,97,109,101,0,10,9,115,112,105,110,46,119,97,115,109,1,11,1,0,8,111,110,95,102,114,97,109,101,7,18,1,0,15,95,95,115,116,97,99,107,95,112,111,105,110,116,101,114,0,38,9,112,114,111,100,117,99,101,114,115,1,12,112,114,111,99,101,115,115,101,100,45,98,121,1,5,99,108,97,110,103,6,50,51,46,49,46,55,0,148,1,15,116,97,114,103,101,116,95,102,101,97,116,117,114,101,115,8,43,11,98,117,108,107,45,109,101,109,111,114,121,43,15,98,117,108,107,45,109,101,109,111,114,121,45,111,112,116,43,22,99,97,108,108,45,105,110,100,105,114,101,99,116,45,111,118,101,114,108,111,110,103,43,10,109,117,108,116,105,118,97,108,117,101,43,15,109,117,116,97,98,108,101,45,103,108,111,98,97,108,115,43,19,110,111,110,116,114,97,112,112,105,110,103,45,102,112,116,111,105,110,116,43,15,114,101,102,101,114,101,110,99,101,45,116,121,112,101,115,43,8,115,105,103,110,45,101,120,116};

// bad: imports env.fopen, which the sandbox does not provide
const unsigned char k_bad[] = {0,97,115,109,1,0,0,0,1,9,2,96,1,127,1,127,96,0,0,2,13,1,3,101,110,118,5,102,111,112,101,110,0,0,3,2,1,1,4,5,1,112,1,1,1,5,3,1,0,1,7,20,2,6,109,101,109,111,114,121,2,0,7,109,107,95,105,110,105,116,0,1,10,13,1,11,0,65,0,16,128,128,128,128,0,26,11,0,37,4,110,97,109,101,0,9,8,98,97,100,46,119,97,115,109,1,19,2,0,10,104,111,115,116,95,102,111,112,101,110,1,4,105,110,105,116,0,38,9,112,114,111,100,117,99,101,114,115,1,12,112,114,111,99,101,115,115,101,100,45,98,121,1,5,99,108,97,110,103,6,50,51,46,49,46,55,0,148,1,15,116,97,114,103,101,116,95,102,101,97,116,117,114,101,115,8,43,11,98,117,108,107,45,109,101,109,111,114,121,43,15,98,117,108,107,45,109,101,109,111,114,121,45,111,112,116,43,22,99,97,108,108,45,105,110,100,105,114,101,99,116,45,111,118,101,114,108,111,110,103,43,10,109,117,108,116,105,118,97,108,117,101,43,15,109,117,116,97,98,108,101,45,103,108,111,98,97,108,115,43,19,110,111,110,116,114,97,112,112,105,110,103,45,102,112,116,111,105,110,116,43,15,114,101,102,101,114,101,110,99,101,45,116,121,112,101,115,43,8,115,105,103,110,45,101,120,116};

// grow: mk_on_frame tries memory.grow by 100 pages and stores "denied" or "granted"
const unsigned char k_grow[] = {0,97,115,109,1,0,0,0,1,12,2,96,4,127,127,127,127,0,96,1,127,0,2,16,1,2,109,107,9,115,101,116,95,118,97,108,117,101,0,0,3,2,1,1,4,5,1,112,1,1,1,5,3,1,0,1,7,24,2,6,109,101,109,111,114,121,2,0,11,109,107,95,111,110,95,102,114,97,109,101,0,1,10,57,1,55,1,1,127,65,128,160,128,128,0,65,4,65,141,160,128,128,0,65,133,160,128,128,0,65,228,0,64,0,65,127,70,27,34,1,65,6,65,7,32,1,45,0,0,65,228,0,70,27,16,128,128,128,128,0,11,11,27,1,0,65,128,32,11,20,103,114,111,119,0,103,114,97,110,116,101,100,0,100,101,110,105,101,100,0,0,56,4,110,97,109,101,0,10,9,103,114,111,119,46,119,97,115,109,1,25,2,0,12,109,107,95,115,101,116,95,118,97,108,117,101,1,8,111,110,95,102,114,97,109,101,9,10,1,0,7,46,114,111,100,97,116,97,0,38,9,112,114,111,100,117,99,101,114,115,1,12,112,114,111,99,101,115,115,101,100,45,98,121,1,5,99,108,97,110,103,6,50,51,46,49,46,55,0,148,1,15,116,97,114,103,101,116,95,102,101,97,116,117,114,101,115,8,43,11,98,117,108,107,45,109,101,109,111,114,121,43,15,98,117,108,107,45,109,101,109,111,114,121,45,111,112,116,43,22,99,97,108,108,45,105,110,100,105,114,101,99,116,45,111,118,101,114,108,111,110,103,43,10,109,117,108,116,105,118,97,108,117,101,43,15,109,117,116,97,98,108,101,45,103,108,111,98,97,108,115,43,19,110,111,110,116,114,97,112,112,105,110,103,45,102,112,116,111,105,110,116,43,15,114,101,102,101,114,101,110,99,101,45,116,121,112,101,115,43,8,115,105,103,110,45,101,120,116};

// example: sdk/example.c, built as the SDK header says
const unsigned char k_example[] = {0,97,115,109,1,0,0,0,1,22,4,96,2,127,127,0,96,4,127,127,127,127,0,96,0,0,96,3,127,127,127,0,2,44,3,2,109,107,3,108,111,103,0,0,2,109,107,9,115,101,116,95,118,97,108,117,101,0,1,2,109,107,13,112,108,97,121,95,102,101,101,100,98,97,99,107,0,0,3,3,2,2,3,4,5,1,112,1,1,1,5,3,1,0,1,6,7,1,127,1,65,128,32,11,7,37,3,6,109,101,109,111,114,121,2,0,7,109,107,95,105,110,105,116,0,3,14,109,107,95,111,110,95,102,101,101,100,98,97,99,107,0,4,10,173,3,2,16,0,65,128,160,128,128,0,65,17,16,128,128,128,128,0,11,153,3,1,6,127,35,128,128,128,128,0,65,32,107,34,3,36,128,128,128,128,0,2,64,32,1,65,3,71,13,0,32,0,45,0,0,65,200,0,71,13,0,32,0,45,0,1,65,233,0,71,13,0,32,0,45,0,2,65,244,0,71,13,0,65,0,33,0,65,0,65,0,40,2,160,160,128,128,0,65,1,106,34,1,54,2,160,160,128,128,0,3,64,32,3,65,8,106,32,0,106,32,1,32,1,65,10,109,34,4,65,10,108,107,65,48,106,58,0,0,32,0,65,1,106,33,0,32,1,65,9,106,33,5,32,4,33,1,32,5,65,18,75,13,0,11,32,0,65,3,113,33,5,65,0,33,4,2,64,2,64,32,0,65,4,73,13,0,65,0,33,4,65,0,32,0,65,124,113,107,33,6,32,3,65,8,106,32,0,106,33,7,32,3,65,20,106,33,1,3,64,32,1,32,7,32,4,106,34,8,65,127,106,45,0,0,58,0,0,32,1,65,1,106,32,8,65,126,106,45,0,0,58,0,0,32,1,65,2,106,32,8,65,125,106,45,0,0,58,0,0,32,1,65,3,106,32,4,65,124,106,34,4,32,7,106,45,0,0,58,0,0,32,1,65,4,106,33,1,32,6,32,4,71,13,0,11,32,5,69,13,1,65,0,32,4,107,33,4,11,32,3,65,8,106,32,4,107,32,0,106,65,127,106,33,1,32,3,65,20,106,32,4,106,33,4,3,64,32,4,32,1,45,0,0,58,0,0,32,1,65,127,106,33,1,32,4,65,1,106,33,4,32,5,65,127,106,34,5,13,0,11,11,65,146,160,128,128,0,65,4,32,3,65,20,106,32,0,16,129,128,128,128,0,65,151,160,128,128,0,65,8,16,130,128,128,128,0,11,32,3,65,32,106,36,128,128,128,128,0,11,11,39,1,0,65,128,32,11,32,104,105,116,32,99,111,117,110,116,101,114,32,114,101,97,100,121,0,104,105,116,115,0,72,105,116,46,101,99,104,111,0,0,114,4,110,97,109,101,0,13,12,101,120,97,109,112,108,101,46,119,97,115,109,1,60,5,0,6,109,107,95,108,111,103,1,12,109,107,95,115,101,116,95,118,97,108,117,101,2,16,109,107,95,112,108,97,121,95,102,101,101,100,98,97,99,107,3,4,105,110,105,116,4,11,111,110,95,102,101,101,100,98,97,99,107,7,18,1,0,15,95,95,115,116,97,99,107,95,112,111,105,110,116,101,114,9,10,1,0,7,46,114,111,100,97,116,97,0,38,9,112,114,111,100,117,99,101,114,115,1,12,112,114,111,99,101,115,115,101,100,45,98,121,1,5,99,108,97,110,103,6,50,51,46,49,46,55,0,148,1,15,116,97,114,103,101,116,95,102,101,97,116,117,114,101,115,8,43,11,98,117,108,107,45,109,101,109,111,114,121,43,15,98,117,108,107,45,109,101,109,111,114,121,45,111,112,116,43,22,99,97,108,108,45,105,110,100,105,114,101,99,116,45,111,118,101,114,108,111,110,103,43,10,109,117,108,116,105,118,97,108,117,101,43,15,109,117,116,97,98,108,101,45,103,108,111,98,97,108,115,43,19,110,111,110,116,114,97,112,112,105,110,103,45,102,112,116,111,105,110,116,43,15,114,101,102,101,114,101,110,99,101,45,116,121,112,101,115,43,8,115,105,103,110,45,101,120,116};

struct Seen {
    std::vector<std::string> logs, feedback;
    std::vector<std::string> effects;
};

mealkit::script::Api apiFor(Seen& seen) {
    mealkit::script::Api api;
    api.log = [&seen](std::string_view t) { seen.logs.emplace_back(t); };
    api.playFeedback = [&seen](std::string_view k) { seen.feedback.emplace_back(k); };
    api.playEffect = [&seen](std::string_view n, mealkit::Vec3 p, mealkit::f32 s) {
        seen.effects.push_back(std::string(n) + " " + std::to_string(static_cast<int>(p.x)) + "," + std::to_string(static_cast<int>(p.y)) + "," +
                               std::to_string(static_cast<int>(p.z)) + " " + std::to_string(static_cast<int>(s * 10)));
    };
    return api;
}

} // namespace

TEST_CASE(script, host_functions) {
    Seen seen;
    mealkit::script::Runtime rt(apiFor(seen));
    std::string error;
    TEST_CHECK(rt.load("good", k_good, sizeof k_good, error));
    TEST_CHECK(seen.logs.size() == 1 && seen.logs[0] == "[good] hello"); // mk_init ran and its log came through
    rt.feedback("Hit", 2);
    TEST_CHECK(seen.feedback.size() == 1 && seen.feedback[0] == "Hit.echo");
    TEST_CHECK(rt.values().count("last") == 1 && rt.values().at("last") == "Hit");
    rt.feedback("Other");
    TEST_CHECK(seen.feedback.size() == 1 && rt.values().at("last") == "Other");
    for (int i = 0; i < 3; ++i) rt.frame(1.0 / 60.0);
    TEST_CHECK(seen.effects.size() == 1 && seen.effects[0] == "spark 1,2,3 5"); // positions and strength in thousandths
    const auto info = rt.scripts();
    TEST_CHECK(info.size() == 1 && info[0].running);
}

TEST_CASE(script, sandbox) {
    Seen seen;
    mealkit::script::Limits limits;
    limits.instructions = 10000;
    mealkit::script::Runtime rt(apiFor(seen), limits);
    std::string error;
    TEST_CHECK(!rt.load("junk", "not wasm", 8, error) && !error.empty());
    error.clear();
    TEST_CHECK(!rt.load("bad", k_bad, sizeof k_bad, error) && !error.empty()); // an import outside "mk" doesn't link
    TEST_CHECK(rt.scripts().empty());
    TEST_CHECK(rt.load("spin", k_spin, sizeof k_spin, error));
    TEST_CHECK(rt.load("good", k_good, sizeof k_good, error));
    rt.frame(0.016); // spin runs past its budget and is stopped; good keeps going
    auto info = rt.scripts();
    TEST_CHECK(info.size() == 2 && !info[0].running && !info[0].error.empty() && info[1].running);
    bool said = false;
    for (const std::string& l : seen.logs) said = said || l.find("script spin stopped") == 0;
    TEST_CHECK(said);
    rt.frame(0.016); // a stopped script is not called again
    rt.feedback("Hit");
    TEST_CHECK(seen.feedback.size() == 1);
}

TEST_CASE(script, sdk_example) { // sdk/example.c: counts "Hit" events into the value "hits"
    Seen seen;
    mealkit::script::Runtime rt(apiFor(seen));
    std::string error;
    TEST_CHECK(rt.load("example", k_example, sizeof k_example, error));
    for (int i = 0; i < 12; ++i) rt.feedback(i % 3 == 0 ? "Other" : "Hit");
    TEST_CHECK(rt.values().count("hits") == 1 && rt.values().at("hits") == "8");
    TEST_CHECK(seen.feedback.size() == 8 && seen.feedback[0] == "Hit.echo" && seen.logs.size() == 1);
}

TEST_CASE(script, memory_limit) { // memory.grow past Limits::memoryPages is refused, not granted
    Seen seen;
    mealkit::script::Runtime rt(apiFor(seen));
    std::string error;
    TEST_CHECK(rt.load("grow", k_grow, sizeof k_grow, error));
    rt.frame(0.016);
    TEST_CHECK(rt.values().count("grow") == 1 && rt.values().at("grow") == "denied");
}

#if MEALKIT_TEST_UI
MEALKIT_ENUM(ScriptTestKind, u8, Hit, Other);
MEALKIT_STRUCT(ScriptTestEvent) {
    MEALKIT_FIELD(ScriptTestKind, kind, ScriptTestKind::Hit, "kind");
};

TEST_CASE(script, hears_feedback_events) { // a tick event reaches the script through the feedback player's listener
    mealkit::feedback::Player player;
    Seen seen;
    mealkit::script::Api api = mealkit::script::feedbackApi(player);
    api.log = [&seen](std::string_view t) { seen.logs.emplace_back(t); };
    mealkit::script::Runtime rt(api);
    mealkit::script::listenTo(player, rt);
    std::string error;
    TEST_CHECK(rt.load("good", k_good, sizeof k_good, error));
    ScriptTestEvent e;
    e.kind = ScriptTestKind::Other;
    player.trigger(e, 0);
    TEST_CHECK(rt.values().count("last") == 1 && rt.values().at("last") == "Other");
    e.kind = ScriptTestKind::Hit; // the script asks for reaction "Hit.echo"; the table has none, so nothing plays and nothing breaks
    player.trigger(e, 0);
    TEST_CHECK(rt.values().at("last") == "Hit" && rt.scripts()[0].running);
}

TEST_CASE(script, scripts_from_game_and_mod_packs) { // assets/scripts/*.wasm of the game pack and of a mod pack (mounted under assets/ only) both load
    const std::string dir = executableDirectory() + "/test_script_packs";
    createDirectories(dir);
    const std::string good(reinterpret_cast<const char*>(k_good), sizeof k_good), spin(reinterpret_cast<const char*>(k_spin), sizeof k_spin);
    std::string error;
    PackWriter g, m;
    g.add("assets/scripts/a_game.wasm", good);
    g.add("mealkit.project", "name x");
    m.add("assets/scripts/b_mod.wasm", spin);
    m.add("assets/scripts/broken.wasm", "not wasm");
    m.add("scripts/outside.wasm", good); // not under assets/: a mod can't add it
    TEST_CHECK(g.write(dir + "/game.pak", error) && m.write(dir + "/mod.pak", error));
    TEST_CHECK(mountPack(dir + "/game.pak", error) && mountPack(dir + "/mod.pak", error, "assets/"));
    {
        mealkit::feedback::Player player;
        Seen seen;
        mealkit::script::FeedbackScripts scripts(player, [&seen](std::string_view t) { seen.logs.emplace_back(t); });
        TEST_CHECK(scripts.loaded() == 2); // a_game and b_mod; broken.wasm is logged and skipped
        const auto info = scripts.runtime().scripts();
        TEST_CHECK(info.size() == 2 && info[0].name == "a_game.wasm" && info[1].name == "b_mod.wasm");
        scripts.update(0.016); // b_mod spins past its budget and stops, a_game keeps running
        TEST_CHECK(scripts.runtime().scripts()[0].running && !scripts.runtime().scripts()[1].running);
        ScriptTestEvent e;
        e.kind = ScriptTestKind::Other;
        player.trigger(e, 0);
        TEST_CHECK(scripts.value("last") == "Other" && scripts.value("nothing").empty());
    }
    ScriptTestEvent after; // the listener left with the helper: the player still works
    mealkit::feedback::Player lone;
    lone.trigger(after, 0);
    unmountPacks();
}
#endif

TEST_CASE(script, runtimes_come_and_go) {
    for (int i = 0; i < 3; ++i) { // the global WAMR runtime starts with the first Runtime and ends with the last
        Seen seen;
        mealkit::script::Runtime a(apiFor(seen));
        mealkit::script::Runtime b(apiFor(seen));
        std::string error;
        TEST_CHECK(a.load("good", k_good, sizeof k_good, error));
        TEST_CHECK(b.load("good", k_good, sizeof k_good, error));
    }
}
#endif
