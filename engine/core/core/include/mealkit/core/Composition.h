#pragma once

#include "mealkit/core/SystemRegistry.h"

#include <initializer_list>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Module composition (docs/MODULES.md "Composition", docs/DECISIONS.md 2026-12-03): assets/game.compose says which object kind
// has which registered system, with which settings, and in what order the systems step. The Runner executes it.
//
//   @format compose 1
//   kind Pawn
//     use cooldown
//       length 0.5          # a field of the system's tuning, as written in .tuning
//   kind Fighter
//     use effects
//     use health
//       maxHealth @effects.maxHealth   # an input fed from another system of the same object, before every step
//   order
//     cooldown
//     flow                # where the flow rows run (only needed with rows)
//
// Flow rows (assets/tables/flow.table, one event -> one action) link systems: the game declares the table with
// MEALKIT_TABLE(FlowRow, "tables/flow.table", 0) and hands the loaded rows to Runner::setFlow.
//
// The game keeps a ComponentStore in its WorldState (MEALKIT_FIELD), so components are hashed, snapshotted and shown like other
// state, and a Runner beside it (not state: set up the same way on every peer when the match starts):
//   runner.setup(composition, {"Pawn"}, state.parts, errors);          // World::reset: the kinds the game has
//   runner.sync(state.parts, "Pawn", state.pawns, tick);               // at match start and after Pool::endTick
//   runner.act(state.parts, "Pawn", id, "cooldown", "use", 0, tick);   // from game code (a new object gets its component here too)
//   runner.step(state.parts, tick);                                         // once per tick
// Objects that are not in a Pool (scene objects, player slots) get their components with place, once at match start.
namespace mealkit::systems {

// Who a flow row's action is for: the object that reported the event, the other object in it (who entered a zone),
// every visitor of this tick (Runner::setVisitors), or the visitors inside the reporting object's area (Info::members).
// A row whose action belongs to a system that only the match has (kind Match) is for the match, whatever it says
MEALKIT_ENUM(FlowTarget, mealkit::u8, Self, Other, All, Inside);

// One row of the event -> action table
MEALKIT_STRUCT(FlowRow) {
    MEALKIT_FIELD(std::string, when, "", "Event|system.event|pick=list:flow.when");
    MEALKIT_FIELD(std::string, also, "", "Also needs (the same object reported this event in the tick, empty: none)|system.event|pick=list:flow.when");
    MEALKIT_FIELD(std::string, from, "", "Only from objects with this tag, or only the event of this name (empty: any)");
    MEALKIT_FIELD(std::string, run, "", "Action|system.action|pick=list:flow.run");
    MEALKIT_FIELD(std::string, with, "", "Which one, for actions that need it (the conversation dialogue.start opens)|pick=list:flow.with");
    MEALKIT_FIELD(FlowTarget, target, FlowTarget::Self, "For (the object, the other one, all visitors, those inside)");
    MEALKIT_FIELD(std::string, to, "", "For the objects with this tag instead (a door, a lift; empty: Target decides)|pick=list:flow.from");
    MEALKIT_FIELD(mealkit::f32, amount, 1.0f, "Amount (times the event's value, 1 for most)");
    MEALKIT_FIELD(mealkit::Ticks, duration, {}, "Lasts (s, 0: until stopped)");
};

struct Composition;

// The reserved kind of match and view systems: the match itself, one object in slot 0. The game doesn't list it.
inline constexpr const char* kMatchKind = "Match";

// What the flow rows did lately, newest last, for the editor's [State] panel. Not state: filled by Runner::step on the thread
// that steps the match; a replayed tick replaces what it and later ticks wrote.
struct FlowTrace {
    u32 tick = 0;
    std::string text; // "<row>: <when> <kind> #<slot> -> <run> <kind> #<slot>"
};
inline constexpr size_t kFlowTraceLines = 64;
const std::vector<FlowTrace>& flowTrace();

// What one flow row did in this match, for the editor's event graph. Not state, kept like FlowTrace.
struct FlowActivity {
    std::string row;
    std::vector<u32> runs;       // ticks it ran in, newest last, one entry per object it was for; the last kFlowRunsKept
    u32 heard = kNoObject;       // the last tick its event came (with the right `from`), also when `also` was missing. kNoObject: never
    bool nothing = false;        // the last run's action said that nothing happened
};
inline constexpr size_t kFlowRunsKept = 100;
const std::vector<FlowActivity>& flowActivity(); // rows that were heard at least once, in no order

// The source with its `order` section rewritten to `order`, for editors. Comment lines stay with the name below them;
// a name that was not there is added, one not in `order` is dropped.
std::string withOrder(std::string_view source, const std::vector<std::string>& order);

// The names a system's files define (empty for systems that read none), for editors' lists
FileNames fileNames(const Info& system);

// Events reported by flow actions are handled in the same tick, at most this many steps deep
inline constexpr u32 kMaxFlowWaves = 4;

struct Composition {
    struct Use {
        std::string system;
        std::vector<std::pair<std::string, std::string>> settings; // tuning field, value text
    };
    struct Kind {
        std::string name;
        std::vector<Use> uses;
    };
    std::vector<Kind> kinds;
    std::vector<std::string> order;
};

// One thing a match would refuse, with what it is about, so an editor can offer to fix it (CompositionFix.h). Only `text` is always set.
struct Mistake {
    enum class Type : u8 {
        Other,         // nothing to offer
        UnknownSystem, // `system` under `kind`
        NeedsMatch,    // a match or view system under another kind
        WrongKind,     // `system` can't be attached to `kind`
        UnknownSetting, // `name` is no field of `system`'s tuning
        BadValue,      // `name` is one, but doesn't take `value`
        UnknownInput,  // `name` is fed from another system but is no input
        UnknownOutput, // `value` (@system.output) names none
        OnlyInOrder,   // `system` is in the order, no kind uses it
        NotInOrder,    // the other way round
        OrderAfter,    // `value` must step before `system`
        NoFlowStep,    // there are rows but no `flow` in the order
        UsedTwice,     // `system` twice under `kind`
        OrderedTwice,  // `system` twice in the order
        RowName,       // flow row `row`: its field `name` (when, also, run, with) says `value`
        RowNobodyInside, // flow row `row`: target Inside without an area system
    };
    Type type = Type::Other;
    std::string text;
    std::string kind, system, name, value, row;
};

// false with "path(line): message" lines in errors
bool parseComposition(std::string_view source, const std::string& path, Composition& out, std::vector<std::string>& errors);
bool parseComposition(std::string_view source, const std::string& path, Composition& out, std::vector<Mistake>& mistakes);
// Reads the project's assets/game.compose. A missing file is an error.
bool loadComposition(Composition& out, std::vector<std::string>& errors);

// What the reflection system sees a component as when it can't ask per slot (the editor's [State] panel)
MEALKIT_STRUCT(AnyComponent) {};

// The components of a match: one column per (kind, system) with a component, indexed by the object's Pool slot
class ComponentStore {
public:
    static const reflect::ContainerOps& reflectOps();
    using value_type = AnyComponent;

    // The component of the object in `slot`, nullptr if it has none (or T is not the system's component type)
    template <class T>
    const T* find(const char* kind, u32 slot, const char* system) const {
        return static_cast<const T*>(find(kind, slot, system, reflect::typeOf<T>()));
    }
    // The same, to change it from game code (a round reset)
    template <class T>
    T* edit(const char* kind, u32 slot, const char* system) {
        return const_cast<T*>(find<T>(kind, slot, system));
    }

    // A value of the object in `slot` by its output name ("speed", "healthRatio"), whichever system gives it: game rules and the
    // view read it without knowing the module, so adding or removing the module needs no game code. The first system of the kind
    // (in game.compose order) with that output counts; fallback when there is none or the object has no component yet.
    // Outputs with the same name mean the same thing in every module (docs/MODULES.md "Output names").
    f32 value(const char* kind, u32 slot, const char* output, f32 fallback) const;

private:
    friend class Runner;
    struct Column {
        const Info* info = nullptr;
        std::string kind;
        std::vector<u8> items;       // capacity * info->state->size
        std::vector<u8> live;        // 1 = attached
        std::vector<u32> generation; // of the object it is attached to
        u32 capacity() const { return static_cast<u32>(live.size()); }
        void resize(u32 capacity) {
            items.resize(static_cast<size_t>(capacity) * info->state->size, 0);
            live.resize(capacity, 0);
            generation.resize(capacity, 0);
        }
        void* at(u32 slot) { return items.data() + static_cast<size_t>(slot) * info->state->size; }
        const void* at(u32 slot) const { return items.data() + static_cast<size_t>(slot) * info->state->size; }
    };
    const void* find(const char* kind, u32 slot, const char* system, const reflect::TypeInfo& type) const;
    const Column* columnOf(u32& slot) const; // flat slot (all columns in a row) → column and slot inside it

    std::vector<Column> m_columns;
};

class Runner {
public:
    // An event a system reported this tick
    struct Fired {
        const Info* system;
        const char* kind;
        Event event;
    };

    // Checks the composition against the systems of this binary and makes empty columns in store. On false (errors say why)
    // the store and the runner are left empty. kinds: the object kinds the game syncs.
    // Inline so the systems looked up are the ones of the calling binary: in the editor they are registered in the game DLL,
    // not in mealkit.dll (like reflect::moduleObjectTypes).
    bool setup(const Composition& composition, const std::vector<const char*>& kinds, ComponentStore& store,
               std::vector<std::string>& errors) {
        return setupWith(moduleSystems(), composition, kinds, store, errors);
    }

    // Puts an edited composition and flow table into the running match, between two ticks (solo play only: on one peer it is a
    // desync; game code calls it from GameInstance::reloadData, for the real and the shadow World alike). A system that stays
    // keeps its components and steps on with the new settings; one that is new to a kind is attached to the objects that have
    // the kind's other systems; one taken off loses its components. Files (Info::files) are read again. Tags and visitors stay.
    // On false (errors say why) the match goes on as it was.
    template <class TableT>
    bool reload(const Composition& composition, const TableT& table, ComponentStore& store, u32 tick, std::vector<std::string>& errors) {
        std::vector<const FlowRow*> rows;
        for (u32 i = 0; i < table.size(); ++i) rows.push_back(&table[i]);
        return reloadWith(moduleSystems(), composition, rows, table.ids, store, tick, errors);
    }

    // For editors: what would be refused at match start, with the systems of a game binary. The object kinds are taken
    // from the composition (only the game knows which it has). Flow rows are checked once the composition passes.
    static void check(const std::vector<Info>& systems, const Composition& composition, const std::vector<const FlowRow*>& rows,
                      const std::vector<std::string>& ids, std::vector<std::string>& errors);
    static void check(const std::vector<Info>& systems, const Composition& composition, const std::vector<const FlowRow*>& rows,
                      const std::vector<std::string>& ids, std::vector<Mistake>& mistakes);

    // Attaches components to objects that appeared in the kind's Pool and removes those of objects that are gone.
    // Columns follow the Pool's capacity (it may grow). Call after Pool::endTick (and once at match start).
    template <class PoolT>
    void sync(ComponentStore& store, const char* kind, const PoolT& pool, u32 tick) {
        for (size_t c = 0; c < store.m_columns.size(); ++c) {
            ComponentStore::Column& column = store.m_columns[c];
            if (column.kind != kind) continue;
            if (column.capacity() < pool.capacity()) column.resize(pool.capacity());
            u32 next = 0;
            for (const auto entry : pool) { // slot order
                for (; next < entry.id.slot && next < column.capacity(); ++next) column.live[next] = 0;
                attach(store, c, entry.id.slot, entry.id.generation, tick);
                next = entry.id.slot + 1;
            }
            for (; next < column.capacity(); ++next) column.live[next] = 0;
        }
    }

    // The flow rows (a Table<FlowRow>), checked against what setup attached; call after setup. false (errors say why)
    // leaves no rows.
    template <class TableT>
    bool setFlow(const TableT& table, std::vector<std::string>& errors) {
        std::vector<const FlowRow*> rows;
        for (u32 i = 0; i < table.size(); ++i) rows.push_back(&table[i]);
        return setFlowRows(rows, table.ids, errors);
    }

    // Gives the object in `slot` the kind's components, once at match start (for objects that are not in a Pool)
    void place(ComponentStore& store, const char* kind, u32 slot, u32 tick);
    // The same, then sets one system's component to `value` (a zone's area from its scene object). false if the kind
    // doesn't use the system.
    template <class T>
    bool place(ComponentStore& store, const char* kind, u32 slot, const char* system, const T& value, u32 tick) {
        place(store, kind, slot, tick);
        T* at = store.edit<T>(kind, slot, system);
        if (at) *at = value;
        return at != nullptr;
    }
    // Names an object for flow rows with `from`. Like the composition, the same on every peer (not state).
    void tag(const char* kind, u32 slot, const std::string& name);
    // true if a flow row has this `from`
    bool listens(const std::string& from) const;

    // What can enter areas this tick (Context::points) and what flow targets Other and All mean: objects of `kind`
    // with their slots (below 64 for zones). Call before step.
    void setVisitors(const char* kind, const u32* slots, const Vec3* points, u32 count);

    // Performs a system's action on one object (id: its Pool id, still alive). An object made this tick, which Pool iteration
    // doesn't show yet, gets its component first. false if the kind doesn't use the system or nothing happened.
    template <class IdT>
    bool act(ComponentStore& store, const char* kind, IdT id, const char* system, const char* action, f32 amount, u32 tick,
             const char* name = nullptr) { // name: which one, for actions that need it (the quest of quest.start)
        return actOn(store, kind, id.slot, id.generation, system, action, amount, tick, name);
    }
    // The same for a system of the match itself (kind Match)
    bool actMatch(ComponentStore& store, const char* system, const char* action, f32 amount, u32 tick, const char* name = nullptr) {
        return actOn(store, kMatchKind, 0, 1, system, action, amount, tick, name);
    }
    // Steps the systems in the composition's order, and runs the flow rows where the order says `flow`. Systems named in
    // stepByGame are left out.
    void step(ComponentStore& store, u32 tick);

    // Systems the game steps itself, with stepSystem, at the point in its own rules where what they need is known (the order of
    // the game's rules is part of the rules, and the systems see only their own state: the game writes their inputs just
    // before). A hand-stepped system still belongs in `order` (it is checked like the others, its wires are fed when it
    // steps). Call before setup; it stays for the runner's life. Docs: docs/DECISIONS.md 2026-12-19.
    void stepByGame(std::initializer_list<const char*> systems) {
        m_byGame.assign(systems.begin(), systems.end());
    }
    // Steps one system by name (every column that has it, in the composition's order) and collects its events. Only for
    // systems named in stepByGame.
    void stepSystem(ComponentStore& store, u32 tick, const char* system);

    // The settings a view system was given in game.compose (`use screens` with its fields), nullptr if it isn't used or is
    // not of type T. For view code: the simulation never reads them. Inline for the same reason as setup.
    template <class T>
    const T* viewSettings(const char* system) const {
        for (const auto& [info, tuning] : m_views)
            if (std::strcmp(info->name, system) == 0 && info->tuning == &reflect::typeOf<T>())
                return static_cast<const T*>(tuning.data());
        return nullptr;
    }
    // The settings a match system was given in game.compose, for the game's own rules and its view (who is on whose side, how
    // long a round is). The same on every peer: the composition is in the content hash. nullptr if it isn't used or is not of
    // type T. Inline for the same reason as setup.
    template <class T>
    const T* matchSettings(const char* system) const {
        for (size_t i = 0; i < m_used.size(); ++i) // m_used and m_tuning have one entry per column
            if (m_used[i]->match && std::strcmp(m_used[i]->name, system) == 0 && m_used[i]->tuning == &reflect::typeOf<T>())
                return static_cast<const T*>(m_tuning[i].data());
        return nullptr;
    }
    // What a composed system made of its files (Info::files), for view code: the dialogue scripts. nullptr if it isn't used or
    // reads none. T is the type the system gave to `files`.
    template <class T>
    const T* fileData(const char* system) const {
        for (size_t i = 0; i < m_used.size(); ++i)
            if (m_files[i] && std::strcmp(m_used[i]->name, system) == 0) return static_cast<const T*>(m_files[i]->data.get());
        return nullptr;
    }
    // true if game.compose uses the system (view systems included)
    bool uses(const char* system) const {
        for (const Info* info : m_used)
            if (std::strcmp(info->name, system) == 0) return true;
        for (const auto& view : m_views)
            if (std::strcmp(view.first->name, system) == 0) return true;
        return false;
    }

    // Events of this tick's step and act calls, in order. Cleared by clearEvents (start of the tick). Not state.
    const std::vector<Fired>& events() const { return m_events; }
    void clearEvents() { m_events.clear(); }

private:
    bool setupWith(const std::vector<Info>& systems, const Composition& composition, const std::vector<const char*>& kinds,
                   ComponentStore& store, std::vector<std::string>& errors);
    bool build(const std::vector<Info>& systems, const Composition& composition, const std::vector<const char*>& kinds,
               ComponentStore& store, std::vector<Mistake>& mistakes);
    bool reloadWith(const std::vector<Info>& systems, const Composition& composition, const std::vector<const FlowRow*>& rows,
                    const std::vector<std::string>& ids, ComponentStore& store, u32 tick, std::vector<std::string>& errors);
    bool actOn(ComponentStore& store, const char* kind, u32 slot, u32 generation, const char* system, const char* action, f32 amount,
               u32 tick, const char* name);
    void attach(ComponentStore& store, size_t column, u32 slot, u32 generation, u32 tick);
    bool setFlowRows(const std::vector<const FlowRow*>& rows, const std::vector<std::string>& ids,
                     std::vector<std::string>& errors);
    bool buildFlow(const std::vector<const FlowRow*>& rows, const std::vector<std::string>& ids, std::vector<Mistake>& mistakes);
    void runFlow(ComponentStore& store, u32 tick);
    Context context(size_t column, u32 tick);
    void collect(const ComponentStore& store, size_t column);

    static constexpr size_t kFlowStep = static_cast<size_t>(-1);
    struct Link {
        const Info* when = nullptr;
        u32 event = 0;
        const Info* also = nullptr; // a second event the same object must have reported this tick (nullptr = none)
        u32 alsoEvent = 0;
        const Info* run = nullptr;
        u32 action = 0;
        FlowTarget target = FlowTarget::Self;
        std::string from;
        std::string to;   // tag of the objects it is for ("" = target decides)
        std::string with; // which one, for actions in Info::named
        std::string row; // its id, for the trace
        f32 amount = 0;
        u32 duration = 0;
        u32 source = 0; // from the tag; 0 = from the object that reported the event
    };
    // `to`'s input is `from`'s output, for the same object
    struct Wire {
        size_t from = 0, to = 0; // columns
        u32 output = 0, input = 0;
    };
    void feed(ComponentStore& store, size_t column);
    void stepColumn(ComponentStore& store, size_t column, u32 tick);
    bool steppedByGame(const Info& info) const;

    struct Tag {
        std::string kind;
        u32 slot = 0;
        std::string name;
    };

    struct Files { // what a system made of its files, shared by its columns
        std::shared_ptr<const void> data;
        FileNames names;
    };

    std::vector<Link> m_links;
    std::vector<Wire> m_wires;
    std::vector<Tag> m_tags;
    std::vector<std::string> m_byGame; // stepByGame: not part of setup, set by the game before it
    std::vector<const Info*> m_used; // systems the composition attaches
    std::vector<std::pair<const Info*, reflect::Instance>> m_views; // view systems and their settings
    bool m_hasFlowStep = false;
    std::string m_visitorKind;
    std::vector<u32> m_visitorSlots;
    std::vector<Vec3> m_visitorPoints;
    std::vector<reflect::Instance> m_tuning; // per column (empty for systems without tuning)
    std::vector<std::shared_ptr<const Files>> m_files; // per column (nullptr for systems that read none)
    std::vector<std::string> m_kinds;        // the game's object kinds, as given to setup (reload)
    std::vector<size_t> m_order;             // columns in step order (kFlowStep = the flow rows)
    std::vector<Event> m_scratch;
    std::vector<Fired> m_events;
};

} // namespace mealkit::systems
