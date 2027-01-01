#include "RulesVm.h"

#include "Luau/Ast.h"
#include "Luau/BytecodeBuilder.h"
#include "Luau/Compiler.h"
#include "Luau/Parser.h"
#include "lua.h"
#include "lualib.h"
#include "mealkit/core/DetMath.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>

namespace luaurules {
namespace {

enum class Type : uint8_t { Number, Bool, Choice };

struct Field {
    std::string name;
    Type type = Type::Number;
    double initial = 0;
    std::vector<std::string> choices; // Type::Choice: the first is the default
    bool engine = false;              // told by the engine each tick, not in the cells
};

struct Kind {
    KindInfo info;
    std::vector<Field> fields; // x, z, then the script's own
    std::vector<int16_t> byAtom;
    uint32_t base = 0;         // first cell; per slot: 1 (generation << 2 | status) + fields
    uint32_t stride() const { return 1 + static_cast<uint32_t>(fields.size()); }
};

enum Header : uint32_t { kHash, kRng, kRngInc, kErrors, kHeaderCells };
enum Status : uint64_t { kFree, kNew, kAlive, kDying };
enum Tag : int { kTagState = 1, kTagPlayer = 2, kTagKind = 8 };
enum EngineField : int { kConnected, kAlivePlayer, kX, kY, kZ, kAction, kIndex, kSpeed, kPlayerBuiltin };

double toDouble(uint64_t v) {
    double d;
    std::memcpy(&d, &v, 8);
    return d;
}
uint64_t toCell(double d) {
    uint64_t v;
    std::memcpy(&v, &d, 8);
    return v;
}

constexpr size_t kMaxKinds = 64;
constexpr uint32_t kMaxThings = 4096;

} // namespace

struct RulesVm::Impl {
    lua_State* L = nullptr;
    Limits limits;
    std::string name;
    uint64_t hash = 0;
    uint32_t cellCount = 0;
    size_t memory = 0;
    bool dead = false;
    std::string deadWhy;

    std::vector<Field> state;  // the match's own values
    std::vector<Field> player; // built-in ones first (EngineField)
    std::vector<int16_t> stateByAtom, playerByAtom;
    uint32_t stateBase = 0, playerBase = 0, playerStride = 0;
    std::vector<Kind> kinds;
    std::vector<KindInfo> kindInfos;
    std::vector<std::string> eventNames;
    std::map<std::string, int16_t> atoms;
    int refStart = LUA_NOREF, refTick = LUA_NOREF, refHud = LUA_NOREF;
    uint32_t used = 0;

    // While a script function runs
    uint64_t* cells = nullptr;
    const PlayerView* players = nullptr;
    uint32_t playerCount = 0, tickNumber = 0;
    bool writable = false, loading = false;
    uint32_t steps = 0;
    std::chrono::steady_clock::time_point started;
    std::vector<Event> events;

    ~Impl() {
        if (L) lua_close(L);
    }

    static void* alloc(void* ud, void* ptr, size_t osize, size_t nsize) {
        Impl& s = *static_cast<Impl*>(ud);
        if (nsize == 0) {
            std::free(ptr);
            s.memory -= osize;
            return nullptr;
        }
        if (nsize > osize && s.memory + (nsize - osize) > s.limits.memoryBytes) {
            s.dead = true; // how much memory is in use differs between systems: never carry on from here
            s.deadWhy = "the rules used more than " + std::to_string(s.limits.memoryBytes >> 20) + " MB of memory";
            return nullptr;
        }
        void* p = std::realloc(ptr, nsize);
        if (p) s.memory += nsize - osize;
        return p;
    }

    int16_t atomOf(const std::string& n) {
        auto [it, added] = atoms.emplace(n, static_cast<int16_t>(atoms.size()));
        return it->second;
    }

    uint64_t& slotCell(const Kind& k, uint32_t slot) const { return cells[k.base + slot * k.stride()]; }
};

namespace {

using Impl = RulesVm::Impl;

Impl& self(lua_State* L) { return *static_cast<Impl*>(lua_callbacks(L)->userdata); }

// Luau calls this at every loop turn and call. Counting them is the same everywhere; the garbage collector's calls (gc >= 0) are not counted
void interrupt(lua_State* L, int gc) {
    if (gc >= 0) return;
    Impl& s = self(L);
    ++s.steps;
    if (s.dead) luaL_error(L, "stopped");
    if (s.steps > s.limits.steps)
        luaL_error(L, "the rules took more than %u steps in one tick (a loop that never ends?)", s.limits.steps);
    if ((s.steps & 255u) == 0) {
        const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - s.started).count();
        if (seconds > s.limits.watchdogSeconds) {
            s.dead = true;
            s.deadWhy = "one tick of the rules took longer than " + std::to_string(s.limits.watchdogSeconds) + " s";
            luaL_error(L, "%s", s.deadWhy.c_str());
        }
    }
}

int16_t atomCallback(lua_State* L, const char* text, size_t length) {
    if (!L) return -1;
    Impl& s = self(L);
    const auto it = s.atoms.find(std::string(text, length));
    if (it != s.atoms.end()) return it->second;
    // While loading, every name in the file gets a number, so a field is found by number later. Texts made while playing don't
    return s.loading && length < 64 && s.atoms.size() < 30000 ? s.atomOf(std::string(text, length)) : int16_t{-1};
}

// ---- Handles: light userdata, tag = which kind of thing, value = slot | generation << 16 (32 bits, the same in a browser)

void pushHandle(lua_State* L, int tag, uint32_t value) { lua_pushlightuserdatatagged(L, reinterpret_cast<void*>(static_cast<uintptr_t>(value)), tag); }
uint32_t handleValue(lua_State* L, int i) { return static_cast<uint32_t>(reinterpret_cast<uintptr_t>(lua_tolightuserdata(L, i))); }
uint32_t handleGeneration(uint64_t status) { return static_cast<uint32_t>(status >> 2) & 0xFFFFu; }

struct Target {
    const std::vector<Field>* fields;
    const std::vector<int16_t>* byAtom;
    uint64_t* first;     // cell of fields[0]
    const char* what;
    uint32_t player = 0; // kTagPlayer
};

Target resolve(lua_State* L, Impl& s) {
    if (!s.cells) luaL_error(L, "the game's state can only be used inside rules.start, rules.tick and rules.hud");
    const int tag = lua_lightuserdatatag(L, 1);
    const uint32_t v = handleValue(L, 1);
    if (tag == kTagState) return {&s.state, &s.stateByAtom, s.cells + s.stateBase, "state"};
    if (tag == kTagPlayer) return {&s.player, &s.playerByAtom, s.cells + s.playerBase + v * s.playerStride, "player", v};
    const Kind& k = s.kinds[static_cast<size_t>(tag - kTagKind)];
    const uint32_t slot = v & 0xFFFFu;
    uint64_t& status = s.slotCell(k, slot);
    if (handleGeneration(status) != v >> 16 || (status & 3u) == kFree) luaL_error(L, "this %s is gone (it was removed)", k.info.name.c_str());
    return {&k.fields, &k.byAtom, &status + 1, k.info.name.c_str()};
}

int fieldIndex(lua_State* L, const Target& t) {
    int atom = -1;
    const char* key = lua_type(L, 2) == LUA_TSTRING ? lua_tostringatom(L, 2, &atom) : nullptr;
    if (!key) luaL_error(L, "%s fields have names", t.what);
    if (atom >= 0 && static_cast<size_t>(atom) < t.byAtom->size()) {
        const int i = (*t.byAtom)[static_cast<size_t>(atom)];
        if (i >= 0) return i;
    }
    std::string known;
    for (const Field& f : *t.fields) known += (known.empty() ? "" : ", ") + f.name;
    luaL_error(L, "%s has no field '%s' (it has: %s)", t.what, key, known.c_str());
}

void pushField(lua_State* L, const Field& f, double v) {
    if (f.type == Type::Bool) lua_pushboolean(L, v != 0);
    else if (f.type == Type::Choice) lua_pushstring(L, f.choices[static_cast<size_t>(v)].c_str());
    else lua_pushnumber(L, v);
}

int handleIndex(lua_State* L) {
    Impl& s = self(L);
    const Target t = resolve(L, s);
    const int i = fieldIndex(L, t);
    const Field& f = (*t.fields)[static_cast<size_t>(i)];
    if (!f.engine) {
        pushField(L, f, toDouble(t.first[i]));
        return 1;
    }
    const PlayerView none;
    const PlayerView& p = t.player < s.playerCount ? s.players[t.player] : none;
    switch (i) {
    case kConnected: lua_pushboolean(L, p.connected); break;
    case kAlivePlayer: lua_pushboolean(L, p.alive); break;
    case kX: lua_pushnumber(L, p.x); break;
    case kY: lua_pushnumber(L, p.y); break;
    case kZ: lua_pushnumber(L, p.z); break;
    case kAction: lua_pushboolean(L, p.action); break;
    default: lua_pushnumber(L, t.player + 1.0); break;
    }
    return 1;
}

double checkValue(lua_State* L, int arg, const Field& f, const char* what) {
    if (f.type == Type::Bool) {
        if (!lua_isboolean(L, arg)) luaL_error(L, "%s.%s is true or false, not a %s", what, f.name.c_str(), luaL_typename(L, arg));
        return lua_toboolean(L, arg) ? 1 : 0;
    }
    if (f.type == Type::Choice) {
        const char* text = lua_type(L, arg) == LUA_TSTRING ? lua_tostring(L, arg) : "";
        for (size_t i = 0; i < f.choices.size(); ++i)
            if (f.choices[i] == text) return static_cast<double>(i);
        std::string known;
        for (const std::string& c : f.choices) known += (known.empty() ? "" : ", ") + c;
        luaL_error(L, "%s.%s can't be '%s' (it is one of: %s)", what, f.name.c_str(), text, known.c_str());
    }
    if (lua_type(L, arg) != LUA_TNUMBER) luaL_error(L, "%s.%s is a number, not a %s", what, f.name.c_str(), luaL_typename(L, arg));
    const double v = lua_tonumber(L, arg);
    // The bits of "not a number" differ between processors, so it must never reach the state
    if (v != v) luaL_error(L, "%s.%s would become 'not a number' (0 divided by 0, or the root of a negative number)", what, f.name.c_str());
    return v;
}

int handleNewIndex(lua_State* L) {
    Impl& s = self(L);
    const Target t = resolve(L, s);
    const int i = fieldIndex(L, t);
    const Field& f = (*t.fields)[static_cast<size_t>(i)];
    if (!s.writable) luaL_error(L, "rules.hud can only read the game's state");
    if (f.engine) luaL_error(L, "%s.%s comes from the engine and can't be changed by the rules", t.what, f.name.c_str());
    t.first[i] = toCell(checkValue(L, 3, f, t.what));
    return 0;
}

// ---- What a script can call

Kind& checkKind(lua_State* L, Impl& s, int arg, int& index) {
    const char* n = luaL_checkstring(L, arg);
    for (size_t i = 0; i < s.kinds.size(); ++i)
        if (s.kinds[i].info.name == n) {
            index = static_cast<int>(i);
            return s.kinds[i];
        }
    luaL_error(L, "there is no kind of thing called '%s' in rules.things", n);
}

void needCells(lua_State* L, const Impl& s, bool write) {
    if (!s.cells) luaL_error(L, "this can only be called inside rules.start or rules.tick");
    if (write && !s.writable) luaL_error(L, "rules.hud can only read the game's state");
}

int nextThing(lua_State* L) { // (kind index, last handle)
    Impl& s = self(L);
    needCells(L, s, false);
    const size_t index = static_cast<size_t>(luaL_checkinteger(L, 1));
    if (index >= s.kinds.size()) luaL_error(L, "bad iterator");
    const Kind& k = s.kinds[index];
    uint32_t slot = lua_islightuserdata(L, 2) ? (handleValue(L, 2) & 0xFFFFu) + 1 : 0;
    for (; slot < k.info.max; ++slot) {
        const uint64_t status = s.slotCell(k, slot);
        if ((status & 3u) != kAlive) continue; // made this tick or removed: not visited (the engine's Pool rule)
        pushHandle(L, kTagKind + static_cast<int>(index), slot | handleGeneration(status) << 16);
        return 1;
    }
    lua_pushnil(L);
    return 1;
}

int fnThings(lua_State* L) {
    int index = 0;
    needCells(L, self(L), false);
    checkKind(L, self(L), 1, index);
    lua_pushcfunction(L, nextThing, "things");
    lua_pushinteger(L, index);
    lua_pushnil(L);
    return 3;
}

int nextPlayer(lua_State* L) {
    Impl& s = self(L);
    needCells(L, s, false);
    uint32_t p = lua_islightuserdata(L, 2) ? handleValue(L, 2) + 1 : 0;
    while (p < s.playerCount && !s.players[p].connected) ++p;
    if (p < s.playerCount) pushHandle(L, kTagPlayer, p);
    else lua_pushnil(L);
    return 1;
}

int fnPlayers(lua_State* L) {
    lua_pushcfunction(L, nextPlayer, "players");
    lua_pushinteger(L, 0);
    lua_pushnil(L);
    return 3;
}

int fnCount(lua_State* L) {
    Impl& s = self(L);
    needCells(L, s, false);
    int index = 0;
    const Kind& k = checkKind(L, s, 1, index);
    int n = 0;
    for (uint32_t i = 0; i < k.info.max; ++i) {
        const uint64_t status = s.slotCell(k, i) & 3u;
        n += status == kAlive || status == kNew;
    }
    lua_pushinteger(L, n);
    return 1;
}

// spawn(kind, {x = , z = , ...}) returns the new thing, or nil when there are already `max` of them
int fnSpawn(lua_State* L) {
    Impl& s = self(L);
    needCells(L, s, true);
    int index = 0;
    Kind& k = checkKind(L, s, 1, index);
    const bool values = !lua_isnoneornil(L, 2);
    if (values) luaL_checktype(L, 2, LUA_TTABLE);
    for (uint32_t slot = 0; slot < k.info.max; ++slot) {
        uint64_t& status = s.slotCell(k, slot);
        if ((status & 3u) != kFree) continue;
        uint64_t* f = &status + 1;
        for (size_t i = 0; i < k.fields.size(); ++i) f[i] = toCell(k.fields[i].initial);
        if (values) {
            lua_pushnil(L);
            while (lua_next(L, 2)) {
                int atom = -1;
                const char* key = lua_type(L, -2) == LUA_TSTRING ? lua_tostringatom(L, -2, &atom) : "?";
                const int i = atom >= 0 && static_cast<size_t>(atom) < k.byAtom.size() ? k.byAtom[static_cast<size_t>(atom)] : -1;
                if (i < 0) luaL_error(L, "%s has no field '%s'", k.info.name.c_str(), key);
                f[i] = toCell(checkValue(L, -1, k.fields[static_cast<size_t>(i)], k.info.name.c_str()));
                lua_pop(L, 1);
            }
        }
        status = (status & ~uint64_t{3}) | kNew;
        pushHandle(L, kTagKind + index, slot | handleGeneration(status) << 16);
        return 1;
    }
    lua_pushnil(L);
    return 1;
}

int fnRemove(lua_State* L) {
    Impl& s = self(L);
    needCells(L, s, true);
    if (!lua_islightuserdata(L, 1) || lua_lightuserdatatag(L, 1) < kTagKind) luaL_error(L, "remove() takes a thing");
    resolve(L, s);
    const Kind& k = s.kinds[static_cast<size_t>(lua_lightuserdatatag(L, 1) - kTagKind)];
    uint64_t& status = s.slotCell(k, handleValue(L, 1) & 0xFFFFu);
    status = (status & ~uint64_t{3}) | kDying;
    return 0;
}

int fnEmit(lua_State* L) { // emit("Pickup", thing or player)
    Impl& s = self(L);
    needCells(L, s, true);
    const char* n = luaL_checkstring(L, 1);
    const auto it = std::find(s.eventNames.begin(), s.eventNames.end(), n);
    if (it == s.eventNames.end()) luaL_error(L, "there is no event called '%s' in rules.events", n);
    Event e;
    e.kind = static_cast<uint32_t>(it - s.eventNames.begin());
    if (lua_islightuserdata(L, 2)) {
        const int tag = lua_lightuserdatatag(L, 2);
        const uint32_t v = handleValue(L, 2);
        if (tag == kTagPlayer && v < s.playerCount) {
            e.player = static_cast<int32_t>(v);
            e.x = s.players[v].x, e.z = s.players[v].z;
        } else if (tag >= kTagKind) {
            const uint64_t* f = &s.slotCell(s.kinds[static_cast<size_t>(tag - kTagKind)], v & 0xFFFFu) + 1;
            e.x = toDouble(f[0]), e.z = toDouble(f[1]);
        }
    }
    if (s.events.size() < 64) s.events.push_back(e);
    return 0;
}

uint32_t pcg(uint64_t* cells) { // the engine's Pcg32 (mealkit/core/Random.h), kept in the state
    const uint64_t old = cells[kRng];
    cells[kRng] = old * 6364136223846793005ull + cells[kRngInc];
    const uint32_t x = static_cast<uint32_t>(((old >> 18u) ^ old) >> 27u), r = static_cast<uint32_t>(old >> 59u);
    return (x >> r) | (x << ((32u - r) & 31u));
}

int fnRandom(lua_State* L) { // random() in [0, 1), random(low, high)
    Impl& s = self(L);
    needCells(L, s, true);
    const double v = (pcg(s.cells) >> 8) * (1.0 / 16777216.0);
    if (lua_isnoneornil(L, 1)) lua_pushnumber(L, v);
    else {
        const double lo = luaL_checknumber(L, 1), hi = luaL_checknumber(L, 2);
        lua_pushnumber(L, lo + (hi - lo) * v);
    }
    return 1;
}

int fnTostring(lua_State* L) {
    const int t = lua_type(L, 1);
    if (t != LUA_TNUMBER && t != LUA_TSTRING && t != LUA_TBOOLEAN && t != LUA_TNIL) lua_pushstring(L, luaL_typename(L, 1));
    else luaL_tolstring(L, 1, nullptr);
    return 1;
}

int fnPrint(lua_State* L) {
    std::string line;
    for (int i = 1; i <= lua_gettop(L); ++i) {
        line += (i > 1 ? " " : "") + std::string(luaL_tolstring(L, i, nullptr));
        lua_pop(L, 1);
    }
    std::fprintf(stderr, "[rules] %.400s\n", line.c_str());
    return 0;
}

int fnSin(lua_State* L) { return lua_pushnumber(L, mealkit::detSin(static_cast<float>(luaL_checknumber(L, 1)))), 1; }
int fnCos(lua_State* L) { return lua_pushnumber(L, mealkit::detCos(static_cast<float>(luaL_checknumber(L, 1)))), 1; }
int fnAtan2(lua_State* L) {
    return lua_pushnumber(L, mealkit::detAtan2(static_cast<float>(luaL_checknumber(L, 1)), static_cast<float>(luaL_checknumber(L, 2)))), 1;
}

// Everything a script sees is on these lists. Left out on purpose: anything that reads the PC (files, time, memory), keeps state between
// ticks (coroutines, buffers, metatables), or may give other bits on another system (the C library's exp, log, tan)
constexpr const char* kBase[] = {"assert", "error", "ipairs", "next", "pairs", "select", "tonumber", "type", "typeof", "unpack"};
constexpr const char* kMath[] = {"abs", "ceil", "clamp", "floor", "fmod", "huge", "lerp", "map", "max", "min", "modf", "pi", "round", "sign", "sqrt"};
constexpr const char* kTable[] = {"clear", "clone", "concat", "create", "find", "freeze", "insert", "isfrozen", "maxn", "move", "pack", "remove", "sort", "unpack"};
constexpr const char* kString[] = {"byte", "char", "find", "format", "len", "lower", "rep", "reverse", "split", "sub", "upper"};
const char* const kDisabledBuiltins[] = {"math.sin", "math.cos", "math.atan2", "math.tan", "math.pow", "math.exp", "math.log", "math.log10",
                                         "math.asin", "math.acos", "math.atan", "math.sinh", "math.cosh", "math.tanh", "math.ldexp",
                                         "math.frexp", "math.noise", "tostring", nullptr};

template <size_t N>
void keepOnly(lua_State* L, const char* library, const char* const (&names)[N]) { // the library's table becomes a new one with these entries
    lua_getglobal(L, library);
    lua_newtable(L);
    for (const char* n : names) {
        lua_getfield(L, -2, n);
        lua_setfield(L, -2, n);
    }
    lua_remove(L, -2);
}

void openLibraries(lua_State* L) {
    const std::pair<const char*, lua_CFunction> libs[] = {{"", luaopen_base}, {LUA_TABLIBNAME, luaopen_table}, {LUA_STRLIBNAME, luaopen_string},
                                                          {LUA_MATHLIBNAME, luaopen_math}, {LUA_BITLIBNAME, luaopen_bit32}};
    for (const auto& [n, open] : libs) {
        lua_pushcfunction(L, open, n);
        lua_pushstring(L, n);
        lua_call(L, 1, 0);
    }
    lua_newtable(L); // the new globals
    for (const char* n : kBase) {
        lua_getglobal(L, n);
        lua_setfield(L, -2, n);
    }
    keepOnly(L, "table", kTable);
    lua_setfield(L, -2, "table");
    keepOnly(L, "string", kString);
    lua_pushstring(L, ""); // ("x"):upper() goes through the metatable of strings: the short list there too
    lua_getmetatable(L, -1);
    lua_pushvalue(L, -3);
    lua_setfield(L, -2, "__index");
    lua_setreadonly(L, -1, true);
    lua_pop(L, 2);
    lua_setfield(L, -2, "string");
    keepOnly(L, "math", kMath);
    const luaL_Reg math[] = {{"sin", fnSin}, {"cos", fnCos}, {"atan2", fnAtan2}};
    for (const luaL_Reg& f : math) {
        lua_pushcfunction(L, f.func, f.name);
        lua_setfield(L, -2, f.name);
    }
    lua_setfield(L, -2, "math");
    lua_getglobal(L, "bit32");
    lua_setfield(L, -2, "bit32");
    const luaL_Reg own[] = {{"things", fnThings}, {"players", fnPlayers}, {"count", fnCount}, {"spawn", fnSpawn}, {"remove", fnRemove},
                            {"emit", fnEmit}, {"random", fnRandom}, {"tostring", fnTostring}, {"print", fnPrint}};
    for (const luaL_Reg& f : own) {
        lua_pushcfunction(L, f.func, f.name);
        lua_setfield(L, -2, f.name);
    }
    pushHandle(L, kTagState, 0);
    lua_setfield(L, -2, "state");

    pushHandle(L, kTagState, 0); // the metatable all handles share
    lua_newtable(L);
    lua_pushcfunction(L, handleIndex, "index");
    lua_setfield(L, -2, "__index");
    lua_pushcfunction(L, handleNewIndex, "newindex");
    lua_setfield(L, -2, "__newindex");
    lua_setreadonly(L, -1, true);
    lua_setmetatable(L, -2);
    lua_pop(L, 1);

    lua_replace(L, LUA_GLOBALSINDEX);
}

// ---- Refusing scripts that remember things by themselves

struct HiddenStateCheck : Luau::AstVisitor {
    std::vector<std::pair<int, std::string>> errors;
    std::set<int> writers; // lines of functions that change a variable of the function around them
    std::vector<int> stack;        // lines of the functions around; stack[0] has function depth 1

    void target(Luau::AstExpr* e) {
        const Luau::AstExprLocal* l = e->as<Luau::AstExprLocal>();
        if (!l || !l->upvalue) return;
        if (l->local->functionDepth == 0)
            errors.emplace_back(e->location.begin.line + 1, "'" + std::string(l->local->name.value) +
                                "' is changed inside a function, but only values in rules.state, rules.player and rules.things are kept and "
                                "shared with the other players. Declare it in rules.state");
        else writers.insert(stack.begin() + static_cast<std::ptrdiff_t>(l->local->functionDepth), stack.end()); // the functions inside the one it belongs to
    }
    bool visit(Luau::AstStatAssign* n) override {
        for (Luau::AstExpr* e : n->vars) target(e);
        return true;
    }
    bool visit(Luau::AstStatCompoundAssign* n) override {
        target(n->var);
        return true;
    }
    bool visit(Luau::AstStatFunction* n) override {
        target(n->name);
        return true;
    }
    bool visit(Luau::AstExprFunction* n) override {
        stack.push_back(static_cast<int>(n->location.begin.line) + 1);
        n->body->visit(this);
        stack.pop_back();
        return false;
    }
};

// Makes every table the script can still reach read-only, and finds functions that could remember something
struct Freezer {
    lua_State* L;
    const std::set<int>& writers;
    std::set<const void*> seen;
    std::string error;

    void value(int depth) { // the value at the top of the stack; leaves it there
        if (!lua_istable(L, -1) && !lua_isLfunction(L, -1)) return;
        if (!seen.insert(lua_topointer(L, -1)).second) return;
        if (depth > 150 || !lua_checkstack(L, 8)) {
            error = "tables are nested too deep";
            return;
        }
        if (lua_istable(L, -1)) {
            const int t = lua_gettop(L);
            lua_pushnil(L);
            while (lua_next(L, t)) {
                value(depth + 1);
                lua_pop(L, 1);
            }
            lua_setreadonly(L, t, true);
            return;
        }
        lua_Debug ar = {};
        lua_pushvalue(L, -1);
        lua_getinfo(L, -1, "s", &ar);
        lua_pop(L, 1);
        if (writers.count(ar.linedefined))
            error = "line " + std::to_string(ar.linedefined) + ": this function keeps a changing variable between ticks, which the other players wouldn't have. Declare it in rules.state";
        for (int i = 1; lua_getupvalue(L, -1, i); ++i) {
            value(depth + 1);
            lua_pop(L, 1);
        }
    }
};

uint32_t parseColor(const char* t) {
    const unsigned long v = std::strtoul(*t == '#' ? t + 1 : t, nullptr, 16);
    return static_cast<uint32_t>((v >> 16 & 255) | (v & 0xFF00) | (v & 255) << 16 | 0xFF000000u);
}

// The fields of a {name = default} table at the top of the stack, sorted by name (the file's order isn't kept by tables)
bool readFields(lua_State* L, std::vector<Field>& out, const std::string& where, std::string& error) {
    std::vector<Field> own;
    lua_pushnil(L);
    while (lua_next(L, -2)) {
        Field f;
        if (lua_type(L, -2) != LUA_TSTRING) return error = where + ": fields need names", false;
        f.name = lua_tostring(L, -2);
        for (const Field& e : out)
            if (e.name == f.name) return error = where + "." + f.name + " is a built-in field", false;
        if (lua_isboolean(L, -1)) f.type = Type::Bool, f.initial = lua_toboolean(L, -1);
        else if (lua_type(L, -1) == LUA_TNUMBER) f.initial = lua_tonumber(L, -1);
        else if (lua_istable(L, -1)) {
            f.type = Type::Choice;
            for (int i = 1;; ++i) {
                lua_rawgeti(L, -1, i);
                const bool text = lua_type(L, -1) == LUA_TSTRING;
                if (text) f.choices.push_back(lua_tostring(L, -1));
                lua_pop(L, 1);
                if (!text) break;
            }
            if (f.choices.empty()) return error = where + "." + f.name + ": a list of names is expected, like {\"waiting\", \"playing\"}", false;
        } else return error = where + "." + f.name + " must start as a number, true/false or a list of names", false;
        if (f.initial != f.initial) return error = where + "." + f.name + " is not a number", false;
        own.push_back(std::move(f));
        lua_pop(L, 1);
    }
    std::sort(own.begin(), own.end(), [](const Field& a, const Field& b) { return a.name < b.name; });
    out.insert(out.end(), own.begin(), own.end());
    return true;
}

void mapAtoms(Impl& s, const std::vector<Field>& fields, std::vector<int16_t>& byAtom) {
    for (size_t i = 0; i < fields.size(); ++i) {
        const size_t a = static_cast<size_t>(s.atomOf(fields[i].name));
        if (byAtom.size() <= a) byAtom.resize(a + 1, -1);
        byAtom[a] = static_cast<int16_t>(i);
    }
}

bool readDeclarations(Impl& s, std::string& error) { // the rules table is at the top of the stack
    lua_State* L = s.L;
    const int rules = lua_gettop(L);
    lua_getfield(L, rules, "state");
    if (lua_istable(L, -1) && !readFields(L, s.state, "rules.state", error)) return false;
    lua_settop(L, rules);

    for (const char* n : {"connected", "alive", "x", "y", "z", "action", "index"}) {
        Field f;
        f.name = n;
        f.engine = true;
        s.player.push_back(f);
    }
    Field speed;
    speed.name = "speed";
    speed.initial = 1;
    s.player.push_back(speed);
    lua_getfield(L, rules, "player");
    if (lua_istable(L, -1) && !readFields(L, s.player, "rules.player", error)) return false;
    lua_settop(L, rules);

    lua_getfield(L, rules, "things");
    if (lua_istable(L, -1)) {
        lua_pushnil(L);
        while (lua_next(L, -2)) {
            Kind k;
            if (lua_type(L, -2) != LUA_TSTRING || !lua_istable(L, -1)) return error = "rules.things: write name = { max = ... }", false;
            k.info.name = lua_tostring(L, -2);
            lua_getfield(L, -1, "max");
            const double max = lua_tonumber(L, -1);
            if (!(max >= 1 && max <= kMaxThings)) return error = "rules.things." + k.info.name + ": max must be 1 to " + std::to_string(kMaxThings), false;
            k.info.max = static_cast<uint32_t>(max);
            lua_getfield(L, -2, "size");
            if (lua_isnumber(L, -1)) k.info.size = static_cast<float>(lua_tonumber(L, -1));
            lua_getfield(L, -3, "color");
            if (lua_isstring(L, -1)) k.info.color = parseColor(lua_tostring(L, -1));
            lua_pop(L, 3);
            for (const char* n : {"x", "z"}) {
                Field f;
                f.name = n;
                k.fields.push_back(f);
            }
            lua_getfield(L, -1, "fields");
            if (lua_istable(L, -1) && !readFields(L, k.fields, k.info.name, error)) return false;
            lua_pop(L, 2);
            s.kinds.push_back(std::move(k));
        }
        if (s.kinds.size() > kMaxKinds) return error = "too many kinds in rules.things", false;
        std::sort(s.kinds.begin(), s.kinds.end(), [](const Kind& a, const Kind& b) { return a.info.name < b.info.name; });
    }
    lua_settop(L, rules);

    lua_getfield(L, rules, "events");
    if (lua_istable(L, -1))
        for (int i = 1;; ++i) {
            lua_rawgeti(L, -1, i);
            if (lua_type(L, -1) != LUA_TSTRING) break;
            s.eventNames.push_back(lua_tostring(L, -1));
            lua_pop(L, 1);
        }
    lua_settop(L, rules);

    uint64_t at = kHeaderCells;
    s.stateBase = static_cast<uint32_t>(at);
    at += s.state.size();
    s.playerBase = static_cast<uint32_t>(at);
    s.playerStride = static_cast<uint32_t>(s.player.size());
    at += uint64_t{s.playerStride} * kMaxPlayers;
    for (Kind& k : s.kinds) {
        k.base = static_cast<uint32_t>(at);
        at += uint64_t{k.stride()} * k.info.max;
        s.kindInfos.push_back(k.info);
    }
    if (at > s.cellCount)
        return error = "the rules declare " + std::to_string(at) + " values, there is room for " + std::to_string(s.cellCount), false;
    s.used = static_cast<uint32_t>(at);
    mapAtoms(s, s.state, s.stateByAtom);
    mapAtoms(s, s.player, s.playerByAtom);
    for (Kind& k : s.kinds) mapAtoms(s, k.fields, k.byAtom);

    const std::pair<const char*, int*> functions[] = {{"start", &s.refStart}, {"tick", &s.refTick}, {"hud", &s.refHud}};
    for (const auto& [n, ref] : functions) {
        lua_getfield(L, rules, n);
        if (lua_isfunction(L, -1)) *ref = lua_ref(L, -1);
        lua_pop(L, 1);
    }
    if (s.refTick == LUA_NOREF) return error = "the rules need a function rules.tick(dt)", false;
    return true;
}

// Runs the function at the top of the stack below its arguments
bool call(Impl& s, int args, int results, std::string& error) {
    s.steps = 0;
    s.started = std::chrono::steady_clock::now();
    if (lua_pcall(s.L, args, results, 0) == LUA_OK) return true;
    const char* text = lua_tostring(s.L, -1);
    error = s.dead ? s.deadWhy : text ? text : "unknown error";
    if (error.find("readonly table") != std::string::npos)
        error += " (tables made outside the functions are fixed; what changes during the game goes into rules.state)";
    lua_pop(s.L, 1);
    return false;
}

void endTick(Impl& s) { // new things are visited from the next tick, removed ones free their place
    for (const Kind& k : s.kinds)
        for (uint32_t slot = 0; slot < k.info.max; ++slot) {
            uint64_t& c = s.slotCell(k, slot);
            if ((c & 3u) == kNew) c = (c & ~uint64_t{3}) | kAlive;
            else if ((c & 3u) == kDying) {
                c = (static_cast<uint64_t>((handleGeneration(c) + 1) & 0xFFFFu) << 2) | kFree;
                for (size_t i = 1; i < k.stride(); ++i) (&c)[i] = 0;
            }
        }
}

} // namespace

RulesVm::~RulesVm() { delete m; }

bool RulesVm::load(const std::string& source, const std::string& name, uint32_t cellCount, const Limits& limits) {
    m_error.clear();
    std::string bytecode;
    HiddenStateCheck check;
    try {
        Luau::Allocator allocator;
        Luau::AstNameTable names(allocator);
        Luau::ParseResult parsed = Luau::Parser::parse(source.c_str(), source.size(), names, allocator, {});
        if (!parsed.errors.empty()) {
            const Luau::ParseError& e = parsed.errors.front();
            m_error = name + ":" + std::to_string(e.getLocation().begin.line + 1) + ": " + e.what();
            return false;
        }
        parsed.root->visit(&check);
        if (!check.errors.empty()) {
            m_error = name + ":" + std::to_string(check.errors.front().first) + ": " + check.errors.front().second;
            return false;
        }
        Luau::CompileOptions options;
        options.optimizationLevel = 1;
        options.disabledBuiltins = kDisabledBuiltins;
        parsed.hotcomments.clear(); // --!optimize in the file must not change how steps are counted
        Luau::BytecodeBuilder builder;
        Luau::compileOrThrow(builder, parsed, names, options);
        bytecode = builder.getBytecode();
    } catch (const Luau::CompileError& e) {
        m_error = name + ":" + std::to_string(e.getLocation().begin.line + 1) + ": " + e.what();
        return false;
    } catch (const std::exception& e) {
        m_error = name + ": " + e.what();
        return false;
    }

    auto* s = new Impl;
    s->limits = limits;
    s->name = name;
    s->cellCount = cellCount;
    s->hash = 14695981039346656037ull;
    for (unsigned char c : source)
        if (c != '\r') s->hash = (s->hash ^ c) * 1099511628211ull;
    s->L = lua_newstate(Impl::alloc, s);
    s->loading = true;
    lua_State* L = s->L;
    lua_callbacks(L)->userdata = s;
    lua_callbacks(L)->interrupt = interrupt;
    lua_callbacks(L)->useratom = atomCallback;
    openLibraries(L);
    bool ok = luau_load(L, ("=" + name).c_str(), bytecode.data(), bytecode.size(), 0) == 0;
    if (!ok) m_error = lua_tostring(L, -1);
    ok = ok && call(*s, 0, 1, m_error);
    if (ok && !lua_istable(L, -1)) ok = false, m_error = name + ": the file must end with 'return rules'";
    ok = ok && readDeclarations(*s, m_error);
    if (ok) {
        Freezer freezer{L, check.writers, {}, {}};
        freezer.value(0);
        lua_pushvalue(L, LUA_GLOBALSINDEX);
        freezer.value(0);
        lua_pop(L, 1);
        if (!freezer.error.empty()) ok = false, m_error = name + ": " + freezer.error;
    }
    if (!ok) {
        if (m_error.find(name) == std::string::npos) m_error = name + ": " + m_error;
        delete s;
        return false;
    }
    s->loading = false;
    lua_settop(L, 0);
    lua_setsafeenv(L, LUA_GLOBALSINDEX, true);
    delete m;
    m = s;
    return true;
}

bool RulesVm::dead() const { return m && m->dead; }
uint64_t RulesVm::sourceHash() const { return m ? m->hash : 0; }
const std::vector<Event>& RulesVm::events() const { return m->events; }
const std::vector<std::string>& RulesVm::eventNames() const { return m->eventNames; }
const std::vector<KindInfo>& RulesVm::kinds() const { return m->kindInfos; }
uint32_t RulesVm::cellsUsed() const { return m->used; }
uint32_t RulesVm::stepsLastTick() const { return m->steps; }
size_t RulesVm::memoryUsed() const { return m->memory; }

double RulesVm::playerSpeed(const uint64_t* cells, uint32_t player) const {
    return m ? toDouble(cells[m->playerBase + player * m->playerStride + kSpeed]) : 1.0;
}

static void writeDefaults(const RulesVm::Impl& s, uint64_t* cells) {
    std::memset(cells, 0, sizeof(uint64_t) * s.cellCount);
    cells[kHash] = s.hash;
    for (size_t i = 0; i < s.state.size(); ++i) cells[s.stateBase + i] = toCell(s.state[i].initial);
    for (uint32_t p = 0; p < kMaxPlayers; ++p)
        for (size_t i = 0; i < s.player.size(); ++i) cells[s.playerBase + p * s.playerStride + i] = toCell(s.player[i].initial);
}

void RulesVm::start(uint64_t* cells, uint64_t seed, const PlayerView* players, uint32_t playerCount) {
    Impl& s = *m;
    writeDefaults(s, cells);
    cells[kRngInc] = (0xda3e39cb94b95bdbull << 1u) | 1u;
    pcg(cells);
    cells[kRng] += seed;
    pcg(cells);
    s.events.clear();
    if (s.refStart == LUA_NOREF) return;
    s.cells = cells, s.players = players, s.playerCount = playerCount, s.writable = true;
    lua_getref(s.L, s.refStart);
    if (!call(s, 0, 0, m_error)) ++cells[kErrors];
    endTick(s);
    s.cells = nullptr;
}

bool RulesVm::tick(uint64_t* cells, const PlayerView* players, uint32_t playerCount, uint32_t tick, double dt) {
    Impl& s = *m;
    s.events.clear();
    if (s.dead) {
        ++cells[kErrors]; // the state differs from the other players' from here on, so the engine's desync check reports it
        return false;
    }
    s.cells = cells, s.players = players, s.playerCount = playerCount, s.tickNumber = tick, s.writable = true;
    lua_getref(s.L, s.refTick);
    lua_pushnumber(s.L, dt);
    const bool ok = call(s, 1, 0, m_error);
    if (!ok) ++cells[kErrors];
    endTick(s);
    s.cells = nullptr;
    return ok;
}

std::string RulesVm::hud(const uint64_t* cells, const PlayerView* players, uint32_t playerCount, uint32_t player) {
    Impl& s = *m;
    if (s.refHud == LUA_NOREF || s.dead || player >= playerCount) return {};
    s.cells = const_cast<uint64_t*>(cells), s.players = players, s.playerCount = playerCount, s.writable = false;
    lua_getref(s.L, s.refHud);
    pushHandle(s.L, kTagPlayer, player);
    std::string text;
    if (call(s, 1, 1, m_error)) {
        if (lua_isstring(s.L, -1)) text = lua_tostring(s.L, -1);
        lua_pop(s.L, 1);
    } else text = m_error;
    s.cells = nullptr;
    return text;
}

void RulesVm::migrate(const RulesVm& from, const uint64_t* old, uint64_t* cells) const {
    const Impl &a = *from.m, &b = *m;
    writeDefaults(b, cells);
    for (uint32_t i = kRng; i < kHeaderCells; ++i) cells[i] = old[i];
    const auto copy = [&](const std::vector<Field>& ff, const uint64_t* src, const std::vector<Field>& tf, uint64_t* dst) {
        for (size_t t = 0; t < tf.size(); ++t)
            for (size_t f = 0; f < ff.size(); ++f)
                if (ff[f].name == tf[t].name && ff[f].type == tf[t].type && ff[f].choices == tf[t].choices) dst[t] = src[f];
    };
    copy(a.state, old + a.stateBase, b.state, cells + b.stateBase);
    for (uint32_t p = 0; p < kMaxPlayers; ++p) copy(a.player, old + a.playerBase + p * a.playerStride, b.player, cells + b.playerBase + p * b.playerStride);
    for (const Kind& bk : b.kinds)
        for (const Kind& ak : a.kinds)
            if (ak.info.name == bk.info.name)
                for (uint32_t i = 0; i < std::min(ak.info.max, bk.info.max); ++i) {
                    const uint64_t* src = old + ak.base + i * ak.stride();
                    uint64_t* dst = cells + bk.base + i * bk.stride();
                    dst[0] = src[0];
                    if ((src[0] & 3u) == kFree) continue;
                    for (size_t f = 0; f < bk.fields.size(); ++f) dst[1 + f] = toCell(bk.fields[f].initial);
                    copy(ak.fields, src + 1, bk.fields, dst + 1);
                }
}

void RulesVm::things(const uint64_t* cells, std::vector<ThingView>& out) const {
    out.clear();
    for (size_t k = 0; k < m->kinds.size(); ++k) {
        const Kind& kind = m->kinds[k];
        for (uint32_t i = 0; i < kind.info.max; ++i) {
            const uint64_t* c = cells + kind.base + i * kind.stride();
            if ((c[0] & 3u) == kFree) continue;
            out.push_back({static_cast<uint32_t>(k), i, handleGeneration(c[0]), toDouble(c[1]), toDouble(c[2])});
        }
    }
}

double RulesVm::number(const uint64_t* cells, const char* path) const {
    const std::string p = path;
    if (p.rfind("state.", 0) == 0) {
        for (size_t i = 0; i < m->state.size(); ++i)
            if (m->state[i].name == p.substr(6)) return toDouble(cells[m->stateBase + i]);
    } else if (p.rfind("player.", 0) == 0 && p.size() > 9) {
        const uint32_t n = static_cast<uint32_t>(p[7] - '0');
        for (size_t i = 0; i < m->player.size(); ++i)
            if (m->player[i].name == p.substr(9)) return toDouble(cells[m->playerBase + n * m->playerStride + i]);
    }
    return NAN;
}

} // namespace luaurules
