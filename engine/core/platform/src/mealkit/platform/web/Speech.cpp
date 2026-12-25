// The Web Speech API
#include "mealkit/platform/Speech.h"

#include <emscripten/emscripten.h>

namespace mealkit {

bool speak(const std::string& text, bool now, const std::string& language) {
    return EM_ASM_INT({
        if (!window.speechSynthesis) return 0;
        if ($1) speechSynthesis.cancel();
        const words = new SpeechSynthesisUtterance(UTF8ToString($0));
        const language = UTF8ToString($2);
        if (language) words.lang = language;
        speechSynthesis.speak(words);
        return 1;
    }, text.c_str(), now ? 1 : 0, language.c_str()) != 0;
}

void stopSpeaking() {
    EM_ASM({ if (window.speechSynthesis) speechSynthesis.cancel(); });
}

} // namespace mealkit
