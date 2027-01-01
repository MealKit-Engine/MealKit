// Vendored copy of module-audio 0.1.21; change it in that repo (tools\module.ps1 update), not here.
#include "mealkit/audio/Audio.h"

#include <mkaudio/Opus.h>

// Compiled into a game that links mealkit_audio_opus (engine/CMakeLists.txt), not into the library: an object in a static library that
// nothing calls would be left out. From then on every audio::Engine of the program plays Ogg Opus clips
namespace {
[[maybe_unused]] const bool registered = [] {
    mealkit::audio::Engine::setClipDecoders(mkaudio::opusDecoders());
    return true;
}();
} // namespace
