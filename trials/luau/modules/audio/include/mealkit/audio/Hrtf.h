// Vendored copy of module-audio 0.1.21; change it in that repo (tools\module.ps1 update), not here.
#pragma once

// Directions for headphones (HRTF), made with Steam Audio. An opt-in library: link mealkit_hrtf, which is only there when the engine was built with
// Steam Audio's source (third_party/steamaudio).
//
//   if(TARGET mealkit_hrtf)                      # CMakeLists.txt of the game
//       target_link_libraries(${game_target} PRIVATE mealkit_hrtf)
//       target_compile_definitions(${game_target} PRIVATE GAME_HRTF=1)
//   endif()
//
//   audio::useHrtf(ctx.audio);                   // GameInstance::start
//
// The player turns it on (settings audio.headphones, a row of the standard settings screen). Nothing is read or computed before that.
#include "mealkit/audio/Audio.h"

#include <string>

namespace mealkit::audio {

inline constexpr const char* kHrtfFile = "hrtf/cipic_124.sofa"; // relative to assets

// Gives the engine a spatializer with the measured ears of this SOFA file. Does nothing when it has one already. A file that can't be read is one
// warning and sounds stay panned
void useHrtf(Engine& audio, const std::string& sofaFile = kHrtfFile);

} // namespace mealkit::audio
