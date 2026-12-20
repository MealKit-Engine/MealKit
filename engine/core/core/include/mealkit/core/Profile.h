#pragma once

// Profiling markers (Tracy). Active only in MEALKIT_PROFILE=ON builds (build.bat Profile);
// normal builds generate no code.
//   MEALKIT_ZONE("name");   // times the current scope
//   MEALKIT_FRAME_MARK();    // end of a frame
//   MEALKIT_MESSAGE(text);   // text marker on the timeline (a std::string or const char*)
#include <tracy/Tracy.hpp>

#include <string_view>

#define MEALKIT_ZONE(name) ZoneScopedN(name)
#define MEALKIT_FRAME_MARK() FrameMark

#define MEALKIT_MESSAGE(text) do { auto&& mealkitText_ = text; const std::string_view mealkitMessage_(mealkitText_); TracyMessage(mealkitMessage_.data(), mealkitMessage_.size()); } while (0)
