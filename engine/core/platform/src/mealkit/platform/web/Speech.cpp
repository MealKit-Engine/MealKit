// The Web Speech API
#include "mealkit/platform/Speech.h"

#include <emscripten/emscripten.h>

#include <algorithm>

namespace mealkit {
namespace {
f32 g_rate = 1.0f;
} // namespace

bool speak(const std::string& text, bool now, const std::string& language) {
    return EM_ASM_INT({
        if (!window.speechSynthesis) return 0;
        if ($1) speechSynthesis.cancel();
        const words = new SpeechSynthesisUtterance(UTF8ToString($0));
        const language = UTF8ToString($2);
        if (language) words.lang = language;
        words.rate = $3;
        speechSynthesis.speak(words);
        return 1;
    }, text.c_str(), now ? 1 : 0, language.c_str(), static_cast<double>(g_rate)) != 0;
}

void stopSpeaking() {
    EM_ASM({ if (window.speechSynthesis) speechSynthesis.cancel(); });
}

void setSpeechRate(f32 rate) { g_rate = std::clamp(rate, 0.5f, 3.0f); }
bool systemScreenReader() { return false; } // a page isn't told, for the reader's privacy

} // namespace mealkit
