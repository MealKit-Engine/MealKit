#pragma once

#include "mealkit/core/Types.h"

// Profiling markers. Each one is a Tracy zone (MEALKIT_PROFILE=ON builds, build.bat Profile) and, on a thread that turned
// zone timing on (--benchmark), also adds up the time spent in it. With both off a marker costs one test of a flag.
//   MEALKIT_ZONE("name");          // times the current scope
//   MEALKIT_ZONE_NAMED(name);      // the same for a name that isn't a string literal (a registered system's)
//   MEALKIT_FRAME_MARK();          // end of a frame
//   MEALKIT_MESSAGE(text);         // text marker on the timeline (a std::string or const char*)
#include <tracy/Tracy.hpp>

#include <cstring>
#include <string_view>

// Zone timing of the calling thread, without a profiler attached (which system of a slow frame took the time). A zone's time
// is its own: what zones inside it took counts for them. No allocations; zones on other threads are not counted.
//   setZoneTiming(true); ... every frame: f64 s[kMaxZones]; const u32 n = takeZoneTimes(s); // s[i] belongs to zoneName(i)
namespace mealkit::profile {

inline constexpr u32 kMaxZones = 64;

void setZoneTiming(bool on); // turning it on forgets the zones and times of before
bool zoneTiming();
void zoneBegin(const char* name); // the name is copied (up to 47 characters). Zones of one name are one
void zoneEnd();
const char* zoneName(u32 zone); // in the order they first ran; a zone keeps its place
u32 takeZoneTimes(f64 (&seconds)[kMaxZones]); // what ran since the last call, and starts over. Returns the number of zones so far

class ZoneScope {
public:
    explicit ZoneScope(const char* name) : m_on(zoneTiming()) {
        if (m_on) zoneBegin(name);
    }
    ~ZoneScope() {
        if (m_on) zoneEnd();
    }
    ZoneScope(const ZoneScope&) = delete;
    ZoneScope& operator=(const ZoneScope&) = delete;

private:
    bool m_on;
};

} // namespace mealkit::profile

#define MEALKIT_HAS_ZONE_TIMING 1
#define MEALKIT_ZONE_JOIN2(a, b) a##b
#define MEALKIT_ZONE_JOIN(a, b) MEALKIT_ZONE_JOIN2(a, b)
#define MEALKIT_ZONE(name) ZoneScopedN(name); const ::mealkit::profile::ZoneScope MEALKIT_ZONE_JOIN(mealkitZone_, __LINE__)(name)
#define MEALKIT_ZONE_NAMED(name) ZoneScoped; ZoneName(name, std::strlen(name)); const ::mealkit::profile::ZoneScope MEALKIT_ZONE_JOIN(mealkitZone_, __LINE__)(name)
#define MEALKIT_FRAME_MARK() FrameMark

#define MEALKIT_MESSAGE(text) do { auto&& mealkitText_ = text; const std::string_view mealkitMessage_(mealkitText_); TracyMessage(mealkitMessage_.data(), mealkitMessage_.size()); } while (0)
