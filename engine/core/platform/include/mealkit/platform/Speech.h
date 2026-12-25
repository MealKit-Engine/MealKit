#pragma once

#include "mealkit/core/Types.h"

#include <string>

namespace mealkit {

// The system's voice, for reading menus aloud (ui::System with a screen reader on). Linux: Speech Dispatcher, Windows: SAPI, macOS: the
// system voice, browser: the Web Speech API. Android has none yet. One voice for the program, made at the first speak()
// now: cuts off what is being said, otherwise it comes after it. language: "ko", "en" ... (empty: the system's). false when there is no voice
bool speak(const std::string& text, bool now, const std::string& language = {});
void stopSpeaking();

} // namespace mealkit
