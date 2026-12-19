#pragma once

#include "mealkit/core/Math.h"
#include "mealkit/core/Reflect.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>
#include <type_traits>
#include <cstddef>
#include <vector>

// System registry for module composition (docs/DECISIONS.md 2026-12-03, docs/MODULES.md "Registered systems"). A source module
// or a game system describes itself once in a sim/ .cpp, and composition data picks it by name:
//
//   MEALKIT_SYSTEM(cooldown, "cooldown") {
//       system.component<cooldown::Cooldown>();      // one per attached object (MEALKIT_STRUCT)
//       system.tuningType<cooldown::Tuning>();
//       system.events = {"used", "ready"};           // reported with context.emit(index, slot)
//       system.actions = {"use", "reset"};
//       system.onStep<cooldown::Cooldown, &step>();  // void step(Context&, Components<Cooldown>)
//       system.onAct<cooldown::Cooldown, &act>();    // bool act(Context&, Cooldown&, u32 slot, u32 action, f32 amount)
//       system.outputs = {"ratio"};                  // values others of the same object can be fed from, with onOutput;
//   }                                                // `inputs` with onInput for values this system can be fed
//
// Two lists restrict how it is composed (checked when the match is set up): `kinds` (object kinds it may attach to,
// empty = any) and `after` (systems that must be earlier in `order` when the composition also uses them).
//
// The functions see only their own state and the context, never the game. mealkit/core/Composition.h runs them.
namespace mealkit::systems {

inline constexpr u32 kNoObject = 0xFFFFFFFFu;

struct Event {
    u32 event = 0; // index into Info::events of the system that reported it
    u32 slot = 0;  // the object (its Pool slot)
    u32 other = kNoObject; // a second object (who entered a zone)
    f32 value = 1.0f;      // what a flow row's amount is multiplied by (the points of a periodic tick)
};

// What the caller hands a system. Not state: filled again every tick.
struct Context {
    u32 tick = 0;
    const void* tuning = nullptr; // the system's tuning type (nullptr if it declares none)
    std::vector<Event>* events = nullptr;
    // For an action run by a flow row: how long its effect lasts (0 = until the system's own end action) and who asks,
    // the same for rows that belong together, so a start and its stop match
    u32 duration = 0;
    u32 source = 0;
    // Positions of what can enter areas, with their slots (for systems like zones)
    const Vec3* points = nullptr;
    const u32* pointSlots = nullptr;
    u32 pointCount = 0;

    template <class T>
    const T& tuningAs() const {
        return *static_cast<const T*>(tuning);
    }
    void emit(u32 event, u32 slot, u32 other = kNoObject, f32 value = 1.0f) {
        if (events) events->push_back({event, slot, other, value});
    }
};

// One system's components: items[slot], used only where live[slot] is not 0
template <class T>
struct Components {
    T* items = nullptr;
    const u8* live = nullptr;
    u32 count = 0;

    template <class F>
    void forEach(F&& f) const { // in slot order
        for (u32 i = 0; i < count; ++i)
            if (live[i]) f(items[i], i);
    }
};

struct Info {
    const char* name = nullptr; // "health", "objects.itemSpawn", "game.fuse"
    const reflect::TypeInfo* state = nullptr;  // component type, nullptr = none
    const reflect::ValueInfo* value = nullptr; // the same type, as a value
    void (*construct)(void* at) = nullptr;     // a component with its defaults
    const reflect::TypeInfo* tuning = nullptr; // nullptr = none
    std::vector<const char*> events;
    std::vector<const char*> actions;
    void (*init)(Context&, void* state, u32 slot) = nullptr; // a component was attached
    void (*step)(Context&, void* states, const u8* live, u32 count) = nullptr; // once per tick
    bool (*act)(Context&, void* state, u32 slot, u32 action, f32 amount) = nullptr; // false: nothing happened
    // Values other systems of the same object can read, and ones that can be fed from them (game.compose "input @system.output")
    std::vector<const char*> outputs;
    std::vector<const char*> inputs;
    // Scope (docs/DECISIONS.md 2026-12-06). Object (default): one component per object of the kinds that use it. Match: one
    // component for the whole match, kept by the runner on the reserved kind "Match" (slot 0); the composition says
    // `kind Match` and the game need not list it. View: no component and no step; the composition only turns it on and gives
    // its settings, which view code reads with Runner::viewSettings. View systems stay out of the state hash and the order.
    bool match = false;
    bool view = false;
    std::vector<const char*> kinds; // object kinds it may attach to (empty = any)
    std::vector<const char*> after; // systems that step before it when both are composed
    u64 (*members)(const void* state) = nullptr; // areas: who is inside, one bit per visitor slot (flow target Inside)
    f32 (*output)(const void* state, u32 output) = nullptr;
    void (*input)(void* state, u32 input, f32 value) = nullptr; // before every step of this system

    template <class T>
    void component() {
        static_assert(std::is_trivially_copyable_v<T> && !reflect::hasStringField<T>(),
                      "component types are simulation state: plain data without strings");
        static_assert(alignof(T) <= alignof(std::max_align_t));
        state = &reflect::typeOf<T>();
        value = &reflect::valueOf<T>();
        construct = [](void* at) { new (at) T(); };
    }
    template <class T>
    void tuningType() {
        tuning = &reflect::typeOf<T>();
    }
    template <class T, void (*F)(Context&, T&, u32)>
    void onInit() {
        init = [](Context& c, void* s, u32 slot) { F(c, *static_cast<T*>(s), slot); };
    }
    template <class T, void (*F)(Context&, Components<T>)>
    void onStep() {
        step = [](Context& c, void* s, const u8* live, u32 count) { F(c, {static_cast<T*>(s), live, count}); };
    }
    template <class T, u64 (*F)(const T&)>
    void onMembers() {
        members = [](const void* s) { return F(*static_cast<const T*>(s)); };
    }
    template <class T, f32 (*F)(const T&, u32)>
    void onOutput() {
        output = [](const void* s, u32 index) { return F(*static_cast<const T*>(s), index); };
    }
    template <class T, void (*F)(T&, u32, f32)>
    void onInput() {
        input = [](void* s, u32 index, f32 value) { F(*static_cast<T*>(s), index, value); };
    }
    template <class T, bool (*F)(Context&, T&, u32, u32, f32)>
    void onAct() {
        act = [](Context& c, void* s, u32 slot, u32 action, f32 amount) { return F(c, *static_cast<T*>(s), slot, action, amount); };
    }
};

// Systems declared in this binary (game exe or game DLL), sorted by name: static initialization order differs between builds,
// so it must not show.
MEALKIT_MODULE_LOCAL inline std::vector<Info>& moduleSystems() {
    static std::vector<Info> list;
    return list;
}

inline const Info* find(const char* name) {
    for (const Info& info : moduleSystems())
        if (std::strcmp(info.name, name) == 0) return &info;
    return nullptr;
}

inline bool registerSystem(const char* name, void (*describe)(Info&)) {
    std::vector<Info>& list = moduleSystems();
    size_t at = 0;
    while (at < list.size() && std::strcmp(list[at].name, name) < 0) ++at;
    if (at < list.size() && std::strcmp(list[at].name, name) == 0) {
        std::fprintf(stderr, "MEALKIT_SYSTEM: two systems named '%s'\n", name);
        std::abort();
    }
    Info info;
    info.name = name;
    describe(info);
    list.insert(list.begin() + static_cast<std::ptrdiff_t>(at), std::move(info));
    return true;
}

} // namespace mealkit::systems

// In a .cpp only (one definition). id is any unique identifier, name is what composition data writes.
#define MEALKIT_SYSTEM(id, name)                                                                                       \
    static void mealkitDescribeSystem_##id(::mealkit::systems::Info& system);                                          \
    [[maybe_unused]] static const bool mealkitSystemRegistered_##id =                                                  \
        ::mealkit::systems::registerSystem(name, &mealkitDescribeSystem_##id);                                         \
    static void mealkitDescribeSystem_##id([[maybe_unused]] ::mealkit::systems::Info& system)
