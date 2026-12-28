#pragma once

#include "mealkit/core/Math.h"
#include "mealkit/core/Reflect.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <new>
#include <string>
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
// A system that reads files of its own (dialogue scripts) names their folder and turns their text into one read-only object:
//
//       system.files<Script, &build>("dialogue", ".dialogue"); // bool build(Script&, const std::vector<SourceFile>&, FileNames&, errors)
//       system.named = {"start"};                              // actions whose flow row says which one (`with guard.hello`)
//
// The functions see only their own state and the context, never the game. mealkit/core/Composition.h runs them.
namespace mealkit::systems {

inline constexpr u32 kNoObject = 0xFFFFFFFFu;

struct Event {
    u32 event = 0; // index into Info::events of the system that reported it
    u32 slot = 0;  // the object (its Pool slot)
    u32 other = kNoObject; // a second object (who entered a zone)
    f32 value = 1.0f;      // what a flow row's amount is multiplied by (the points of a periodic tick)
    const char* name = nullptr; // for events named in the system's files (<<event open_gate>>): what a flow row's `from` picks. Lives in the files' data
};

// One file of a system that reads its own (Info::files), in listAssetFiles order: the same on every peer
struct SourceFile {
    std::string asset; // "dialogue/guard.dialogue"
    std::string text;
};
// The names those files define, for checking flow rows and for the editor's lists
struct FileNames {
    std::vector<std::string> with;   // what a flow row's `with` may say (conversations)
    std::vector<std::string> events; // Event::name values, picked with `from`
};

// What the caller hands a system. Not state: filled again every tick.
struct Context {
    u32 tick = 0;
    const void* tuning = nullptr; // the system's tuning type (nullptr if it declares none)
    std::vector<Event>* events = nullptr;
    const void* data = nullptr; // what the system made of its files (nullptr if it reads none)
    const char* name = nullptr; // for an action in Info::named: which one (the flow row's `with`, checked against the files' names)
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
    template <class T>
    const T& dataAs() const {
        return *static_cast<const T*>(data);
    }
    void emit(u32 event, u32 slot, u32 other = kNoObject, f32 value = 1.0f, const char* eventName = nullptr) {
        if (events) events->push_back({event, slot, other, value, eventName});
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
    bool elsewhere = false; // a view system this binary is built without (the headless one): known by name, its settings aren't checked
    std::vector<const char*> kinds; // object kinds it may attach to (empty = any)
    std::vector<const char*> after; // systems that step before it when both are composed
    u64 (*members)(const void* state) = nullptr; // areas: who is inside, one bit per visitor slot (flow target Inside)
    f32 (*output)(const void* state, u32 output) = nullptr;
    void (*input)(void* state, u32 input, f32 value) = nullptr; // before every step of this system
    // Files the system reads (an asset folder and an extension; the folder's files are in the content hash). The runner reads them
    // when the match is set up and `load` turns them into one read-only object, Context::data. Problems name the file and line.
    const char* fileFolder = nullptr;
    const char* fileExtension = nullptr;
    std::shared_ptr<const void> (*load)(const std::vector<SourceFile>&, FileNames&, std::vector<std::string>& errors) = nullptr;
    std::vector<const char*> named; // actions that need Context::name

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
    template <class T, bool (*F)(T&, const std::vector<SourceFile>&, FileNames&, std::vector<std::string>&)>
    void files(const char* folder, const char* extension) {
        fileFolder = folder;
        fileExtension = extension;
        load = [](const std::vector<SourceFile>& sources, FileNames& names, std::vector<std::string>& errors) -> std::shared_ptr<const void> {
            auto made = std::make_shared<T>();
            F(*made, sources, names, errors);
            return made;
        };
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
inline MEALKIT_MODULE_LOCAL std::vector<Info>& moduleSystems() {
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

// The view systems of the game's modules in a binary built without view code ("screens,camrig": cmake finds their MEALKIT_SYSTEM
// lines and passes MEALKIT_VIEW_SYSTEMS), so the same game.compose passes there. Names already registered are left alone.
inline void registerElsewhere(const char* names) {
    std::vector<Info>& list = moduleSystems();
    for (const char* at = names; *at;) {
        const char* end = std::strchr(at, ',');
        if (!end) end = at + std::strlen(at);
        static std::vector<std::unique_ptr<std::string>> kept; // Info::name points at them
        std::string name(at, end);
        at = *end ? end + 1 : end;
        if (name.empty() || find(name.c_str())) continue;
        kept.push_back(std::make_unique<std::string>(std::move(name)));
        Info info;
        info.name = kept.back()->c_str();
        info.view = info.elsewhere = true;
        size_t place = 0;
        while (place < list.size() && std::strcmp(list[place].name, info.name) < 0) ++place;
        list.insert(list.begin() + static_cast<std::ptrdiff_t>(place), std::move(info));
    }
}

} // namespace mealkit::systems

// In a .cpp only (one definition). id is any unique identifier, name is what composition data writes.
#define MEALKIT_SYSTEM(id, name)                                                                                       \
    static void mealkitDescribeSystem_##id(::mealkit::systems::Info& system);                                          \
    [[maybe_unused]] static const bool mealkitSystemRegistered_##id =                                                  \
        ::mealkit::systems::registerSystem(name, &mealkitDescribeSystem_##id);                                         \
    static void mealkitDescribeSystem_##id([[maybe_unused]] ::mealkit::systems::Info& system)
