// Vendored copy of module-rules v0.1.3; change it in that repo (tools\module.ps1 update), not here.
// Unit tests of the rules module, built into the engine's mealkit_tests (engine repo builds only; docs/ENGINE_MODULES.md "Tests").
//   mealkit_tests --only rules
#include "TestRegistry.h"

#if MEALKIT_TEST_RULES
#include "mealkit/core/DetMath.h"
#include "mealkit/rules/Rules.h"

#include <chrono>
#include <cstdio>
#include <string>
#include <vector>

using namespace mealkit;
using namespace mealkit::rules;

namespace {

constexpr u32 kCells = 4096;

struct Game { // the least a game does around the rules
    physics::PhysicsWorld physics;
    Rules rules;
    std::vector<u64> cells = std::vector<u64>(kCells);
    PlayerView players[4];
    u32 playerCount = 2;

    bool load(const Sources& sources, Limits limits = {}) {
        physics.init(256, 1);
        physics.setGravity({0, -9.81f, 0});
        physics::BodyDesc floor;
        floor.motion = physics::Motion::Static;
        floor.position = {0, -0.5f, 0};
        physics.createBox({50, 0.5f, 50}, floor);
        for (PlayerView& p : players) p.connected = p.alive = true;
        Setup s;
        s.cells = kCells;
        s.buttons = {"jump", "action"};
        s.places = {{"gem", {1, 2, 3}}, {"door", {9, 0, 0}}, {"gem", {4, 5, 6}}};
        s.physics = &physics;
        s.limits = limits;
        if (!rules.load(sources, s)) return false;
        rules.start(cells.data(), 1234, players, playerCount);
        return rules.error().empty();
    }
    bool load(const std::string& main, Limits limits = {}) { return load(Sources{{"main", main}}, limits); }
    bool tick() {
        physics.step(1.0f / 30.0f, 2);
        return rules.tick(cells.data(), players, playerCount, 1.0 / 30);
    }
    f64 number(const char* path) const { return rules.number(cells.data(), path); }
};

u64 mix(u64 h, u64 v) {
    h = (h ^ v) * 0x9E3779B97F4A7C15ull;
    return h ^ (h >> 32);
}

bool contains(const std::string& text, const char* part) { return text.find(part) != std::string::npos; }

// Everything that could differ between systems, in one script
const char* const kTorture = R"(
local rules = {}
rules.state = { sum = 0, text = 0 }
rules.things = { t = { max = 32, fields = { v = 0, on = false, mode = { "a", "b", "c" } } } }
function rules.tick(dt)
    local function add(v) state.sum = (state.sum * 1.000001 + v) % 1e6 end
    local r = random(0.001, 50)
    add(r ^ 0.37) add(r ^ -2.5) add(r ^ 7) add(2 ^ (r / 9)) add(math.sqrt(r)) add(math.sin(r)) add(math.cos(r)) add(math.atan2(r, r - 20))
    add(r % 0.7) add(-r // 0.3) add(math.fmod(r, 0.31)) add(math.round(r)) add(0.1 + 0.2)
    add(bit32.band(r * 1e300, 255)) add(bit32.bxor(-r * 1000, 12345)) add(bit32.rrotate(r * 9999, 5))
    add(string.len(string.sub("abcdef", 1, r * 1e300)))
    if r > 45 then spawn("t", { x = r, v = r / 3, on = r > 47, mode = if r > 48 then "b" else "c" }) end
    local names, order = {}, 0
    for i = 1, 12 do names["k" .. math.floor(random(0, 1000))] = i names[random(0, 9)] = i end
    for t in things("t") do
        names[t] = 5
        t.v += dt
        if t.v > 20 then remove(t) end
    end
    for k, v in names do order = (order * 31 + v) % 65521 end
    add(order)
    local list = {}
    for i = 1, 40 do list[i] = math.floor(random(0, 20)) + i / 100 end
    table.sort(list, function(a, b) return math.floor(a) < math.floor(b) end)
    for _, v in list do order = (order * 31 + v * 100) % 65521 end
    add(order)
    local text = `{r} {r * 1e-9} {r * 1e20} {1 / 3}` .. string.format("%.3f %g %d %5.1e", r, r, r, r) .. tostring(names)
    for i = 1, #text do state.text = (state.text * 31 + string.byte(text, i)) % 1000003 end
end
return rules
)";


// Crates and balls thrown around by rules that look with rays and listen for hits
const char* const kPlayground = R"(
local rules = {}
rules.hitSpeed = 1
rules.state = { hits = 0, seen = 0, speeds = 0, wait = 0 }
rules.events = { "Bang", "Gone" }
rules.things = {
    crate = { max = 20, size = 0.8, body = "box", mass = 20, fields = { age = 0 } },
    ball = { max = 20, size = 0.5, body = "ball", bounce = 0.6 },
    post = { max = 1, size = { 1, 4, 1 }, body = "box", fixed = true },
}
function rules.start() spawn("post") end
function rules.tick(dt)
    state.wait -= dt
    if state.wait <= 0 then
        state.wait = 0.3
        spawn("crate", { x = random(-4, 4), y = 6, z = random(-4, 4) })
        spawn("ball", { x = random(-4, 4), y = 3, z = random(-4, 4), vx = random(-5, 5) })
    end
    for _, hit in hits() do
        state.hits += 1
        state.speeds += hit.speed
        if hit.b and hit.speed > 3 then emit("Bang", hit.a, hit.speed) end
    end
    for c in things("crate") do
        c.age += dt
        if c.age > 4 then emit("Gone", c) remove(c) elseif random() < 0.02 then push(c, random(-6, 6), 5, random(-6, 6)) end
    end
    for b in things("ball") do if distance(b, b) > 0 or b.y < -5 or random() < 0.01 then remove(b) end end
    local angle = random(0, 6.28)
    local far, who = ray(0, 0.4, 3, math.cos(angle) * 20, 0, math.sin(angle) * 20)
    if who then state.seen += far end
end
return rules
)";

u64 run(Game& g, u32 ticks, std::string& error) {
    u64 h = 0;
    for (u32 t = 0; t < ticks; ++t) {
        if (!g.tick()) return error = g.rules.error(), 0;
        for (u32 i = 1; i < g.rules.cellsUsed(); ++i) h = mix(h, g.cells[i]); // [0] is the hash of the source
        h = mix(h, g.rules.stepsLastTick());
        for (const Event& e : g.rules.events()) h = mix(h, e.kind);
    }
    return h;
}

} // namespace

// The same numbers on every system: these constants are checked on Windows, Linux, macOS and in WebAssembly
TEST_CASE(rules, same_results_everywhere) {
    Game a, b;
    std::string error;
    TEST_CHECK(a.load(kTorture));
    const u64 torture = run(a, 2000, error);
    TEST_CHECK(b.load(kPlayground));
    const u64 playground = run(b, 600, error);
    TEST_CHECK(error.empty());
    if (!error.empty()) std::printf("  %s\n", error.c_str());
    TEST_CHECK(b.number("state.hits") > 20 && b.number("state.seen") > 0);
    TEST_CHECK(torture == 0x70ae3d14e8cb5627ull);
    TEST_CHECK(playground == 0x6288411874782669ull);
    if (torture != 0x70ae3d14e8cb5627ull || playground != 0x6288411874782669ull)
        std::printf("  torture %016llx playground %016llx\n", static_cast<unsigned long long>(torture), static_cast<unsigned long long>(playground));
}

// Nothing is kept outside the cells and the physics: going back to a saved tick, also in another machine, gives the same future
TEST_CASE(rules, rewind_and_late_join) {
    Game a, late;
    std::string error;
    TEST_CHECK(a.load(kPlayground) && late.load(kPlayground));
    run(a, 200, error);
    physics::PhysicsSnapshot snapshot;
    a.physics.save(snapshot);
    const std::vector<u64> cells = a.cells;
    const u64 first = run(a, 200, error);
    TEST_CHECK(a.physics.restore(snapshot));
    a.cells = cells;
    TEST_CHECK(run(a, 200, error) == first);

    std::vector<u8> bytes;
    snapshot.write(bytes);
    physics::PhysicsSnapshot sent;
    TEST_CHECK(sent.read(bytes.data(), bytes.size()));
    late.physics.clearBodies();
    TEST_CHECK(late.physics.restore(sent));
    late.cells = cells;
    TEST_CHECK(run(late, 200, error) == first);
    TEST_CHECK(error.empty());
}

TEST_CASE(rules, hostile_scripts) {
    struct Case {
        const char* what;
        const char* body;
        const char* expect; // part of the error, "" = must only end soon
    };
    const std::string head = "local rules = {}\nrules.state = { a = 0, b = true }\nrules.things = { t = { max = 8 }, c = { max = 2, body = 'box' } }\n";
    const Case cases[] = {
        {"endless loop", "function rules.tick() while true do end end", "steps"},
        {"endless recursion", "local function f() return 1 + f() end function rules.tick() state.a = f() end", "stack overflow"},
        {"eats memory", "function rules.tick() local t = {} while true do t[#t + 1] = {1, 2, 3} end end", "memory"},
        {"doubles a text", "function rules.tick() local s = 'x' while true do s = s .. s end end", ""}, // memory or text length
        {"slow calls", "function rules.tick() local s = string.rep('a', 500000) while true do local x = s:reverse() end end", ""},
        {"slow pattern", "function rules.tick() local s = string.rep('a', 30000) s:find(string.rep('a?', 3000) .. string.rep('a', 3000) .. 'b') end", ""},
        {"reads a file", "function rules.tick() io.open('/etc/passwd') end", "nil"},
        {"runs a program", "function rules.tick() os.execute('ls') end", "nil"},
        {"loads code", "function rules.tick() loadstring('return 1')() end", "nil"},
        {"reads the clock", "function rules.tick() state.a = os.clock() end", "nil"},
        {"random of its own", "function rules.tick() state.a = math.random() end", "nil"},
        {"catches the stop", "function rules.tick() while true do pcall(function() while true do end end) end end", "nil"},
        {"coroutine", "function rules.tick() coroutine.create(function() end) end", "nil"},
        {"changes a library", "function rules.tick() math.floor = nil end", "readonly"},
        {"global variable", "function rules.tick() counter = 1 end", "readonly"},
        {"variable outside", "local n = 0 function rules.tick() n += 1 end", "rules.state"},
        {"hidden counter", "local function make()\nlocal n = 0\nreturn function() n += 1 return n end end\nlocal c = make()\nfunction rules.tick() state.a = c() end", "rules.state"},
        {"table outside", "local cache = {} function rules.tick() cache[1] = 2 end", "rules.state"},
        {"nested table outside", "local cache = { a = { b = {} } } function rules.tick() cache.a.b.c = 2 end", "readonly"},
        {"order by address", "function rules.tick() local t = {} t[{}] = 1 end", "table key"},
        {"handle as a key", "function rules.tick() local t = {} t[state] = 1 end", ""},
        {"address as text", "function rules.tick() if string.find(tostring({}) .. `{ {} }`, '0x') then error('address') end end", ""},
        {"not a number", "function rules.tick() state.a = 0 / 0 end", "not a number"},
        {"wrong type", "function rules.tick() state.a = 'x' end", "is a number"},
        {"typo", "function rules.tick() state.aa = 1 end", "no field 'aa'"},
        {"removed thing", "function rules.tick() local t = spawn('t') remove(t) for i = 1, 9 do t = spawn('t') or t end end", ""},
        {"own closure", "function rules.tick()\nlocal n = 0\nlocal function add() n += 1 end\nadd() add() state.a = n end", ""},
        {"huge numbers", "function rules.tick() state.a = bit32.band(1e300, 255) + string.len(string.sub('abc', 1, 1e300)) + 2 ^ 0.3 + 10 ^ -3 end", ""},
        {"things outside a tick", "for t in things('t') do end function rules.tick() end", "inside"},
        {"body into nowhere", "function rules.tick() spawn('c', { x = 1e300 }) end", "between"},
        {"body not a number", "function rules.tick() local c = spawn('c') c.vx = 1e200 * 1e200 end", "between"},
        {"endless push", "function rules.tick() push(spawn('c'), 1e9, 0, 0) end", "between"},
        {"ray into nowhere", "function rules.tick() ray(0, 0, 0, 1e300, 0, 0) end", "between"},
        {"push without a body", "function rules.tick() push(spawn('t'), 1, 0, 0) end", "give it a body"},
        {"loads while playing", "function rules.tick() require('main') end", "top of a file"},
        {"needs itself", "require('main') function rules.tick() end", "need each other"},
        {"missing file", "require('nothing') function rules.tick() end", "no file assets/rules/nothing.luau"},
        {"unknown option", "rules.things.t.fiels = { a = 1 } function rules.tick() end", "no option 'fiels'"},
    };
    for (const Case& c : cases) {
        Game g;
        Limits limits;
        limits.memoryBytes = 16u << 20;
        limits.watchdogSeconds = 0.5;
        const auto begin = std::chrono::steady_clock::now();
        bool ok = g.load(head + c.body + "\nreturn rules\n", limits);
        for (u32 t = 0; t < 3 && ok; ++t) ok = g.tick();
        const f64 seconds = std::chrono::duration<f64>(std::chrono::steady_clock::now() - begin).count();
        const bool good = (!*c.expect || (!ok && contains(g.rules.error(), c.expect))) && seconds < 10;
        TEST_CHECK(good);
        if (!good) std::printf("  %s: %.2f s, %s\n", c.what, seconds, ok ? "ran" : g.rules.error().c_str());
    }
}

TEST_CASE(rules, several_files_and_mistakes) {
    Game g;
    const std::string main = "local enemies = require('enemies')\nlocal again = require('enemies')\nlocal rules = { state = { a = 0 } }\n"
                             "function rules.tick() state.a = enemies.count + (if enemies == again then 1 else 0) end\nreturn rules\n";
    TEST_CHECK(g.load(Sources{{"enemies", "return { count = 4 }"}, {"main", main}}));
    TEST_CHECK(g.tick() && g.number("state.a") == 5);
    // What a file returns is as fixed as the rest
    TEST_CHECK(!g.load(Sources{{"enemies", "local n = 0\nreturn { next = function() n += 1 return n end }"}, {"main", main}}));
    TEST_CHECK(contains(g.rules.error(), "enemies.luau:2: 'n' is changed"));
    TEST_CHECK(g.rules.loaded() && g.tick()); // the rules before stay

    // Every mistake with its file and line
    TEST_CHECK(!g.load(Sources{{"enemies", "return {"}, {"main", "local x = = 1\nlocal y = 2\nlocal z = = 3\n"}}));
    bool first = false, other = false;
    for (const Mistake& m : g.rules.mistakes()) {
        first |= m.file == "main.luau" && m.line == 1;
        other |= m.file == "enemies.luau";
    }
    TEST_CHECK(first && other);
    TEST_CHECK(!g.load(Sources{{"enemies", ""}})); // no main
    // One while running
    TEST_CHECK(g.load("local rules = {}\nfunction rules.tick()\n  local a = nil\n  a.b = 1\nend\nreturn rules"));
    TEST_CHECK(!g.tick() && g.rules.error().starts_with("main.luau:4: "));
}

TEST_CASE(rules, players_buttons_and_places) {
    Game g;
    TEST_CHECK(g.load(R"(
local rules = { state = { jumps = 0, held = 0, gems = 0, far = 0 }, player = { seen = 0 } }
function rules.start() for _, place in places("gem") do state.gems += place.x end if #places("none") > 0 then error("?") end end
function rules.tick()
    for p in players() do
        if p.jump then state.held += 1 end
        if pressed(p, "jump") then state.jumps += 1 push(p, 0, 5, 0) end
        if p.action then move(p, 7, 8, 9) p.seen = p.x end
        p.speed = 0.5
        if p.index == 2 then state.far = p.vx + p.moveZ end
    end
end
return rules)"));
    TEST_CHECK(g.number("state.gems") == 5);
    g.players[0].buttons = 1;
    g.players[1].velocity.x = 2;
    g.players[1].moveZ = 0.5f;
    TEST_CHECK(g.tick() && g.rules.changes()[0].push.y == 5 && g.rules.changes()[1].push.y == 0);
    TEST_CHECK(g.tick() && g.rules.changes()[0].push.y == 0);
    TEST_CHECK(g.number("state.held") == 2 && g.number("state.jumps") == 1 && g.number("state.far") == 2.5);
    g.players[1].buttons = 2;
    TEST_CHECK(g.tick() && g.rules.changes()[1].moved && g.rules.changes()[1].position.z == 9 && !g.rules.changes()[0].moved);
    TEST_CHECK(g.number("player.1.seen") == 7 && g.rules.playerSpeed(g.cells.data(), 0) == 0.5f);
}

TEST_CASE(rules, hits_know_players_and_things) {
    Game g;
    physics::BodyDesc d;
    d.motion = physics::Motion::Kinematic;
    d.position = {10, 1, 0};
    TEST_CHECK(g.load(R"(
local rules = { hitSpeed = 1, state = { player = 0, level = 0, ray = 0, height = 0 }, events = { "Hit" } }
rules.things = { rock = { max = 4, size = 1, body = "ball" } }
function rules.start() spawn("rock", { x = 10, y = 4 }) spawn("rock", { x = 0, y = 4 }) end
function rules.tick()
    for _, hit in hits() do
        local p = if kind(hit.a) == "player" then hit.a elseif kind(hit.b) == "player" then hit.b else nil
        if p then state.player = p.index emit("Hit", p, hit.speed) else state.level += 1 end
    end
    for p in players() do
        local far, who = ray(10, 1, 5, 0, 0, -10)
        if who == p then state.ray = far end
    end
    for rock in things("rock") do state.height = math.max(state.height, rock.y) end
end
return rules)") == true);
    g.players[0].body = g.physics.createCapsule(0.5f, 0.5f, d);
    bool event = false;
    for (u32 t = 0; t < 60; ++t) {
        const bool ok = g.tick();
        if (!ok && t < 1) std::printf("  %s\n", g.rules.error().c_str());
        for (const Event& e : g.rules.events()) {
            event = true;
            const reflect::View v = g.rules.view(e);
            TEST_CHECK(reflect::formatScalar(*v.type->field("kind")->value, static_cast<const u8*>(v.data) + v.type->field("kind")->offset) == "Hit");
            TEST_CHECK(e.player == 0 && e.strength > 1);
        }
    }
    TEST_CHECK(event && g.number("state.player") == 1 && g.number("state.level") >= 1);
    TEST_CHECK(g.number("state.ray") > 4 && g.number("state.ray") < 5);
}

TEST_CASE(rules, change_while_playing) {
    Game g;
    const std::string a = "local rules = { state = { score = 0, mode = { 'x', 'y' } }, player = { hp = 3 } }\n"
                          "rules.things = { box = { max = 4, size = 1, body = 'box', fields = { v = 0 } }, old = { max = 2, body = 'ball' } }\n"
                          "function rules.start() spawn('box', { x = 2, v = 7 }) spawn('old') end\n"
                          "function rules.tick() state.score += 1 state.mode = 'y' end\nreturn rules";
    TEST_CHECK(g.load(a));
    for (int i = 0; i < 5; ++i) TEST_CHECK(g.tick());
    const u32 bodies = g.physics.bodyCount();
    TEST_CHECK(!g.rules.reload({{"main", "return 5 5"}}, g.cells.data())); // a mistake: the game goes on as it was
    TEST_CHECK(g.tick() && g.number("state.score") == 6);
    const std::string b = "local rules = { state = { extra = 9, mode = { 'x', 'y' }, score = 0 }, player = { hp = 3, mana = 5 } }\n"
                          "rules.things = { another = { max = 2 }, box = { max = 4, size = 2, body = 'box', fields = { w = 1, v = 0 } } }\n"
                          "function rules.tick() state.score += 100 for b in things('box') do state.extra = b.v + b.w + b.x end end\nreturn rules";
    TEST_CHECK(g.rules.reload({{"main", b}}, g.cells.data()));
    TEST_CHECK(g.physics.bodyCount() == bodies - 1); // `old` and its body are gone, the box has a new one
    TEST_CHECK(g.tick() && g.number("state.score") == 106 && g.number("state.mode") == 1 && g.number("player.1.mana") == 5);
    TEST_CHECK(g.number("state.extra") > 9.9 && g.number("state.extra") < 10.1);
    std::vector<ThingView> things;
    g.rules.things(g.cells.data(), things);
    TEST_CHECK(things.size() == 1 && g.rules.kinds()[things[0].kind].name == "box");
}

// What a game's drawing goes by to play animations: who an event is about, and the script's own fields of players and things
TEST_CASE(rules, for_the_drawing) {
    Game g;
    TEST_CHECK(g.load("local rules = { player = { down = false, hp = 3 }, events = { 'Bite', 'Wave' } }\n"
                      "rules.things = { slime = { max = 4, size = 1, model = 'models/slime.glb', animation = 'slime', body = 'box', fields = { angry = false, mood = { 'calm', 'mad' } } } }\n"
                      "function rules.start() spawn('slime') spawn('slime', { x = 4, angry = true, mood = 'mad' }) end\n"
                      "function rules.tick() for p in players() do if p.index == 2 then p.down = true emit('Wave', p) end end\n"
                      "  for s in things('slime') do if s.angry then emit('Bite', s) end end emit('Bite') end\nreturn rules"));
    TEST_CHECK(g.tick() && g.tick()); // what start() made is visited from the next tick
    TEST_CHECK(g.rules.kinds()[0].animation == "slime");
    std::vector<ThingView> things;
    g.rules.things(g.cells.data(), things);
    const std::vector<Event>& events = g.rules.events();
    TEST_CHECK(things.size() == 2 && events.size() == 3);
    if (things.size() != 2 || events.size() != 3) return;
    TEST_CHECK(events[0].player == 1 && events[0].thingKind == -1 && events[1].player == -1 && events[1].thingKind == 0 && events[1].thingSlot == things[1].slot &&
               events[1].thingGeneration == things[1].generation && events[2].player == -1 && events[2].thingKind == -1);
    Rules::Values values;
    g.rules.playerValues(g.cells.data(), 1, values);
    TEST_CHECK(values == (Rules::Values{{"down", 1.0}, {"hp", 3.0}}));
    g.rules.thingValues(g.cells.data(), things[1], values);
    TEST_CHECK(values == (Rules::Values{{"angry", 1.0}, {"mood", 1.0}}));
}

// A text for the screen only reads, and too much work there ends the text, not the game
TEST_CASE(rules, hud_cannot_change_the_game) {
    Game g;
    TEST_CHECK(g.load("local rules = { state = { a = 1 }, player = { n = 2 } }\nfunction rules.tick() end\n"
                      "function rules.hud(p) return `a {state.a} n {p.n} #{p.index}` end\nreturn rules"));
    TEST_CHECK(g.rules.hud(g.cells.data(), g.players, 2, 1) == "a 1 n 2 #2");
    TEST_CHECK(g.load("local rules = { state = { a = 1 } }\nfunction rules.tick() end\nfunction rules.hud(p) state.a = 2 return 'x' end\nreturn rules"));
    const std::vector<u64> before = g.cells;
    TEST_CHECK(contains(g.rules.hud(g.cells.data(), g.players, 2, 0), "only read") && g.cells == before);
    TEST_CHECK(g.load("local rules = {}\nfunction rules.tick() end\nfunction rules.hud(p) local t = {} while true do t[#t + 1] = { 1 } end end\nreturn rules",
                      {.steps = 2000000000, .memoryBytes = 8u << 20}));
    TEST_CHECK(contains(g.rules.hud(g.cells.data(), g.players, 2, 0), "memory"));
    TEST_CHECK(!g.rules.dead() && g.tick());
}

#endif
