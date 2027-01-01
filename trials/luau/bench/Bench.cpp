// Runs the Luau rules without the engine, on any system: same-result hashes, the C++ twin, hostile scripts, speed.
//   luau_bench <main.luau> hash [ticks]      one hash for the whole run (compare between systems)
//   luau_bench <main.luau> twin              every tick equal to the C++ rules?
//   luau_bench <main.luau> hostile           scripts that try to break out or get out of step
//   luau_bench <main.luau> speed             microseconds per tick, Luau and C++, 64 and 1000 enemies
#include "NativeRules.h"

#include <chrono>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <memory>
#include <sstream>
#include <vector>

using namespace luaurules;
static constexpr uint32_t kCells = 16384;

static std::string read(const char* path) {
    std::ifstream f(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(f), {}};
}
static std::string replaced(std::string s, const std::string& a, const std::string& b) {
    const size_t at = s.find(a);
    if (at == std::string::npos) std::printf("BENCH ERROR: '%s' not found\n", a.c_str()), std::exit(1);
    return s.replace(at, a.size(), b);
}

// Players that fetch embers badly: smooth paths through the arena, made only of operations that are equal everywhere
static void movePlayers(PlayerView* p, uint32_t n, uint32_t tick) {
    for (uint32_t i = 0; i < n; ++i) {
        const float a = float(tick % 6283) * 0.01f * (1.0f + 0.13f * float(i)) + float(i);
        const float r = 9.0f + 8.5f * mealkit::detSin(float(tick % 3000) * 0.021f + float(i) * 2.0f);
        p[i].connected = !(i == 3 && tick / 700 % 3 == 1); // one leaves and comes back
        p[i].alive = p[i].connected;
        p[i].x = mealkit::detCos(a) * r;
        p[i].z = mealkit::detSin(a) * r;
        p[i].y = 0.9;
        p[i].action = tick % 50 == i;
    }
}

// Everything that could differ between systems, in one script
static const char* const kTorture = R"(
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

static uint64_t mix(uint64_t h, uint64_t v) {
    h = (h ^ v) * 0x9E3779B97F4A7C15ull;
    return h ^ (h >> 32);
}

static int runHash(const std::string& source, uint32_t ticks) {
    RulesVm vm;
    if (!vm.load(source, "main.luau", kCells)) return std::printf("load failed: %s\n", vm.error().c_str()), 1;
    std::vector<uint64_t> cells(kCells);
    PlayerView p[4];
    movePlayers(p, 4, 0);
    vm.start(cells.data(), 1234, p, 4);
    uint64_t h = 0, events = 0;
    for (uint32_t t = 0; t < ticks; ++t) {
        movePlayers(p, 4, t);
        if (!vm.tick(cells.data(), p, 4, t, 1.0 / 30)) return std::printf("tick %u: %s\n", t, vm.error().c_str()), 1;
        for (uint32_t i = 1; i < vm.cellsUsed(); ++i) h = mix(h, cells[i]); // [0] is the hash of the source
        h = mix(h, vm.stepsLastTick());
        for (const Event& e : vm.events()) h = mix(h, e.kind), ++events;
    }
    std::printf("HASH %016llx ticks=%u events=%llu\n", (unsigned long long)h, ticks, (unsigned long long)events);
    return 0;
}

template <class G>
static bool same(const RulesVm& vm, const uint64_t* cells, const G& g, std::string& why) {
    const auto check = [&](const std::string& name, double a) {
        const double b = vm.number(cells, name.c_str());
        if (std::memcmp(&a, &b, 8) == 0) return true;
        char t[160];
        std::snprintf(t, sizeof t, "%s: C++ %.17g, Luau %.17g", name.c_str(), a, b);
        why = t;
        return false;
    };
    if (!check("state.phase", g.phase) || !check("state.timer", g.timer) || !check("state.fire", g.fire) || !check("state.wave", g.wave) ||
        !check("state.emberTimer", g.emberTimer) || !check("state.shadeTimer", g.shadeTimer)) return false;
    for (int i = 0; i < 4; ++i) {
        const std::string n = "player." + std::to_string(i) + ".";
        const native::Player& p = g.players[i];
        if (!check(n + "hearts", p.hearts) || !check(n + "embers", p.embers) || !check(n + "score", p.score) || !check(n + "safe", p.safe) ||
            !check(n + "help", p.help) || !check(n + "speed", p.speed) || !check(n + "down", p.down)) return false;
    }
    std::vector<ThingView> things;
    vm.things(cells, things);
    size_t at = 0, total = 0;
    const auto pool = [&](const auto& items, uint32_t kind) {
        uint32_t slot = 0;
        for (const auto& t : items) {
            if (t.status != native::Free) {
                ++total;
                while (at < things.size() && things[at].kind != kind) ++at;
                if (at >= things.size() || things[at].slot != slot || things[at].generation != t.gen || things[at].x != t.x || things[at].z != t.z)
                    return why = "things of kind " + std::to_string(kind) + " differ at slot " + std::to_string(slot), false;
                ++at;
            }
            ++slot;
        }
        return true;
    };
    if (!pool(g.embers, 0) || !pool(g.shades, 2)) return false;
    if (total + 1 != things.size()) return why = "number of things", false;
    return true;
}

static int runTwin(const std::string& source) {
    int won = 0, lost = 0, downs = 0;
    for (uint64_t seed = 1; seed <= 20; ++seed) {
        RulesVm vm;
        const bool easy = seed % 2 == 0; // a slow fire and harmless enemies, so that games are won too
        if (!vm.load(easy ? replaced(replaced(source, "(1.2 + 0.1 * state.wave)", "(0.3 + 0 * state.wave)"), "p.hearts -= 1", "p.hearts -= 0") : source, "main.luau", kCells)) return std::printf("%s\n", vm.error().c_str()), 1;
        std::vector<uint64_t> cells(kCells);
        auto g = std::make_unique<native::Game<24, 64>>();
        if (easy) g->drain = 0.3, g->drainWave = g->harm = 0;
        PlayerView p[4];
        movePlayers(p, 4, 0);
        vm.start(cells.data(), seed, p, 4);
        g->start(seed, p, 4);
        for (uint32_t t = 0; t < 5000; ++t) {
            movePlayers(p, 4, t + uint32_t(seed) * 777);
            if (!vm.tick(cells.data(), p, 4, t, 1.0 / 30)) return std::printf("tick %u: %s\n", t, vm.error().c_str()), 1;
            g->tick(p, 4, 1.0 / 30);
            for (const Event& e : vm.events()) won += vm.eventNames()[e.kind] == "Won", lost += vm.eventNames()[e.kind] == "Lost", downs += vm.eventNames()[e.kind] == "Down";
            std::string why;
            if (!same(vm, cells.data(), *g, why)) return std::printf("TWIN differs: seed %llu tick %u %s\n", (unsigned long long)seed, t, why.c_str()), 1;
        }
    }
    std::printf("TWIN ok: 20 games of 5000 ticks equal bit for bit (won %d, lost %d, players down %d)\n", won, lost, downs);
    return 0;
}

static int runHostile() {
    struct Case { const char* what; const char* body; const char* expect; }; // expect: part of the error, "" = must run fine
    const std::string head = "local rules = {}\nrules.state = { a = 0, b = true }\nrules.things = { t = { max = 8 } }\n";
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
    };
    int bad = 0;
    for (const Case& c : cases) {
        RulesVm vm;
        Limits limits;
        limits.memoryBytes = 16u << 20;
        limits.watchdogSeconds = 0.5;
        std::vector<uint64_t> cells(256);
        PlayerView p[1];
        const auto begin = std::chrono::steady_clock::now();
        bool ok = vm.load(head + c.body + "\nreturn rules\n", "mod.luau", 256, limits);
        if (ok) {
            vm.start(cells.data(), 1, p, 1);
            for (uint32_t t = 0; t < 3 && ok; ++t) ok = vm.tick(cells.data(), p, 1, t, 1.0 / 30);
        }
        const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count();
        const bool good = (*c.expect ? !ok && vm.error().find(c.expect) != std::string::npos : true) && seconds < 3;
        bad += !good;
        std::printf("%s %-22s %5.2f s  %s\n", good ? "ok  " : "FAIL", c.what, seconds, ok ? "ran" : vm.error().substr(0, 170).c_str());
    }
    std::printf("HOSTILE %s\n", bad ? "FAILED" : "ok");
    return bad != 0;
}

template <class F>
static double microseconds(uint32_t ticks, F&& f) {
    const auto begin = std::chrono::steady_clock::now();
    for (uint32_t t = 0; t < ticks; ++t) f(t);
    return std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - begin).count() / ticks;
}

template <uint32_t Embers, uint32_t Shades>
static void speed(const std::string& source, const char* label, bool crowd, uint32_t ticks) {
    std::vector<PlayerView> views(size_t{ticks} * 4);
    for (uint32_t t = 0; t < ticks; ++t) movePlayers(&views[t * 4], 4, t);
    double best[2] = {1e9, 1e9}, enemies = 0, steps = 0;
    for (int round = 0; round < 3; ++round) {
        RulesVm vm;
        if (!vm.load(source, "main.luau", kCells)) { std::printf("%s\n", vm.error().c_str()); return; }
        std::vector<uint64_t> cells(kCells);
        vm.start(cells.data(), 7, views.data(), 4);
        best[0] = std::min(best[0], microseconds(ticks, [&](uint32_t t) { vm.tick(cells.data(), &views[t * 4], 4, t, 1.0 / 30); }));
        steps = vm.stepsLastTick();
        auto g = std::make_unique<native::Game<Embers, Shades>>();
        if (crowd) g->shadesPerWave = g->shadesCap = 1000, g->drain = g->drainWave = g->feed = g->harm = g->light = 0;
        g->start(7, views.data(), 4);
        best[1] = std::min(best[1], microseconds(ticks, [&](uint32_t t) { g->tick(&views[t * 4], 4, 1.0 / 30); }));
        enemies = 0;
        for (const auto& s : g->shades) enemies += s.status != native::Free;
        std::string why;
        if (!same(vm, cells.data(), *g, why)) std::printf("SPEED: the two games differ: %s\n", why.c_str());
    }
    std::printf("SPEED %-13s Luau %8.1f us  C++ %7.2f us  (%.0fx), %.2f%% of a 30 Hz tick; enemies at the end %.0f, steps %.0f\n", label, best[0], best[1],
                best[0] / best[1], best[0] / 333.33, enemies, steps);
}

static int runSpeed(const std::string& source) {
    speed<24, 64>(source, "the game", false, 20000);
    // The same rules with a crowd that stays: nothing ends the match
    std::string crowd = replaced(source, "shade = { max = 64", "shade = { max = 1000");
    crowd = replaced(crowd, "math.min(2 + state.wave, 10)", "math.min(1000 + state.wave, 1000)");
    crowd = replaced(crowd, "(1.2 + 0.1 * state.wave)", "0");
    crowd = replaced(crowd, "state.fire += 4 * p.embers", "state.fire += 0");
    crowd = replaced(crowd, "p.hearts -= 1", "p.hearts -= 0");
    crowd = replaced(crowd, "shade.z * shade.z < 6.25", "shade.z * shade.z < 0");
    speed<24, 1000>(crowd, "1000 enemies", true, 2000);
    double load = microseconds(50, [&](uint32_t) { RulesVm vm; vm.load(source, "main.luau", kCells); });
    RulesVm vm;
    vm.load(source, "main.luau", kCells);
    std::printf("LOAD a changed file: %.2f ms, memory %zu KB, cells %u\n", load / 1000, vm.memoryUsed() / 1024, vm.cellsUsed());
    return 0;
}

int main(int argc, char** argv) {
    if (argc < 3) return 1;
    const std::string source = read(argv[1]), what = argv[2];
    if (what == "hash") return runHash(source, argc > 3 ? uint32_t(std::atoi(argv[3])) : 20000);
    if (what == "torture") return runHash(kTorture, argc > 3 ? uint32_t(std::atoi(argv[3])) : 5000);
    if (what == "twin") return runTwin(source);
    if (what == "hostile") return runHostile();
    if (what == "speed") return runSpeed(source);
    return 1;
}
