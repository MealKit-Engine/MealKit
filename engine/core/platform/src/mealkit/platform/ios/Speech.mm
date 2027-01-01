// The system voice (AVSpeechSynthesizer). Used on the main queue only. Built with ARC (-fobjc-arc, engine/CMakeLists.txt).
#include "mealkit/platform/Speech.h"

#import <AVFoundation/AVFoundation.h>
#import <UIKit/UIKit.h>

#include <algorithm>
#include <atomic>

namespace mealkit {
namespace {

AVSpeechSynthesizer* g_voice = nil;
std::atomic<f32> g_rate{1.0f};

} // namespace

bool speak(const std::string& text, bool now, const std::string& language) {
    NSString* string = [NSString stringWithUTF8String:text.c_str()];
    if (!string) return false;
    NSString* want = language.empty() ? nil : [NSString stringWithUTF8String:language.c_str()];
    dispatch_async(dispatch_get_main_queue(), ^{
        if (!g_voice) g_voice = [AVSpeechSynthesizer new];
        if (now) [g_voice stopSpeakingAtBoundary:AVSpeechBoundaryImmediate];
        AVSpeechUtterance* utterance = [AVSpeechUtterance speechUtteranceWithString:string];
        if (want) utterance.voice = [AVSpeechSynthesisVoice voiceWithLanguage:want]; // nil: the system's own
        utterance.rate = std::clamp(AVSpeechUtteranceDefaultSpeechRate * g_rate.load(), AVSpeechUtteranceMinimumSpeechRate, AVSpeechUtteranceMaximumSpeechRate);
        [g_voice speakUtterance:utterance]; // after what is being said
    });
    return true;
}

void stopSpeaking() {
    dispatch_async(dispatch_get_main_queue(), ^{ [g_voice stopSpeakingAtBoundary:AVSpeechBoundaryImmediate]; });
}

void setSpeechRate(f32 rate) { g_rate = std::clamp(rate, 0.5f, 3.0f); }
bool systemScreenReader() { return UIAccessibilityIsVoiceOverRunning(); }

} // namespace mealkit
