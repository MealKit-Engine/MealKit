// Vendored copy of module-rules v0.1.3; change it in that repo (tools\module.ps1 update), not here.
#include "mealkit/rules/Rules.h"

#include "Luau/Ast.h"
#include "Luau/BytecodeBuilder.h"
#include "Luau/Compiler.h"
#include "Luau/Parser.h"
#include "lua.h"
#include "lualib.h"
#include "mealkit/core/DetMath.h"
#include "mealkit/core/Log.h"
#include "mealkit/platform/Paths.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <set>

namespace mealkit::rules {
namespace {

enum class Type : u8 { Number, Bool, Choice };
enum BodyCell : u32 { kBodyId, kQx, kQy, kQz, kQw, kBodyCells }; // behind the fields of a thing with a body

struct Field {
    std::string name;
    Type type = Type::Number;
    f64 initial = 0;
    std::vector<std::string> choices; // Type::Choice: the first is the default
    bool engine = false;              // told by the engine each tick, not in the cells
};

struct Kind {
    KindInfo info;
    std::vector<Field> fields; // x, y, z, with a body also vx, vy, vz, then the script's own
    std::vector<i16> byAtom;
    u32 base = 0;              // first cell; per slot: 1 (generation << 2 | status) + fields, with a body also BodyCell
    bool hasBody() const { return info.body != Shape::None; }
    u32 stride() const { return 1 + static_cast<u32>(fields.size()) + (hasBody() ? kBodyCells : 0); }
};

enum Header : u32 { kHash, kRng, kRngInc, kErrors, kHeaderCells };
enum Status : u64 { kFree, kNew, kAlive, kDying };
enum Tag : int { kTagState = 1, kTagPlayer = 2, kTagKind = 8 };
// A player's fields: these, then one per button, then speed, then the script's own. Behind them one cell: the buttons of the tick before
enum EngineField : int { kConnected, kAlivePlayer, kX, kY, kZ, kVx, kVy, kVz, kMoveX, kMoveZ, kIndex, kFirstButton };
constexpr const char* kEngineFields[] = {"connected", "alive", "x", "y", "z", "vx", "vy", "vz", "moveX", "moveZ", "index"};
constexpr f64 kMaxPosition = 100000.0, kMaxVelocity = 1000.0; // what the physics may be given

f64 toDouble(u64 v) {
    f64 d;
    std::memcpy(&d, &v, 8);
    return d;
}
u64 toCell(f64 d) {
    u64 v;
    std::memcpy(&v, &d, 8);
    return v;
}
u64 toCell(f32 v) { return toCell(static_cast<f64>(v)); }

constexpr size_t kMaxKinds = 64;
constexpr u32 kMaxThings = 4096;

} // namespace

struct Rules::Impl {
    lua_State* L = nullptr;
    Limits limits;
    Setup setup;
    physics::PhysicsWorld* physics = nullptr;
    u64 hash = 0;
    size_t memory = 0;
    bool dead = false;
    std::string deadWhy;

    std::vector<Field> state;  // the match's own values
    std::vector<Field> player; // built-in ones first (EngineField)
    std::vector<i16> stateByAtom, playerByAtom;
    u32 stateBase = 0, playerBase = 0, playerStride = 0;
    std::vector<Kind> kinds;
    std::vector<KindInfo> kindInfos;
    std::vector<std::string> eventNames;
    std::map<std::string, i16> atoms;
    int refStart = LUA_NOREF, refTick = LUA_NOREF, refHud = LUA_NOREF;
    u32 used = 0;

    // While a script function runs
    u64* cells = nullptr;
    const PlayerView* players = nullptr;
    u32 playerCount = 0;
    bool writable = false, loading = false;
    u32 steps = 0;
    std::chrono::steady_clock::time_point started;
    std::vector<Event> events;
    PlayerChange changes[kMaxPlayers];
    std::vector<std::pair<physics::BodyId, u64>> owners; // body -> tag << 32 | handle value, sorted; made when a hit or a ray asks
    bool ownersKnown = false;
    f32 hitSpeed = 0.0f;

    // Files of the rules: compiled all at once, run when require() asks
    struct File {
        std::string name, bytecode;
        int result = LUA_NOREF;
        bool running = false;
    };
    std::vector<File> files;
    int refPlaces = LUA_NOREF, refNoPlaces = LUA_NOREF;

    // Event as feedback::Player reads it: the kind's names are the script's
    reflect::ValueInfo kindValue;
    reflect::TypeInfo eventType{"RuleEvent", "RuleEvent", sizeof(Event), 0, {}};

    int speedField() const { return kFirstButton + static_cast<int>(setup.buttons.size()); }
    Vec3 playerPosition(u32 p) const { return changes[p].moved ? changes[p].position : players[p].position; }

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

    i16 atomOf(const std::string& n) {
        auto [it, added] = atoms.emplace(n, static_cast<i16>(atoms.size()));
        return it->second;
    }

    u64& slotCell(const Kind& k, u32 slot) const { return cells[k.base + slot * k.stride()]; }
};

namespace {

using Impl = Rules::Impl;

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
        const f64 seconds = std::chrono::duration<f64>(std::chrono::steady_clock::now() - s.started).count();
        if (seconds > s.limits.watchdogSeconds) {
            s.dead = true;
            s.deadWhy = "one tick of the rules took longer than " + std::to_string(s.limits.watchdogSeconds) + " s";
            luaL_error(L, "%s", s.deadWhy.c_str());
        }
    }
}

i16 atomCallback(lua_State* L, const char* text, size_t length) {
    if (!L) return -1;
    Impl& s = self(L);
    const auto it = s.atoms.find(std::string(text, length));
    if (it != s.atoms.end()) return it->second;
    // While loading, every name in the file gets a number, so a field is found by number later. Texts made while playing don't
    return s.loading && length < 64 && s.atoms.size() < 30000 ? s.atomOf(std::string(text, length)) : i16{-1};
}

// ---- Handles: light userdata, tag = which kind of thing, value = slot | generation << 16 (32 bits, the same in a browser)

void pushHandle(lua_State* L, int tag, u32 value) { lua_pushlightuserdatatagged(L, reinterpret_cast<void*>(static_cast<uintptr_t>(value)), tag); }
u32 handleValue(lua_State* L, int i) { return static_cast<u32>(reinterpret_cast<uintptr_t>(lua_tolightuserdata(L, i))); }
u32 handleGeneration(u64 status) { return static_cast<u32>(status >> 2) & 0xFFFFu; }

struct Target {
    const std::vector<Field>* fields;
    const std::vector<i16>* byAtom;
    u64* first;     // cell of fields[0]
    const char* what;
    u32 player = 0; // kTagPlayer
};

Target resolve(lua_State* L, Impl& s) {
    if (!s.cells) luaL_error(L, "the game's state can only be used inside rules.start, rules.tick and rules.hud");
    const int tag = lua_lightuserdatatag(L, 1);
    const u32 v = handleValue(L, 1);
    if (tag == kTagState) return {&s.state, &s.stateByAtom, s.cells + s.stateBase, "state"};
    if (tag == kTagPlayer) return {&s.player, &s.playerByAtom, s.cells + s.playerBase + v * s.playerStride, "player", v};
    const Kind& k = s.kinds[static_cast<size_t>(tag - kTagKind)];
    const u32 slot = v & 0xFFFFu;
    u64& status = s.slotCell(k, slot);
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

void pushField(lua_State* L, const Field& f, f64 v) {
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
    static const PlayerView none;
    const PlayerView& p = t.player < s.playerCount ? s.players[t.player] : none;
    const Vec3 at = t.player < s.playerCount ? s.playerPosition(t.player) : Vec3{};
    switch (i) {
    case kConnected: lua_pushboolean(L, p.connected); break;
    case kAlivePlayer: lua_pushboolean(L, p.alive); break;
    case kX: lua_pushnumber(L, at.x); break;
    case kY: lua_pushnumber(L, at.y); break;
    case kZ: lua_pushnumber(L, at.z); break;
    case kVx: lua_pushnumber(L, p.velocity.x); break;
    case kVy: lua_pushnumber(L, p.velocity.y); break;
    case kVz: lua_pushnumber(L, p.velocity.z); break;
    case kMoveX: lua_pushnumber(L, p.moveX); break;
    case kMoveZ: lua_pushnumber(L, p.moveZ); break;
    case kIndex: lua_pushnumber(L, t.player + 1.0); break;
    default: lua_pushboolean(L, (p.buttons >> (i - kFirstButton) & 1u) != 0); break;
    }
    return 1;
}

f64 checkValue(lua_State* L, int arg, const Field& f, const char* what) {
    if (f.type == Type::Bool) {
        if (!lua_isboolean(L, arg)) luaL_error(L, "%s.%s is true or false, not a %s", what, f.name.c_str(), luaL_typename(L, arg));
        return lua_toboolean(L, arg) ? 1 : 0;
    }
    if (f.type == Type::Choice) {
        const char* text = lua_type(L, arg) == LUA_TSTRING ? lua_tostring(L, arg) : "";
        for (size_t i = 0; i < f.choices.size(); ++i)
            if (f.choices[i] == text) return static_cast<f64>(i);
        std::string known;
        for (const std::string& c : f.choices) known += (known.empty() ? "" : ", ") + c;
        luaL_error(L, "%s.%s can't be '%s' (it is one of: %s)", what, f.name.c_str(), text, known.c_str());
    }
    if (lua_type(L, arg) != LUA_TNUMBER) luaL_error(L, "%s.%s is a number, not a %s", what, f.name.c_str(), luaL_typename(L, arg));
    const f64 v = lua_tonumber(L, arg);
    // The bits of "not a number" differ between processors, so it must never reach the state
    if (v != v) luaL_error(L, "%s.%s would become 'not a number' (0 divided by 0, or the root of a negative number)", what, f.name.c_str());
    return v;
}

// A number the physics can take: finite and not absurd (its own numbers would break, and differently on every system)
f32 checkPhysics(lua_State* L, f64 v, f64 limit, const char* what) {
    if (!(v >= -limit && v <= limit)) luaL_error(L, "%s must be between -%.0f and %.0f", what, limit, limit);
    return static_cast<f32>(v);
}

Quat bodyRotation(const Kind& k, const u64* fields) {
    const u64* b = fields + k.fields.size();
    return {static_cast<f32>(toDouble(b[kQx])), static_cast<f32>(toDouble(b[kQy])), static_cast<f32>(toDouble(b[kQz])), static_cast<f32>(toDouble(b[kQw]))};
}
Vec3 cellVec(const u64* c) { return {static_cast<f32>(toDouble(c[0])), static_cast<f32>(toDouble(c[1])), static_cast<f32>(toDouble(c[2]))}; }

int handleNewIndex(lua_State* L) {
    Impl& s = self(L);
    const Target t = resolve(L, s);
    const int i = fieldIndex(L, t);
    const Field& f = (*t.fields)[static_cast<size_t>(i)];
    if (!s.writable) luaL_error(L, "rules.hud can only read the game's state");
    if (f.engine) luaL_error(L, "%s.%s comes from the engine and can't be changed by the rules", t.what, f.name.c_str());
    const f64 v = checkValue(L, 3, f, t.what);
    const int tag = lua_lightuserdatatag(L, 1);
    if (tag >= kTagKind && i < 6) {
        const Kind& k = s.kinds[static_cast<size_t>(tag - kTagKind)];
        if (k.hasBody()) { // the physics has it too
            t.first[i] = toCell(checkPhysics(L, v, i < 3 ? kMaxPosition : kMaxVelocity, f.name.c_str()));
            const physics::BodyId body = static_cast<physics::BodyId>(t.first[k.fields.size() + kBodyId]);
            if (i < 3) s.physics->setTransform(body, cellVec(t.first), bodyRotation(k, t.first));
            else if (!k.info.fixed) s.physics->setLinearVelocity(body, cellVec(t.first + 3));
            return 0;
        }
    }
    t.first[i] = toCell(v);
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
    u32 slot = lua_islightuserdata(L, 2) ? (handleValue(L, 2) & 0xFFFFu) + 1 : 0;
    for (; slot < k.info.max; ++slot) {
        const u64 status = s.slotCell(k, slot);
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
    u32 p = lua_islightuserdata(L, 2) ? handleValue(L, 2) + 1 : 0;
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
    for (u32 i = 0; i < k.info.max; ++i) {
        const u64 status = s.slotCell(k, i) & 3u;
        n += status == kAlive || status == kNew;
    }
    lua_pushinteger(L, n);
    return 1;
}

void createBody(Impl& s, const Kind& k, u64* f) { // at the place, turn and speed in the cells
    physics::BodyDesc d;
    d.motion = k.info.fixed ? physics::Motion::Kinematic : physics::Motion::Dynamic;
    d.position = cellVec(f);
    d.rotation = bodyRotation(k, f);
    d.friction = k.info.friction;
    d.restitution = k.info.bounce;
    d.mass = k.info.mass;
    d.lockRotation = k.info.upright;
    const Vec3 half = k.info.size * 0.5f;
    physics::BodyId body = physics::kInvalidBody;
    if (k.info.body == Shape::Box) body = s.physics->createBox(half, d);
    else if (k.info.body == Shape::Ball) body = s.physics->createSphere(half.x, d);
    else body = s.physics->createCapsule(std::max(half.y - half.x, 0.0f), half.x, d); // size: width, height
    f[k.fields.size() + kBodyId] = body;
    if (body != physics::kInvalidBody && !k.info.fixed) s.physics->setLinearVelocity(body, cellVec(f + 3));
    s.ownersKnown = false;
}

// spawn(kind, {x = , z = , ...}) returns the new thing, or nil when there are already `max` of them
int fnSpawn(lua_State* L) {
    Impl& s = self(L);
    needCells(L, s, true);
    int index = 0;
    Kind& k = checkKind(L, s, 1, index);
    const bool values = !lua_isnoneornil(L, 2);
    if (values) luaL_checktype(L, 2, LUA_TTABLE);
    for (u32 slot = 0; slot < k.info.max; ++slot) {
        u64& status = s.slotCell(k, slot);
        if ((status & 3u) != kFree) continue;
        u64* f = &status + 1;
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
        if (k.hasBody()) {
            if (!s.physics) luaL_error(L, "%s has a body, but this game gives its rules no physics", k.info.name.c_str());
            for (u32 i = 0; i < 6; ++i) f[i] = toCell(checkPhysics(L, toDouble(f[i]), i < 3 ? kMaxPosition : kMaxVelocity, k.fields[i].name.c_str()));
            u64* b = f + k.fields.size();
            b[kQx] = b[kQy] = b[kQz] = toCell(0.0);
            b[kQw] = toCell(1.0);
            createBody(s, k, f);
            if (f[k.fields.size() + kBodyId] == physics::kInvalidBody) break; // the world is full
        }
        status = (status & ~u64{3}) | kNew;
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
    u64& status = s.slotCell(k, handleValue(L, 1) & 0xFFFFu);
    status = (status & ~u64{3}) | kDying;
    return 0;
}

// Where a player or a thing is
Vec3 handlePosition(lua_State* L, Impl& s, int arg) {
    if (!lua_islightuserdata(L, arg) || lua_lightuserdatatag(L, arg) == kTagState) luaL_error(L, "argument %d is a player or a thing", arg);
    const int tag = lua_lightuserdatatag(L, arg);
    const u32 v = handleValue(L, arg);
    if (tag == kTagPlayer) return v < s.playerCount ? s.playerPosition(v) : Vec3{};
    const Kind& k = s.kinds[static_cast<size_t>(tag - kTagKind)];
    const u64& status = s.slotCell(k, v & 0xFFFFu);
    if (handleGeneration(status) != v >> 16 || (status & 3u) == kFree) luaL_error(L, "this %s is gone (it was removed)", k.info.name.c_str());
    return cellVec(&status + 1);
}

int fnEmit(lua_State* L) { // emit("Pickup", thing or player, strength)
    Impl& s = self(L);
    needCells(L, s, true);
    const char* n = luaL_checkstring(L, 1);
    const auto it = std::find(s.eventNames.begin(), s.eventNames.end(), n);
    if (it == s.eventNames.end()) luaL_error(L, "there is no event called '%s' in rules.events", n);
    Event e;
    e.kind = static_cast<u32>(it - s.eventNames.begin());
    if (!lua_isnoneornil(L, 2)) {
        e.position = handlePosition(L, s, 2);
        if (lua_lightuserdatatag(L, 2) == kTagPlayer) e.player = static_cast<i32>(handleValue(L, 2));
        else {
            e.thingKind = lua_lightuserdatatag(L, 2) - kTagKind;
            e.thingSlot = handleValue(L, 2) & 0xFFFFu;
            e.thingGeneration = handleValue(L, 2) >> 16;
        }
    }
    e.strength = static_cast<f32>(luaL_optnumber(L, 3, 1.0));
    if (s.events.size() < kMaxEventsPerTick) s.events.push_back(e);
    return 0;
}

int fnKind(lua_State* L) { // kind(hit.a): "player" or the thing's name in rules.things; nil for nil (the level)
    Impl& s = self(L);
    const int tag = lua_islightuserdata(L, 1) ? lua_lightuserdatatag(L, 1) : 0;
    if (tag == kTagPlayer) lua_pushstring(L, "player");
    else if (tag >= kTagKind) lua_pushstring(L, s.kinds[static_cast<size_t>(tag - kTagKind)].info.name.c_str());
    else lua_pushnil(L);
    return 1;
}

int fnDistance(lua_State* L) { // between the middles of two players or things
    Impl& s = self(L);
    needCells(L, s, false);
    const Vec3 a = handlePosition(L, s, 1), b = handlePosition(L, s, 2);
    const f64 x = f64{a.x} - b.x, y = f64{a.y} - b.y, z = f64{a.z} - b.z;
    lua_pushnumber(L, std::sqrt(x * x + y * y + z * z));
    return 1;
}

Vec3 checkVec(lua_State* L, int arg, f64 limit, const char* what) {
    return {checkPhysics(L, luaL_checknumber(L, arg), limit, what), checkPhysics(L, luaL_checknumber(L, arg + 1), limit, what),
            checkPhysics(L, luaL_checknumber(L, arg + 2), limit, what)};
}

int fnPush(lua_State* L) { // push(player or thing with a body, x, y, z): adds to its speed
    Impl& s = self(L);
    needCells(L, s, true);
    handlePosition(L, s, 1); // is it there?
    const Vec3 v = checkVec(L, 2, kMaxVelocity, "a push");
    const int tag = lua_lightuserdatatag(L, 1);
    const u32 h = handleValue(L, 1);
    if (tag == kTagPlayer) {
        if (h >= s.playerCount) return 0;
        s.changes[h].push += v;
        return 0;
    }
    const Kind& k = s.kinds[static_cast<size_t>(tag - kTagKind)];
    if (!k.hasBody() || k.info.fixed) luaL_error(L, "%s can't be pushed: give it a body in rules.things, and not fixed", k.info.name.c_str());
    u64* f = &s.slotCell(k, h & 0xFFFFu) + 1;
    const Vec3 now = cellVec(f + 3) + v;
    for (int i = 0; i < 3; ++i) f[3 + i] = toCell(checkPhysics(L, (&now.x)[i], kMaxVelocity, "the speed after a push"));
    s.physics->setLinearVelocity(static_cast<physics::BodyId>(f[k.fields.size() + kBodyId]), cellVec(f + 3));
    return 0;
}

int fnMove(lua_State* L) { // move(player, x, y, z): puts it there at once
    Impl& s = self(L);
    needCells(L, s, true);
    if (!lua_islightuserdata(L, 1) || lua_lightuserdatatag(L, 1) != kTagPlayer) luaL_error(L, "move() takes a player; a thing is moved by setting its x, y and z");
    const Vec3 to = checkVec(L, 2, kMaxPosition, "a position");
    const u32 p = handleValue(L, 1);
    if (p < s.playerCount) s.changes[p].moved = true, s.changes[p].position = to;
    return 0;
}

int fnPressed(lua_State* L) { // pressed(player, "jump"): the button went down this tick
    Impl& s = self(L);
    needCells(L, s, false);
    if (!lua_islightuserdata(L, 1) || lua_lightuserdatatag(L, 1) != kTagPlayer) luaL_error(L, "pressed() takes a player and a button");
    const char* n = luaL_checkstring(L, 2);
    std::string known;
    for (size_t i = 0; i < s.setup.buttons.size(); ++i) {
        if (s.setup.buttons[i] == n) {
            const u32 p = handleValue(L, 1);
            const u64 before = s.cells[s.playerBase + (p + 1) * s.playerStride - 1];
            lua_pushboolean(L, p < s.playerCount && (s.players[p].buttons & ~before) >> i & 1u);
            return 1;
        }
        known += (known.empty() ? "" : ", ") + s.setup.buttons[i];
    }
    luaL_error(L, "there is no button '%s' (this game has: %s)", n, known.c_str());
}

// ---- Physics: who a body belongs to

void findOwners(Impl& s) {
    if (s.ownersKnown) return;
    s.ownersKnown = true;
    s.owners.clear();
    for (u32 p = 0; p < s.playerCount; ++p)
        if (s.players[p].alive && s.players[p].body != physics::kInvalidBody) s.owners.emplace_back(s.players[p].body, u64{kTagPlayer} << 32 | p);
    for (size_t i = 0; i < s.kinds.size(); ++i) {
        const Kind& k = s.kinds[i];
        if (!k.hasBody()) continue;
        for (u32 slot = 0; slot < k.info.max; ++slot) {
            const u64* c = &s.slotCell(k, slot);
            if ((c[0] & 3u) == kFree) continue;
            s.owners.emplace_back(static_cast<physics::BodyId>(c[1 + k.fields.size() + kBodyId]),
                                  (u64{kTagKind} + i) << 32 | handleGeneration(c[0]) << 16 | slot);
        }
    }
    std::sort(s.owners.begin(), s.owners.end());
}

u64 ownerOf(Impl& s, physics::BodyId body) { // 0: the level
    findOwners(s);
    const auto it = std::lower_bound(s.owners.begin(), s.owners.end(), std::make_pair(body, u64{0}));
    return it != s.owners.end() && it->first == body ? it->second : 0;
}

void pushOwner(lua_State* L, u64 owner) {
    if (owner) pushHandle(L, static_cast<int>(owner >> 32), static_cast<u32>(owner));
    else lua_pushnil(L);
}

int fnHits(lua_State* L) { // what began to touch in this tick's physics: {{a = , b = , speed = , x = , y = , z = }, ...}, strongest first
    Impl& s = self(L);
    needCells(L, s, true);
    if (s.hitSpeed <= 0.0f) luaL_error(L, "say from which speed on hits count: rules.hitSpeed = 2");
    lua_newtable(L);
    int n = 0;
    for (const physics::ContactEvent& c : s.physics ? s.physics->contacts() : std::vector<physics::ContactEvent>{}) {
        u64 a = ownerOf(s, c.a), b = ownerOf(s, c.b);
        if (!a) std::swap(a, b);
        if (!a) continue; // none of the rules' business
        lua_createtable(L, 0, 6);
        pushOwner(L, a);
        lua_setfield(L, -2, "a");
        pushOwner(L, b);
        lua_setfield(L, -2, "b");
        const std::pair<const char*, f32> numbers[] = {{"speed", c.speed}, {"x", c.point.x}, {"y", c.point.y}, {"z", c.point.z}};
        for (const auto& [name, v] : numbers) {
            lua_pushnumber(L, v);
            lua_setfield(L, -2, name);
        }
        lua_rawseti(L, -2, ++n);
    }
    return 1;
}

int fnRay(lua_State* L) { // ray(x, y, z, dx, dy, dz, ignore): distance and the player or thing it meets (nil: the level), or nil
    Impl& s = self(L);
    needCells(L, s, true);
    if (!s.physics) luaL_error(L, "this game gives its rules no physics");
    const Vec3 from = checkVec(L, 1, kMaxPosition, "a position"), way = checkVec(L, 4, kMaxPosition, "a direction");
    physics::BodyId ignore = physics::kInvalidBody;
    if (!lua_isnoneornil(L, 7)) {
        handlePosition(L, s, 7);
        const int tag = lua_lightuserdatatag(L, 7);
        const u32 v = handleValue(L, 7);
        if (tag == kTagPlayer) ignore = v < s.playerCount ? s.players[v].body : physics::kInvalidBody;
        else if (const Kind& k = s.kinds[static_cast<size_t>(tag - kTagKind)]; k.hasBody())
            ignore = static_cast<physics::BodyId>((&s.slotCell(k, v & 0xFFFFu))[1 + k.fields.size() + kBodyId]);
    }
    s.steps += 20; // about what one costs
    physics::RayHit hit;
    const f64 length = std::sqrt(f64{way.x} * way.x + f64{way.y} * way.y + f64{way.z} * way.z);
    if (length < 1e-6 || !s.physics->castRay(from, way, hit, ignore)) {
        lua_pushnil(L);
        return 1;
    }
    lua_pushnumber(L, hit.fraction * length);
    pushOwner(L, ownerOf(s, hit.body));
    return 2;
}

int fnPlaces(lua_State* L) { // places("Ember spot"): {{x = , y = , z = }, ...}, in the scene's order; empty when the scene has none
    Impl& s = self(L);
    lua_getref(L, s.refPlaces);
    lua_getfield(L, -1, luaL_checkstring(L, 1));
    if (lua_isnil(L, -1)) lua_getref(L, s.refNoPlaces);
    return 1;
}

int fnRequire(lua_State* L) { // require("enemies"): what assets/rules/enemies.luau returns
    Impl& s = self(L);
    const char* n = luaL_checkstring(L, 1);
    if (!s.loading) luaL_error(L, "require() belongs at the top of a file, not inside a function");
    for (size_t i = 0; i < s.files.size(); ++i) {
        if (s.files[i].name != n) continue;
        if (s.files[i].running) luaL_error(L, "'%s' and this file need each other: put what both use into a third file", n);
        if (s.files[i].result == LUA_NOREF) {
            s.files[i].running = true;
            if (luau_load(L, ("=" + s.files[i].name + ".luau").c_str(), s.files[i].bytecode.data(), s.files[i].bytecode.size(), 0) != 0) lua_error(L);
            lua_call(L, 0, 1);
            s.files[i].result = lua_ref(L, -1);
            s.files[i].running = false;
            return 1;
        }
        lua_getref(L, s.files[i].result);
        return 1;
    }
    luaL_error(L, "there is no file assets/rules/%s.luau", n);
}

u32 pcg(u64* cells) { // the engine's Pcg32 (mealkit/core/Random.h), kept in the state
    const u64 old = cells[kRng];
    cells[kRng] = old * 6364136223846793005ull + cells[kRngInc];
    const u32 x = static_cast<u32>(((old >> 18u) ^ old) >> 27u), r = static_cast<u32>(old >> 59u);
    return (x >> r) | (x << ((32u - r) & 31u));
}

int fnRandom(lua_State* L) { // random() in [0, 1), random(low, high)
    Impl& s = self(L);
    needCells(L, s, true);
    const f64 v = (pcg(s.cells) >> 8) * (1.0 / 16777216.0);
    if (lua_isnoneornil(L, 1)) lua_pushnumber(L, v);
    else {
        const f64 lo = luaL_checknumber(L, 1), hi = luaL_checknumber(L, 2);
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
    MEALKIT_INFO("[rules] %.400s", line.c_str());
    return 0;
}

int fnSin(lua_State* L) { return lua_pushnumber(L, detSin(static_cast<float>(luaL_checknumber(L, 1)))), 1; }
int fnCos(lua_State* L) { return lua_pushnumber(L, detCos(static_cast<float>(luaL_checknumber(L, 1)))), 1; }
int fnAtan2(lua_State* L) {
    return lua_pushnumber(L, detAtan2(static_cast<float>(luaL_checknumber(L, 1)), static_cast<float>(luaL_checknumber(L, 2)))), 1;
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
                            {"emit", fnEmit}, {"random", fnRandom}, {"distance", fnDistance}, {"kind", fnKind}, {"push", fnPush}, {"move", fnMove},
                            {"pressed", fnPressed}, {"hits", fnHits}, {"ray", fnRay}, {"places", fnPlaces}, {"require", fnRequire}, {"tostring", fnTostring}, {"print", fnPrint}};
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
    HiddenStateCheck(std::set<std::pair<std::string, int>>& w, std::string f) : writers(w), file(std::move(f)) {}

    std::vector<std::pair<int, std::string>> errors;
    std::set<std::pair<std::string, int>>& writers; // file and line of functions that change a variable of the function around them
    std::string file;
    std::vector<int> stack;        // lines of the functions around; stack[0] has function depth 1

    void target(Luau::AstExpr* e) {
        const Luau::AstExprLocal* l = e->as<Luau::AstExprLocal>();
        if (!l || !l->upvalue) return;
        if (l->local->functionDepth == 0)
            errors.emplace_back(e->location.begin.line + 1, "'" + std::string(l->local->name.value) +
                                "' is changed inside a function, but only values in rules.state, rules.player and rules.things are kept and "
                                "shared with the other players. Declare it in rules.state");
        else // the functions inside the one it belongs to
            for (size_t i = l->local->functionDepth; i < stack.size(); ++i) writers.emplace(file, stack[i]);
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
    const std::set<std::pair<std::string, int>>& writers;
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
        if (writers.count({ar.short_src, ar.linedefined}))
            error = std::string(ar.short_src) + ":" + std::to_string(ar.linedefined) + ": this function keeps a changing variable between ticks, which the other players wouldn't have. Declare it in rules.state";
        for (int i = 1; lua_getupvalue(L, -1, i); ++i) {
            value(depth + 1);
            lua_pop(L, 1);
        }
    }
};

Color parseColor(const char* t) { // "#RRGGBB"
    const unsigned long v = std::strtoul(*t == '#' ? t + 1 : t, nullptr, 16);
    return Color::rgb(static_cast<u8>(v >> 16), static_cast<u8>(v >> 8), static_cast<u8>(v));
}

f32 option(lua_State* L, const char* name, f32 otherwise) { // a number of the table at the top of the stack
    lua_getfield(L, -1, name);
    const f64 v = lua_type(L, -1) == LUA_TNUMBER ? lua_tonumber(L, -1) : f64{otherwise};
    lua_pop(L, 1);
    return static_cast<f32>(std::clamp(v != v ? 0.0 : v, 0.0, 100000.0));
}
bool flag(lua_State* L, const char* name) {
    lua_getfield(L, -1, name);
    const bool v = lua_toboolean(L, -1) != 0;
    lua_pop(L, 1);
    return v;
}
std::string words(lua_State* L, const char* name) {
    lua_getfield(L, -1, name);
    std::string v = lua_type(L, -1) == LUA_TSTRING ? lua_tostring(L, -1) : "";
    lua_pop(L, 1);
    return v;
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

// rules.things.<name> = { max = , size = , color = , model = , animation = , body = , fixed = , upright = , mass = , friction = , bounce = , fields = { } }
bool readKind(lua_State* L, Kind& k, std::string& error) { // its table is at the top of the stack
    KindInfo& info = k.info;
    const std::string where = "rules.things." + info.name;
    constexpr const char* kOptions[] = {"max", "size", "color", "model", "animation", "body", "fixed", "upright", "mass", "friction", "bounce", "fields"};
    lua_pushnil(L);
    while (lua_next(L, -2)) { // a typing mistake would otherwise do nothing, silently
        lua_pop(L, 1);
        const std::string key = lua_type(L, -1) == LUA_TSTRING ? lua_tostring(L, -1) : "?";
        if (std::none_of(std::begin(kOptions), std::end(kOptions), [&](const char* o) { return key == o; }))
            return error = where + " has no option '" + key + "'. Its own values go into fields = { " + key + " = ... }", false;
    }
    lua_getfield(L, -1, "max");
    const f64 max = lua_tonumber(L, -1);
    lua_pop(L, 1);
    if (!(max >= 1 && max <= kMaxThings)) return error = where + ": max must be 1 to " + std::to_string(kMaxThings), false;
    info.max = static_cast<u32>(max);
    lua_getfield(L, -1, "size"); // a number, or {x, y, z}
    if (lua_istable(L, -1)) {
        for (int i = 0; i < 3; ++i) {
            lua_rawgeti(L, -1, i + 1);
            (&info.size.x)[i] = static_cast<f32>(lua_tonumber(L, -1));
            lua_pop(L, 1);
        }
    } else if (lua_type(L, -1) == LUA_TNUMBER) info.size = Vec3{1.0f, 1.0f, 1.0f} * static_cast<f32>(lua_tonumber(L, -1));
    lua_pop(L, 1);
    for (int i = 0; i < 3; ++i)
        if (!((&info.size.x)[i] >= 0.01f && (&info.size.x)[i] <= 1000.0f)) return error = where + ": size is a number or {x, y, z}, from 0.01 to 1000", false;
    if (const std::string c = words(L, "color"); !c.empty()) info.color = parseColor(c.c_str());
    info.model = words(L, "model");
    info.animation = words(L, "animation");
    const std::string body = words(L, "body");
    if (body == "box") info.body = Shape::Box;
    else if (body == "ball") info.body = Shape::Ball;
    else if (body == "capsule") info.body = Shape::Capsule;
    else if (!body.empty()) return error = where + ": body is \"box\", \"ball\" or \"capsule\"", false;
    info.fixed = flag(L, "fixed");
    info.upright = flag(L, "upright");
    info.mass = option(L, "mass", info.mass);
    info.friction = option(L, "friction", info.friction);
    info.bounce = std::min(option(L, "bounce", info.bounce), 1.0f);
    for (const char* n : {"x", "y", "z", "vx", "vy", "vz"}) {
        if (n[1] && !k.hasBody()) break;
        Field f;
        f.name = n;
        if (*n == 'y') f.initial = info.size.y * 0.5f; // stands on a floor at height 0
        k.fields.push_back(f);
    }
    lua_getfield(L, -1, "fields");
    if (lua_istable(L, -1) && !readFields(L, k.fields, info.name, error)) return false;
    lua_pop(L, 1);
    return true;
}

void mapAtoms(Impl& s, const std::vector<Field>& fields, std::vector<i16>& byAtom) {
    for (size_t i = 0; i < fields.size(); ++i) {
        const size_t a = static_cast<size_t>(s.atomOf(fields[i].name));
        if (byAtom.size() <= a) byAtom.resize(a + 1, -1);
        byAtom[a] = static_cast<i16>(i);
    }
}

bool readDeclarations(Impl& s, std::string& error) { // the rules table is at the top of the stack
    lua_State* L = s.L;
    const int rules = lua_gettop(L);
    lua_getfield(L, rules, "state");
    if (lua_istable(L, -1) && !readFields(L, s.state, "rules.state", error)) return false;
    lua_settop(L, rules);

    std::vector<std::string> told(std::begin(kEngineFields), std::end(kEngineFields));
    told.insert(told.end(), s.setup.buttons.begin(), s.setup.buttons.end());
    for (const std::string& n : told) {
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
            if (!readKind(L, k, error)) return false;
            lua_pop(L, 1);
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
    lua_getfield(L, rules, "hitSpeed");
    s.hitSpeed = static_cast<f32>(std::clamp(lua_tonumber(L, -1), 0.0, 1000.0));
    lua_settop(L, rules);

    u64 at = kHeaderCells;
    s.stateBase = static_cast<u32>(at);
    at += s.state.size();
    s.playerBase = static_cast<u32>(at);
    s.playerStride = static_cast<u32>(s.player.size()) + 1; // and the buttons of the tick before
    at += u64{s.playerStride} * kMaxPlayers;
    for (Kind& k : s.kinds) {
        k.base = static_cast<u32>(at);
        at += u64{k.stride()} * k.info.max;
        s.kindInfos.push_back(k.info);
    }
    if (at > s.setup.cells)
        return error = "the rules declare " + std::to_string(at) + " values, there is room for " + std::to_string(s.setup.cells) + 
                       " (lower a max, or give the game's cells array more)", false;
    s.used = static_cast<u32>(at);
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

void begin(Impl& s, u64* cells, const PlayerView* players, u32 playerCount, bool writable) {
    s.cells = cells;
    s.players = players;
    s.playerCount = std::min(playerCount, kMaxPlayers);
    s.writable = writable;
    s.ownersKnown = false;
    for (PlayerChange& c : s.changes) c = {};
}

void readBodies(Impl& s) { // where the physics moved the things to
    if (!s.physics) return;
    for (const Kind& k : s.kinds) {
        if (!k.hasBody()) continue;
        for (u32 slot = 0; slot < k.info.max; ++slot) {
            u64* f = &s.slotCell(k, slot);
            if ((*f++ & 3u) == kFree) continue;
            u64* b = f + k.fields.size();
            const physics::BodyId body = static_cast<physics::BodyId>(b[kBodyId]);
            const Vec3 p = s.physics->position(body), v = k.info.fixed ? Vec3{} : s.physics->linearVelocity(body);
            const Quat q = s.physics->rotation(body);
            for (int i = 0; i < 3; ++i) f[i] = toCell((&p.x)[i]), f[3 + i] = toCell((&v.x)[i]);
            b[kQx] = toCell(q.x), b[kQy] = toCell(q.y), b[kQz] = toCell(q.z), b[kQw] = toCell(q.w);
        }
    }
}

void endTick(Impl& s) { // new things are visited from the next tick, removed ones free their place (and lose their body)
    for (const Kind& k : s.kinds)
        for (u32 slot = 0; slot < k.info.max; ++slot) {
            u64& c = s.slotCell(k, slot);
            if ((c & 3u) == kNew) c = (c & ~u64{3}) | kAlive;
            else if ((c & 3u) == kDying) {
                if (k.hasBody() && s.physics) s.physics->destroy(static_cast<physics::BodyId>((&c)[1 + k.fields.size() + kBodyId]));
                c = (static_cast<u64>((handleGeneration(c) + 1) & 0xFFFFu) << 2) | kFree;
                for (size_t i = 1; i < k.stride(); ++i) (&c)[i] = 0;
            }
        }
    for (u32 p = 0; p < s.playerCount; ++p) s.cells[s.playerBase + (p + 1) * s.playerStride - 1] = s.players[p].buttons;
    s.cells = nullptr;
}

Mistake mistakeOf(const std::string& message) { // "main.luau:12: what is wrong"
    Mistake m;
    m.text = message;
    const size_t a = message.find(".luau:");
    if (a == std::string::npos) return m;
    size_t end = a + 6;
    while (end < message.size() && message[end] >= '0' && message[end] <= '9') ++end;
    if (end == a + 6 || end + 1 >= message.size() || message[end] != ':') return m;
    m.file = message.substr(0, a + 5);
    m.line = std::atoi(message.c_str() + a + 6);
    m.text = message.substr(end + 2);
    return m;
}

// One file to bytecode; its mistakes, if any, are added
std::string compileFile(const Source& source, std::set<std::pair<std::string, int>>& writers, std::vector<Mistake>& mistakes) {
    const std::string file = source.name + ".luau";
    const size_t before = mistakes.size();
    try {
        Luau::Allocator allocator;
        Luau::AstNameTable names(allocator);
        Luau::ParseResult parsed = Luau::Parser::parse(source.text.c_str(), source.text.size(), names, allocator, {});
        for (const Luau::ParseError& e : parsed.errors) mistakes.push_back({file, static_cast<int>(e.getLocation().begin.line) + 1, e.what()});
        if (mistakes.size() > before) return {};
        HiddenStateCheck check(writers, file);
        parsed.root->visit(&check);
        for (const auto& [line, text] : check.errors) mistakes.push_back({file, line, text});
        if (mistakes.size() > before) return {};
        Luau::CompileOptions options;
        options.optimizationLevel = 1;
        options.disabledBuiltins = kDisabledBuiltins;
        parsed.hotcomments.clear(); // --!optimize in the file must not change how steps are counted
        Luau::BytecodeBuilder builder;
        Luau::compileOrThrow(builder, parsed, names, options);
        return builder.getBytecode();
    } catch (const Luau::CompileError& e) {
        mistakes.push_back({file, static_cast<int>(e.getLocation().begin.line) + 1, e.what()});
    } catch (const std::exception& e) {
        mistakes.push_back({file, 0, e.what()});
    }
    return {};
}

void pushPlaces(Impl& s) { // {name = {{x = , y = , z = }, ...}}, the scene's order in each list
    lua_State* L = s.L;
    lua_newtable(L);
    for (const Place& p : s.setup.places) {
        lua_getfield(L, -1, p.name.c_str());
        if (lua_isnil(L, -1)) {
            lua_pop(L, 1);
            lua_newtable(L);
            lua_pushvalue(L, -1);
            lua_setfield(L, -3, p.name.c_str());
        }
        lua_createtable(L, 0, 3);
        const std::pair<const char*, f32> numbers[] = {{"x", p.position.x}, {"y", p.position.y}, {"z", p.position.z}};
        for (const auto& [n, v] : numbers) {
            lua_pushnumber(L, v);
            lua_setfield(L, -2, n);
        }
        lua_rawseti(L, -2, lua_objlen(L, -2) + 1);
        lua_pop(L, 1);
    }
    s.refPlaces = lua_ref(L, -1); // stays on the stack for the freezer
    lua_newtable(L);
    s.refNoPlaces = lua_ref(L, -1);
}

reflect::TypeInfo eventTypeOf(reflect::ValueInfo& kind) {
    reflect::TypeInfo t{"RuleEvent", "RuleEvent", sizeof(Event), 0, {}};
    t.fields = {{"kind", "Kind", static_cast<u32>(offsetof(Event, kind)), 0, &kind},
                {"player", "Player", static_cast<u32>(offsetof(Event, player)), 0, &reflect::valueOf<i32>()},
                {"position", "Position", static_cast<u32>(offsetof(Event, position)), 0, &reflect::valueOf<Vec3>()},
                {"strength", "Strength", static_cast<u32>(offsetof(Event, strength)), 0, &reflect::valueOf<f32>()}};
    return t;
}

} // namespace

bool readSources(Sources& out) {
    out.clear();
    bool main = false;
    for (const AssetFile& f : listAssetFiles("rules", ".luau")) {
        Source s;
        s.name = fileStem(f.path);
        if (!readTextFile(f.path, s.text)) MEALKIT_ERROR("Cannot read %s", f.asset.c_str());
        main |= s.name == "main";
        out.push_back(std::move(s));
    }
    std::sort(out.begin(), out.end(), [](const Source& a, const Source& b) { return a.name < b.name; });
    return main;
}

u64 sourcesWriteTime() {
    u64 sum = 0;
    for (const AssetFile& f : listAssetFiles("rules", ".luau")) sum = sum * 1099511628211ull + fileWriteTime(f.path) + 1;
    return sum;
}

Rules::~Rules() { delete m; }

// A new machine with the files compiled, run once and frozen; nullptr and the mistakes when that fails
bool Rules::build(const Sources& sources, const Setup& setup, Impl*& out) {
    m_mistakes.clear();
    m_error.clear();
    const auto fail = [&] {
        const Mistake& f = m_mistakes.front();
        m_error = f.file.empty() ? f.text : f.file + ":" + std::to_string(f.line) + ": " + f.text;
        return false;
    };
    std::set<std::pair<std::string, int>> writers;
    auto s = std::make_unique<Impl>();
    s->setup = setup;
    s->setup.buttons.resize(std::min<size_t>(s->setup.buttons.size(), 32));
    s->physics = setup.physics;
    s->limits = setup.limits;
    s->hash = 14695981039346656037ull;
    bool hasMain = false;
    for (const Source& f : sources) {
        for (const std::string* text : {&f.name, &f.text})
            for (char c : *text)
                if (c != '\r') s->hash = (s->hash ^ static_cast<u8>(c)) * 1099511628211ull;
        s->hash = (s->hash ^ 0x100u) * 1099511628211ull;
        hasMain |= f.name == "main";
        s->files.push_back({f.name, compileFile(f, writers, m_mistakes), LUA_NOREF, false});
    }
    if (!hasMain) m_mistakes.push_back({"main.luau", 0, "assets/rules/main.luau is missing"});
    if (!m_mistakes.empty()) return fail();

    s->L = lua_newstate(Impl::alloc, s.get());
    s->loading = true;
    lua_State* L = s->L;
    lua_callbacks(L)->userdata = s.get();
    lua_callbacks(L)->interrupt = interrupt;
    lua_callbacks(L)->useratom = atomCallback;
    openLibraries(L);
    pushPlaces(*s);
    lua_settop(L, 0);
    std::string error;
    lua_getglobal(L, "require");
    lua_pushstring(L, "main");
    bool ok = call(*s, 1, 1, error);
    if (ok && !lua_istable(L, -1)) ok = false, error = "main.luau:0: the file must end with 'return rules'";
    ok = ok && readDeclarations(*s, error);
    if (ok) {
        Freezer freezer{L, writers, {}, {}};
        freezer.value(0);
        lua_pushvalue(L, LUA_GLOBALSINDEX);
        freezer.value(0);
        lua_pop(L, 1);
        for (const int ref : {s->refPlaces, s->refNoPlaces}) {
            lua_getref(L, ref);
            freezer.value(0);
            lua_pop(L, 1);
        }
        if (!freezer.error.empty()) ok = false, error = freezer.error;
    }
    if (!ok) {
        m_mistakes.push_back(mistakeOf(error));
        return fail();
    }
    s->loading = false;
    lua_settop(L, 0);
    lua_setsafeenv(L, LUA_GLOBALSINDEX, true);
    for (Impl::File& f : s->files) f.bytecode.clear();
    s->kindValue.kind = reflect::Kind::UInt;
    s->kindValue.size = sizeof(u32);
    s->kindValue.enumNames = s->eventNames;
    s->eventType = eventTypeOf(s->kindValue);
    out = s.release();
    return true;
}

bool Rules::load(const Sources& sources, const Setup& setup) {
    Impl* made = nullptr;
    if (!build(sources, setup, made)) return false;
    delete m;
    m = made;
    return true;
}

bool Rules::dead() const { return m && m->dead; }
u64 Rules::sourceHash() const { return m ? m->hash : 0; }
const PlayerChange* Rules::changes() const { return m->changes; }
const std::vector<Event>& Rules::events() const { return m->events; }
const std::vector<std::string>& Rules::eventNames() const { return m->eventNames; }
const std::vector<KindInfo>& Rules::kinds() const { return m->kindInfos; }
reflect::View Rules::view(const Event& event) const { return {&m->eventType, &event}; }
u32 Rules::cellsUsed() const { return m->used; }
u32 Rules::stepsLastTick() const { return m->steps; }
size_t Rules::memoryUsed() const { return m->memory; }

f32 Rules::playerSpeed(const u64* cells, u32 player) const {
    if (!m || player >= kMaxPlayers) return 1.0f;
    return static_cast<f32>(std::clamp(toDouble(cells[m->playerBase + player * m->playerStride + static_cast<u32>(m->speedField())]), 0.0, 100.0));
}

static void writeDefaults(const Rules::Impl& s, u64* cells) {
    std::memset(cells, 0, sizeof(u64) * s.setup.cells);
    cells[kHash] = s.hash;
    for (size_t i = 0; i < s.state.size(); ++i) cells[s.stateBase + i] = toCell(s.state[i].initial);
    for (u32 p = 0; p < kMaxPlayers; ++p)
        for (size_t i = 0; i < s.player.size(); ++i)
            if (!s.player[i].engine) cells[s.playerBase + p * s.playerStride + i] = toCell(s.player[i].initial);
}

void Rules::start(u64* cells, u64 seed, const PlayerView* players, u32 playerCount) {
    Impl& s = *m;
    writeDefaults(s, cells);
    cells[kRngInc] = (0xda3e39cb94b95bdbull << 1u) | 1u;
    pcg(cells);
    cells[kRng] += seed;
    pcg(cells);
    if (s.physics && s.hitSpeed > 0.0f) s.physics->setContactEvents(s.hitSpeed, kMaxEventsPerTick);
    s.events.clear();
    begin(s, cells, players, playerCount, true);
    m_error.clear();
    if (s.refStart != LUA_NOREF) {
        lua_getref(s.L, s.refStart);
        if (!call(s, 0, 0, m_error)) ++cells[kErrors];
    }
    endTick(s);
}

bool Rules::tick(u64* cells, const PlayerView* players, u32 playerCount, f64 dt) {
    Impl& s = *m;
    s.events.clear();
    begin(s, cells, players, playerCount, true);
    if (s.dead) {
        ++cells[kErrors]; // the state differs from the other players' from here on, so the engine's desync check reports it
        s.cells = nullptr;
        return false;
    }
    readBodies(s);
    lua_getref(s.L, s.refTick);
    lua_pushnumber(s.L, dt);
    const bool ok = call(s, 1, 0, m_error);
    if (!ok) ++cells[kErrors];
    endTick(s);
    return ok;
}

std::string Rules::hud(const u64* cells, const PlayerView* players, u32 playerCount, u32 player) {
    Impl& s = *m;
    if (s.refHud == LUA_NOREF || s.dead || player >= playerCount) return {};
    PlayerChange changes[kMaxPlayers]; // the tick's results stay as they are
    std::copy(std::begin(s.changes), std::end(s.changes), changes);
    const u32 steps = s.steps;
    begin(s, const_cast<u64*>(cells), players, playerCount, false);
    lua_getref(s.L, s.refHud);
    pushHandle(s.L, kTagPlayer, player);
    std::string text;
    if (call(s, 1, 1, text)) {
        size_t length = 0;
        const char* t = lua_tolstring(s.L, -1, &length);
        text.assign(t ? t : "", t ? length : 0);
        lua_pop(s.L, 1);
    } else {
        // Only this player's screen: a text that is too much work must not end the game's rules on one PC
        s.dead = false;
        lua_unref(s.L, s.refHud);
        s.refHud = LUA_NOREF;
        MEALKIT_ERROR("Rules: %s", text.c_str());
    }
    s.cells = nullptr;
    s.steps = steps;
    std::copy(std::begin(changes), std::end(changes), s.changes);
    return text;
}

bool Rules::reload(const Sources& sources, u64* cells) {
    Impl* made = nullptr;
    if (!build(sources, m->setup, made)) return false;
    Impl &a = *m, &b = *made;
    const std::vector<u64> before(cells, cells + b.setup.cells);
    const u64* old = before.data();
    writeDefaults(b, cells);
    for (u32 i = kRng; i < kHeaderCells; ++i) cells[i] = old[i];
    const auto copy = [&](const std::vector<Field>& ff, const u64* src, const std::vector<Field>& tf, u64* dst) {
        for (size_t t = 0; t < tf.size(); ++t)
            for (size_t f = 0; f < ff.size(); ++f)
                if (ff[f].name == tf[t].name && ff[f].type == tf[t].type && ff[f].choices == tf[t].choices) dst[t] = src[f];
    };
    copy(a.state, old + a.stateBase, b.state, cells + b.stateBase);
    for (u32 p = 0; p < kMaxPlayers; ++p) {
        copy(a.player, old + a.playerBase + p * a.playerStride, b.player, cells + b.playerBase + p * b.playerStride);
        cells[b.playerBase + (p + 1) * b.playerStride - 1] = old[a.playerBase + (p + 1) * a.playerStride - 1];
    }
    // Things keep their place in the list. A body is made again, since its size or weight may be what changed
    b.cells = cells;
    for (const Kind& ak : a.kinds) {
        const Kind* bk = nullptr;
        for (const Kind& k : b.kinds)
            if (k.info.name == ak.info.name) bk = &k;
        for (u32 i = 0; i < ak.info.max; ++i) {
            const u64* src = old + ak.base + i * ak.stride();
            if (ak.hasBody() && (src[0] & 3u) != kFree && a.physics) a.physics->destroy(static_cast<physics::BodyId>(src[1 + ak.fields.size() + kBodyId]));
            if (!bk || i >= bk->info.max) continue;
            u64* dst = cells + bk->base + i * bk->stride();
            dst[0] = src[0];
            if ((src[0] & 3u) == kFree) continue;
            for (size_t f = 0; f < bk->fields.size(); ++f) dst[1 + f] = toCell(bk->fields[f].initial);
            copy(ak.fields, src + 1, bk->fields, dst + 1);
            if (!bk->hasBody() || !b.physics) continue;
            u64* q = dst + 1 + bk->fields.size();
            if (ak.hasBody()) std::memcpy(q, src + 1 + ak.fields.size(), sizeof(u64) * kBodyCells);
            else q[kQw] = toCell(1.0);
            createBody(b, *bk, dst + 1);
            if (q[kBodyId] == physics::kInvalidBody) dst[0] = src[0] & ~u64{3}; // the world is full
        }
    }
    b.cells = nullptr;
    if (b.physics && b.hitSpeed > 0.0f) b.physics->setContactEvents(b.hitSpeed, kMaxEventsPerTick);
    delete m;
    m = made;
    return true;
}

void Rules::things(const u64* cells, std::vector<ThingView>& out) const {
    out.clear();
    for (size_t k = 0; k < m->kinds.size(); ++k) {
        const Kind& kind = m->kinds[k];
        for (u32 i = 0; i < kind.info.max; ++i) {
            const u64* c = cells + kind.base + i * kind.stride();
            if ((c[0] & 3u) == kFree) continue;
            ThingView t{static_cast<u32>(k), i, handleGeneration(c[0]), cellVec(c + 1), {}, physics::kInvalidBody};
            if (kind.hasBody()) {
                t.rotation = bodyRotation(kind, c + 1);
                t.body = static_cast<physics::BodyId>(c[1 + kind.fields.size() + kBodyId]);
            }
            out.push_back(t);
        }
    }
}

f64 Rules::number(const u64* cells, const std::string& path) const {
    if (path.starts_with("state.")) {
        for (size_t i = 0; i < m->state.size(); ++i)
            if (m->state[i].name == path.substr(6)) return toDouble(cells[m->stateBase + i]);
    } else if (path.starts_with("player.") && path.size() > 9) {
        const u32 p = static_cast<u32>(path[7] - '0');
        for (size_t i = 0; i < m->player.size() && p < kMaxPlayers; ++i)
            if (m->player[i].name == path.substr(9) && !m->player[i].engine) return toDouble(cells[m->playerBase + p * m->playerStride + i]);
    }
    return std::nan("");
}

void Rules::playerValues(const u64* cells, u32 player, Values& out) const {
    out.clear();
    for (size_t i = static_cast<size_t>(m->speedField()) + 1; i < m->player.size() && player < kMaxPlayers; ++i) // behind the built-in ones
        out.emplace_back(m->player[i].name, toDouble(cells[m->playerBase + player * m->playerStride + i]));
}

void Rules::thingValues(const u64* cells, const ThingView& thing, Values& out) const {
    out.clear();
    if (thing.kind >= m->kinds.size()) return;
    const Kind& k = m->kinds[thing.kind];
    if (thing.slot >= k.info.max) return;
    const u64* c = cells + k.base + thing.slot * k.stride() + 1;
    for (size_t i = k.hasBody() ? 6 : 3; i < k.fields.size(); ++i) out.emplace_back(k.fields[i].name, toDouble(c[i])); // behind the place and speed
}

void Rules::describe(const u64* cells, u32 playerCount, std::vector<std::pair<std::string, std::string>>& out) const {
    out.clear();
    const auto add = [&](const std::string& name, const Field& f, u64 cell) {
        const f64 v = toDouble(cell);
        char number[32];
        std::snprintf(number, sizeof(number), "%.6g", v);
        out.emplace_back(name, f.type == Type::Bool ? (v != 0 ? "true" : "false") : f.type == Type::Choice ? f.choices[static_cast<size_t>(v)] : number);
    };
    for (size_t i = 0; i < m->state.size(); ++i) add("state." + m->state[i].name, m->state[i], cells[m->stateBase + i]);
    for (u32 p = 0; p < std::min(playerCount, kMaxPlayers); ++p)
        for (size_t i = 0; i < m->player.size(); ++i)
            if (!m->player[i].engine)
                add("player." + std::to_string(p) + "." + m->player[i].name, m->player[i], cells[m->playerBase + p * m->playerStride + i]);
}

void checkFile(std::string_view text, const std::string& label, std::vector<std::string>& problems) {
    Sources sources;
    readSources(sources);
    const std::string name = fileStem(label);
    const auto it = std::find_if(sources.begin(), sources.end(), [&](const Source& s) { return s.name == name; });
    if (it != sources.end()) it->text = text;
    else sources.push_back({name, std::string(text)});
    Rules rules;
    Setup setup;
    setup.cells = 1u << 20; // the game's own number shows when it starts
    rules.load(sources, setup);
    const std::string folder = label.substr(0, label.size() - std::min(label.size(), fileStem(label).size() + 5)); // 5: ".luau"
    for (const Mistake& m : rules.mistakes()) {
        const std::string file = m.file.empty() ? label : folder + m.file;
        problems.push_back(file + (m.line > 0 ? "(" + std::to_string(m.line) + ")" : "") + ": " + m.text);
    }
}

} // namespace mealkit::rules
