// The system voice (AppKit's NSSpeechSynthesizer: no other framework to link)
#include "mealkit/platform/Speech.h"

#import <Cocoa/Cocoa.h>

#include <algorithm>

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

namespace mealkit {
namespace {

NSSpeechSynthesizer* g_voice = nil;
NSMutableArray<NSString*>* g_waiting = nil;
std::string g_language; // of the voice
float g_usualRate = 0.0f;
f32 g_rate = 1.0f;

} // namespace
} // namespace mealkit

@interface MealKitSpeech : NSObject <NSSpeechSynthesizerDelegate>
@end
@implementation MealKitSpeech
- (void)speechSynthesizer:(NSSpeechSynthesizer*)sender didFinishSpeaking:(BOOL)finished {
    if (!finished || mealkit::g_waiting.count == 0) return;
    NSString* next = mealkit::g_waiting[0];
    [mealkit::g_waiting removeObjectAtIndex:0];
    [sender startSpeakingString:next];
}
@end

namespace mealkit {
namespace {
MealKitSpeech* g_delegate = nil;
} // namespace

namespace {
// The system's voice if it speaks the language, else the first installed one that does
void chooseVoice(const std::string& language) {
    if (language.empty() || language == g_language) return;
    g_language = language;
    NSString* want = [NSString stringWithUTF8String:language.substr(0, 2).c_str()];
    const auto speaks = [&](NSString* voice) {
        NSString* locale = [NSSpeechSynthesizer attributesForVoice:voice][NSVoiceLocaleIdentifier];
        return locale != nil && [locale hasPrefix:want];
    };
    NSString* chosen = [NSSpeechSynthesizer defaultVoice];
    if (!speaks(chosen))
        for (NSString* voice in [NSSpeechSynthesizer availableVoices])
            if (speaks(voice)) {
                chosen = voice;
                break;
            }
    [g_voice setVoice:chosen]; // also puts the rate back to the voice's own
    g_usualRate = g_voice.rate;
}
} // namespace

bool speak(const std::string& text, bool now, const std::string& language) {
    if (!g_voice) {
        g_voice = [[NSSpeechSynthesizer alloc] initWithVoice:nil];
        g_waiting = [NSMutableArray array];
        g_delegate = [MealKitSpeech new];
        g_voice.delegate = g_delegate;
        g_usualRate = g_voice.rate;
    }
    NSString* string = [NSString stringWithUTF8String:text.c_str()];
    if (!g_voice || !string) return false;
    if (now) stopSpeaking();
    if (!g_voice.speaking) { // a voice can't be changed while it speaks
        chooseVoice(language);
        g_voice.rate = g_usualRate * g_rate;
    }
    if (!now && g_voice.speaking) [g_waiting addObject:string];
    else [g_voice startSpeakingString:string];
    return true;
}

void stopSpeaking() {
    [g_waiting removeAllObjects];
    [g_voice stopSpeaking];
}

void setSpeechRate(f32 rate) { g_rate = std::clamp(rate, 0.5f, 3.0f); }
bool systemScreenReader() { return [[NSWorkspace sharedWorkspace] isVoiceOverEnabled]; }

} // namespace mealkit
