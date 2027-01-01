#pragma once

#include "mealkit/core/Types.h"

#include <string>

namespace mealkit {

// The system's voice, for reading menus aloud (ui::System with a screen reader on). Linux: Speech Dispatcher, Windows: SAPI, macOS, iOS: the
// system voice, browser: the Web Speech API, Android: TextToSpeech. One voice for the program, made at the first speak()
// now: cuts off what is being said, otherwise it comes after it. language: "ko", "en" ... (empty: the system's): a voice of that language when
// one is installed, else the system's own. false when there is no voice
bool speak(const std::string& text, bool now, const std::string& language = {});
void stopSpeaking();
void setSpeechRate(f32 rate); // 0.5 to 3 times the usual speed, from the next speak() on
// The system's own screen reader is on (Windows: Narrator, NVDA and others say so; macOS, iOS: VoiceOver; Android: TalkBack). It can't read a
// game's screens, but whoever uses one wants the game to. false where there is no way to ask (Linux, browsers)
bool systemScreenReader();

} // namespace mealkit
