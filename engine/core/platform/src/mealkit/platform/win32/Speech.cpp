// SAPI, in every Windows
#include "mealkit/platform/Speech.h"

#include "mealkit/core/Log.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <sapi.h>

#include <algorithm>
#include <cmath>
#include <cwchar>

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

f32 g_rate = 1.0f;
std::string g_language; // of the voice

// The language ids ("409;9") a voice is registered with
bool speaks(ISpObjectToken* token, LANGID language) {
    ISpDataKey* attributes = nullptr;
    if (!token || FAILED(token->OpenKey(L"Attributes", &attributes))) return false;
    wchar_t* list = nullptr;
    bool found = false;
    if (SUCCEEDED(attributes->GetStringValue(L"Language", &list)) && list) {
        for (const wchar_t* at = list; at && *at;) {
            found |= PRIMARYLANGID(static_cast<LANGID>(std::wcstoul(at, nullptr, 16))) == PRIMARYLANGID(language);
            at = std::wcschr(at, L';');
            if (at) ++at;
        }
        CoTaskMemFree(list);
    }
    attributes->Release();
    return found;
}

// The voice chosen in Windows if it speaks the language, else the first installed one that does, else the chosen one
void chooseVoice(ISpVoice* v, const std::string& language) {
    if (language.empty() || language == g_language) return;
    g_language = language;
    v->SetVoice(nullptr); // the one chosen in Windows
    const std::wstring name(language.begin(), language.end());
    wchar_t full[LOCALE_NAME_MAX_LENGTH] = {};
    if (!ResolveLocaleName(name.c_str(), full, LOCALE_NAME_MAX_LENGTH)) return; // "ko" -> "ko-KR"
    const LANGID id = LANGIDFROMLCID(LocaleNameToLCID(full, 0));
    ISpObjectToken* token = nullptr;
    const bool fits = SUCCEEDED(v->GetVoice(&token)) && speaks(token, id);
    if (token) token->Release();
    if (fits) return;
    ISpObjectTokenCategory* category = nullptr;
    if (FAILED(CoCreateInstance(__uuidof(SpObjectTokenCategory), nullptr, CLSCTX_ALL, __uuidof(ISpObjectTokenCategory), reinterpret_cast<void**>(&category)))) return;
    IEnumSpObjectTokens* all = nullptr;
    if (SUCCEEDED(category->SetId(SPCAT_VOICES, FALSE)) && SUCCEEDED(category->EnumTokens(nullptr, nullptr, &all)) && all) {
        bool done = false;
        while (!done && all->Next(1, &token, nullptr) == S_OK) {
            done = speaks(token, id) && SUCCEEDED(v->SetVoice(token));
            token->Release();
        }
        all->Release();
    }
    category->Release();
}

} // namespace

bool speak(const std::string& text, bool now, const std::string& language) {
    ISpVoice* v = voice();
    if (!v) return false;
    if (now) v->Speak(nullptr, SPF_ASYNC | SPF_PURGEBEFORESPEAK, nullptr);
    chooseVoice(v, language);
    v->SetRate(std::clamp(std::lround(10.0f * std::log(g_rate) / std::log(3.0f)), -10L, 10L)); // -10 to 10: a third to three times the usual speed
    std::wstring wide(static_cast<size_t>(MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0)), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), wide.data(), static_cast<int>(wide.size()));
    return SUCCEEDED(v->Speak(wide.c_str(), SPF_ASYNC | SPF_IS_NOT_XML, nullptr));
}

void stopSpeaking() {
    if (ISpVoice* v = voice()) v->Speak(nullptr, SPF_ASYNC | SPF_PURGEBEFORESPEAK, nullptr);
}

void setSpeechRate(f32 rate) { g_rate = std::clamp(rate, 0.5f, 3.0f); }

bool systemScreenReader() {
    BOOL on = FALSE;
    return SystemParametersInfoW(SPI_GETSCREENREADER, 0, &on, 0) && on;
}

} // namespace mealkit
