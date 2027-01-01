// Vendored copy of module-scene v0.11.0; change it in that repo (tools\module.ps1 update), not here.
#pragma once

#include "mealkit/core/Composition.h"
#include "mealkit/core/Log.h"
#include "mealkit/scene/Scene.h"

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

// Scene objects that are parts of module composition (engine docs/MODULES.md "Scene objects as parts"). Instead of a branch per
// object kind in the game's scene loading, the game says once how a kind fills a system's component, in a sim/ .cpp:
//
//   MEALKIT_SCENE_PART(ruleZone, RuleZone, "objects.trigger", objects::Trigger) {
//       const mealkit::scene::Bounds b = mealkit::scene::areaBounds(entity);
//       part.center = (b.min + b.max) * 0.5f;
//       return object.rule; // the name flow rows pick it by (`from`), empty = none
//   }
//
// and after Runner::setup (kind names are the object type names, add them with addPartKinds):
//   const auto parts = mealkit::scene::placeParts(runner, state.parts, scene);   // parts.of("RuleZone") objects, slots 0..n-1
namespace mealkit::scene {

struct PartKind {
    const char* kind;   // the object type's name, also its composition kind
    const char* system;
    // Sets the component of the object in `slot` from the entity; returns the flow tag
    std::string (*place)(systems::Runner&, systems::ComponentStore&, const char* system, u32 slot, const Entity&);
};

// Parts declared in this binary
inline std::vector<PartKind>& partKinds() {
    static std::vector<PartKind> list;
    return list;
}

template <class Object, class Part, std::string (*F)(const Object&, const Entity&, Part&)>
bool registerPart(const char* system) {
    partKinds().push_back({reflect::typeOf<Object>().name, system,
                           [](systems::Runner& runner, systems::ComponentStore& store, const char* name, u32 slot, const Entity& e) {
                               Part part{};
                               std::string tag = F(readObject<Object>(e), e, part);
                               runner.place(store, reflect::typeOf<Object>().name, slot, name, part, 0);
                               return tag;
                           }});
    return true;
}

// Adds the declared kinds to the list Runner::setup takes
inline void addPartKinds(std::vector<const char*>& kinds) {
    for (const PartKind& p : partKinds()) kinds.push_back(p.kind);
}

struct PartCounts {
    std::vector<std::pair<std::string, u32>> kinds;
    u32 of(const char* kind) const {
        for (const auto& [name, count] : kinds)
            if (name == kind) return count;
        return 0;
    }
};

// Places every scene object that has parts, in scene order (call once at match start, on the same scene on every peer):
// a kind's objects take slots 0, 1, 2 ... Call after Runner::setFlow so unused names are reported.
inline PartCounts placeParts(systems::Runner& runner, systems::ComponentStore& store, const Scene& scene) {
    PartCounts counts;
    for (const Entity& e : scene.entities) {
        u32* slot = nullptr;
        for (const PartKind& p : partKinds()) {
            if (e.type != p.kind) continue;
            if (!slot) {
                for (auto& [name, count] : counts.kinds)
                    if (name == p.kind) slot = &count;
                if (!slot) slot = &counts.kinds.emplace_back(p.kind, 0u).second;
            }
        }
        if (!slot) continue;
        const char* kind = nullptr;
        std::vector<std::string> tags;
        for (const PartKind& p : partKinds()) {
            if (e.type != p.kind) continue;
            kind = p.kind;
            std::string tag = p.place(runner, store, p.system, *slot, e);
            if (!tag.empty() && std::find(tags.begin(), tags.end(), tag) == tags.end()) tags.push_back(std::move(tag));
        }
        for (const std::string& tag : tags) {
            if (!runner.listens(tag))
                MEALKIT_INFO("%s '%s': no row in tables/flow.table has from '%s' (fine when only the game's code reads the tag)", kind, e.name.c_str(), tag.c_str());
            runner.tag(kind, *slot, tag);
        }
        ++*slot;
    }
    return counts;
}

} // namespace mealkit::scene

// In a .cpp only. id is a unique identifier; the body gets (object, entity, part) and returns the flow tag.
#define MEALKIT_SCENE_PART(id, Object, system, Part)                                                                   \
    static std::string mealkitScenePart_##id(const Object&, const ::mealkit::scene::Entity&, Part&);                   \
    [[maybe_unused]] static const bool mealkitScenePartRegistered_##id =                                               \
        ::mealkit::scene::registerPart<Object, Part, &mealkitScenePart_##id>(system);                                  \
    static std::string mealkitScenePart_##id([[maybe_unused]] const Object& object,                                    \
                                             [[maybe_unused]] const ::mealkit::scene::Entity& entity,                  \
                                             [[maybe_unused]] Part& part)
