// The system voice (AppKit's NSSpeechSynthesizer: no other framework to link)
#include "mealkit/platform/Speech.h"

#import <Cocoa/Cocoa.h>

#include <vector>

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

namespace mealkit {
namespace {

NSSpeechSynthesizer* g_voice = nil;
NSMutableArray<NSString*>* g_waiting = nil;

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

bool speak(const std::string& text, bool now, const std::string&) {
    if (!g_voice) {
        g_voice = [[NSSpeechSynthesizer alloc] initWithVoice:nil];
        g_waiting = [NSMutableArray array];
        g_delegate = [MealKitSpeech new];
        g_voice.delegate = g_delegate;
    }
    NSString* string = [NSString stringWithUTF8String:text.c_str()];
    if (!g_voice || !string) return false;
    if (now) stopSpeaking();
    if (!now && g_voice.speaking) [g_waiting addObject:string];
    else [g_voice startSpeakingString:string];
    return true;
}

void stopSpeaking() {
    [g_waiting removeAllObjects];
    [g_voice stopSpeaking];
}

} // namespace mealkit
