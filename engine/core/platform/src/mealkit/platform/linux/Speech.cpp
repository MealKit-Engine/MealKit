// Speech Dispatcher (libspeechd), loaded when something is said first: a desktop without it has no voice, and the game doesn't need it to start
#include "mealkit/platform/Speech.h"

#include "mealkit/core/Log.h"
#include "mealkit/platform/DynamicLibrary.h"

namespace mealkit {
namespace {

struct Voice {
    void* connection = nullptr;
    int (*say)(void*, int, const char*) = nullptr;
    int (*cancel)(void*) = nullptr;
    int (*setLanguage)(void*, const char*) = nullptr;
    std::string language;

    Voice() {
        std::string error;
        void* library = loadLibrary("libspeechd.so.2", error);
        if (!library) {
            MEALKIT_WARN("No voice for the screen reader: %s", error.c_str());
            return;
        }
        const auto open = reinterpret_cast<void* (*)(const char*, const char*, const char*, int)>(findSymbol(library, "spd_open"));
        say = reinterpret_cast<int (*)(void*, int, const char*)>(findSymbol(library, "spd_say"));
        cancel = reinterpret_cast<int (*)(void*)>(findSymbol(library, "spd_cancel"));
        setLanguage = reinterpret_cast<int (*)(void*, const char*)>(findSymbol(library, "spd_set_language"));
        constexpr int kSingle = 0; // SPD_MODE_SINGLE: no events back
        if (open && say && cancel && setLanguage) connection = open("mealkit", "menu", nullptr, kSingle);
        if (!connection) MEALKIT_WARN("No voice for the screen reader: Speech Dispatcher doesn't answer");
    }
};

Voice* g_voice = nullptr; // stays until the program ends

} // namespace

bool speak(const std::string& text, bool now, const std::string& language) {
    if (!g_voice) g_voice = new Voice;
    Voice& v = *g_voice;
    if (!v.connection || text.empty()) return v.connection != nullptr;
    if (!language.empty() && language != v.language) {
        v.language = language;
        v.setLanguage(v.connection, language.c_str());
    }
    if (now) v.cancel(v.connection);
    constexpr int kMessage = 2; // SPD_MESSAGE: one after the other
    return v.say(v.connection, kMessage, text.c_str()) >= 0;
}

void stopSpeaking() {
    if (g_voice && g_voice->connection) g_voice->cancel(g_voice->connection);
}

} // namespace mealkit
