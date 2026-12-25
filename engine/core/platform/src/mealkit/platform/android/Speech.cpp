// No voice yet: Android's TextToSpeech is a Java object with callbacks
#include "mealkit/platform/Speech.h"

namespace mealkit {

bool speak(const std::string&, bool, const std::string&) { return false; }
void stopSpeaking() {}

} // namespace mealkit
