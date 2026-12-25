// SAPI, in every Windows
#include "mealkit/platform/Speech.h"

#include "mealkit/core/Log.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <sapi.h>

namespace mealkit {
namespace {

ISpVoice* voice() { // stays until the program ends
    static ISpVoice* v = [] {
        ISpVoice* made = nullptr;
        CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
        if (FAILED(CoCreateInstance(__uuidof(SpVoice), nullptr, CLSCTX_ALL, __uuidof(ISpVoice), reinterpret_cast<void**>(&made)))) {
            MEALKIT_WARN("No voice for the screen reader: SAPI doesn't start");
            made = nullptr;
        }
        return made;
    }();
    return v;
}

} // namespace

// The voice is the one chosen in Windows, whatever the language: SAPI has no plain way to pick one by language
bool speak(const std::string& text, bool now, const std::string&) {
    ISpVoice* v = voice();
    if (!v) return false;
    std::wstring wide(static_cast<size_t>(MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0)), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), wide.data(), static_cast<int>(wide.size()));
    const DWORD flags = SPF_ASYNC | SPF_IS_NOT_XML | (now ? SPF_PURGEBEFORESPEAK : 0);
    return SUCCEEDED(v->Speak(wide.c_str(), flags, nullptr));
}

void stopSpeaking() {
    if (ISpVoice* v = voice()) v->Speak(nullptr, SPF_ASYNC | SPF_PURGEBEFORESPEAK, nullptr);
}

} // namespace mealkit
