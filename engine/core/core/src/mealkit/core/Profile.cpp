#include "mealkit/core/Profile.h"

#include "mealkit/core/Clock.h"

#include <algorithm>
#include <cstdio>

namespace mealkit::profile {
namespace {

constexpr u32 kMaxDepth = 32;
constexpr u32 kNameSize = 48;

struct Timing {
    bool on = false;
    u32 zones = 0;
    u32 depth = 0; // may pass kMaxDepth: those are counted for the zone they are in
    char names[kMaxZones][kNameSize] = {};
    f64 seconds[kMaxZones] = {};
    struct Open {
        u32 zone;
        f64 start;
        f64 inside; // of the zones in it
    } open[kMaxDepth] = {};
};

thread_local Timing t_timing;

// kMaxZones when there is no room left: that time stays with the zone around it
u32 zoneOf(Timing& t, const char* name) {
    for (u32 i = 0; i < t.zones; ++i)
        if (std::strncmp(t.names[i], name, kNameSize - 1) == 0) return i;
    if (t.zones == kMaxZones) return kMaxZones;
    std::snprintf(t.names[t.zones], kNameSize, "%s", name);
    return t.zones++;
}

} // namespace

void setZoneTiming(bool on) {
    Timing& t = t_timing;
    if (on && !t.on) {
        t.zones = t.depth = 0;
        std::fill(std::begin(t.seconds), std::end(t.seconds), 0.0);
    }
    t.on = on;
}

bool zoneTiming() { return t_timing.on; }

void zoneBegin(const char* name) {
    Timing& t = t_timing;
    const u32 at = t.depth++;
    if (at < kMaxDepth) t.open[at] = {zoneOf(t, name), nowSeconds(), 0.0};
}

void zoneEnd() {
    Timing& t = t_timing;
    if (t.depth == 0 || --t.depth >= kMaxDepth) return;
    const Timing::Open& zone = t.open[t.depth];
    if (zone.zone == kMaxZones) {
        if (t.depth) t.open[t.depth - 1].inside += zone.inside;
        return;
    }
    const f64 took = nowSeconds() - zone.start;
    t.seconds[zone.zone] += std::max(0.0, took - zone.inside);
    if (t.depth) t.open[t.depth - 1].inside += took;
}

const char* zoneName(u32 zone) { return zone < t_timing.zones ? t_timing.names[zone] : ""; }

u32 takeZoneTimes(f64 (&seconds)[kMaxZones]) {
    Timing& t = t_timing;
    std::copy(std::begin(t.seconds), std::end(t.seconds), std::begin(seconds));
    std::fill(std::begin(t.seconds), std::end(t.seconds), 0.0);
    return t.zones;
}

} // namespace mealkit::profile
