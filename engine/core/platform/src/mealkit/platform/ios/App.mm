// iOS entry point. UIKit owns the main thread, so the game's own main (MEALKIT_GAME_MAIN defines mealkitGameMain here) runs on a thread
// beside it, as on Android. This file has the app and scene delegates (an app built with the iOS 27 SDK has to use scenes), the view with the
// CAMetalLayer, touches and hardware keys, and the text dialog; they fill ios::Shared, which Window.mm reads on the game's thread.
// Built with ARC (-fobjc-arc, engine/CMakeLists.txt).
#include "Ios.h"

#include "mealkit/core/Log.h"

#import <AVFoundation/AVFoundation.h>
#import <QuartzCore/CAMetalLayer.h>
#import <UIKit/UIKit.h>

#include <pthread.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>

int mealkitGameMain(int argc, char** argv); // MEALKIT_GAME_MAIN (mealkit/game/GameMain.h)

namespace mealkit::ios {

Shared& shared() {
    static Shared* s = new Shared; // never destroyed: both threads use it until the process ends
    return *s;
}

namespace {

int g_argc = 0;
char** g_argv = nullptr;

void push(const Event& e) {
    Shared& s = shared();
    std::lock_guard<std::mutex> lock(s.mutex);
    s.events.push_back(e);
}

void* gameThread(void*) {
    pthread_setname_np("MealKit game");
    int code = 0;
    @autoreleasepool {
        code = mealkitGameMain(g_argc, g_argv);
    }
    NSLog(@"MealKit: game ended (%d)", code);
    std::fflush(nullptr);
    std::_Exit(code); // UIKit never returns from UIApplicationMain
}

// Once, when the view has its first size
void startGame() {
    static bool started = false;
    if (started) return;
    started = true;
    pthread_attr_t attributes;
    pthread_attr_init(&attributes);
    pthread_attr_setstacksize(&attributes, 8u << 20); // as a desktop's main thread; a new thread has 512 KB
    pthread_attr_setdetachstate(&attributes, PTHREAD_CREATE_DETACHED);
    pthread_attr_set_qos_class_np(&attributes, QOS_CLASS_USER_INTERACTIVE, 0);
    pthread_t thread;
    if (pthread_create(&thread, &attributes, gameThread, nullptr) != 0) NSLog(@"MealKit: cannot start the game's thread");
    pthread_attr_destroy(&attributes);
}

// A key's place on the keyboard (USB HID usage) → Win32 virtual key (platform/Input.h)
u8 vkFromHid(long code) {
    if (code >= 0x04 && code <= 0x1D) return static_cast<u8>('A' + code - 0x04);
    if (code >= 0x1E && code <= 0x26) return static_cast<u8>('1' + code - 0x1E);
    if (code >= 0x3A && code <= 0x45) return static_cast<u8>(key::F1 + code - 0x3A);
    if (code >= 0x59 && code <= 0x61) return static_cast<u8>(0x61 + code - 0x59); // keypad 1 to 9
    switch (code) {
    case 0x27: return '0';
    case 0x28: case 0x58: return key::Enter;
    case 0x29: return key::Escape;
    case 0x2A: return key::Backspace;
    case 0x2B: return key::Tab;
    case 0x2C: return key::Space;
    case 0x2D: return 0xBD; // -
    case 0x2E: return 0xBB; // =
    case 0x2F: return 0xDB; // [
    case 0x30: return 0xDD; // ]
    case 0x31: return 0xDC; // backslash
    case 0x33: return 0xBA; // ;
    case 0x34: return 0xDE; // '
    case 0x35: return 0xC0; // `
    case 0x36: return 0xBC; // ,
    case 0x37: return 0xBE; // .
    case 0x38: return 0xBF; // /
    case 0x39: return 0x14; // Caps Lock
    case 0x49: return 0x2D; // Insert
    case 0x4A: return key::Home;
    case 0x4B: return 0x21; // Page Up
    case 0x4C: return key::Delete;
    case 0x4D: return key::End;
    case 0x4E: return 0x22; // Page Down
    case 0x4F: return key::Right;
    case 0x50: return key::Left;
    case 0x51: return key::Down;
    case 0x52: return key::Up;
    case 0x54: return 0x6F; // keypad /
    case 0x55: return 0x6A; // keypad *
    case 0x56: return 0x6D; // keypad -
    case 0x57: return 0x6B; // keypad +
    case 0x62: return 0x60; // keypad 0
    case 0x63: return 0x6E; // keypad .
    case 0xE0: case 0xE4: return key::Control;
    case 0xE1: case 0xE5: return key::Shift;
    case 0xE2: case 0xE6: return key::Alt;
    case 0xE3: return 0x5B; // Cmd
    case 0xE7: return 0x5C;
    default: return 0;
    }
}

UIViewController* g_controller = nil;
UIView* g_loading = nil; // over the game until it draws

} // namespace
} // namespace mealkit::ios

using namespace mealkit;

// ---------------------------------------------------------------- View

@interface MealKitView : UIView
@end

@implementation MealKitView {
    NSMapTable<UITouch*, NSNumber*>* _ids; // fingers on the screen
    u32 _nextId;
    UITouch* _first;  // the left mouse button
    UITouch* _second; // the right one
}

+ (Class)layerClass {
    return [CAMetalLayer class];
}

- (instancetype)initWithFrame:(CGRect)frame {
    self = [super initWithFrame:frame];
    if (self) {
        self.multipleTouchEnabled = YES;
        self.opaque = YES;
        self.backgroundColor = UIColor.blackColor;
        _ids = [NSMapTable strongToStrongObjectsMapTable];
    }
    return self;
}

- (void)measure {
    UIWindow* window = self.window;
    if (!window) return;
    const CGFloat scale = window.screen.nativeScale;
    if (self.contentScaleFactor != scale) self.contentScaleFactor = scale;
    const u32 width = static_cast<u32>(self.bounds.size.width * scale + 0.5), height = static_cast<u32>(self.bounds.size.height * scale + 0.5);
    if (!width || !height) return;
    const UIEdgeInsets insets = self.safeAreaInsets;
    ios::Shared& s = ios::shared();
    {
        std::lock_guard<std::mutex> lock(s.mutex);
        s.layer = (__bridge void*)self.layer;
        s.width = width;
        s.height = height;
        s.scale = static_cast<f32>(scale);
        s.tablet = UIDevice.currentDevice.userInterfaceIdiom == UIUserInterfaceIdiomPad;
        s.safe = {static_cast<f32>(insets.top * scale), static_cast<f32>(insets.right * scale), static_cast<f32>(insets.bottom * scale), static_cast<f32>(insets.left * scale)};
    }
    s.changed.notify_all();
    ios::startGame();
}

- (void)layoutSubviews {
    [super layoutSubviews];
    [self measure];
}

- (void)safeAreaInsetsDidChange {
    [super safeAreaInsetsDidChange];
    [self measure];
}

- (CGPoint)pixels:(UITouch*)touch {
    const CGPoint p = [touch locationInView:self];
    return CGPointMake(p.x * self.contentScaleFactor, p.y * self.contentScaleFactor);
}

- (void)touchesBegan:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event {
    for (UITouch* touch in touches) {
        const u32 number = ++_nextId;
        [_ids setObject:@(number) forKey:touch];
        const CGPoint p = [self pixels:touch];
        const f32 x = static_cast<f32>(p.x), y = static_cast<f32>(p.y);
        if (!_first) {
            _first = touch;
            ios::push({ios::EventKind::Button, true, static_cast<u32>(MouseButton::Left), x, y});
            continue;
        }
        if (!_second) {
            _second = touch;
            ios::push({ios::EventKind::Button, true, static_cast<u32>(MouseButton::Right), x, y});
        }
        ios::push({ios::EventKind::Finger, true, number, x, y});
    }
}

- (void)touchesMoved:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event {
    for (UITouch* touch in touches) {
        const CGPoint p = [self pixels:touch];
        const f32 x = static_cast<f32>(p.x), y = static_cast<f32>(p.y);
        if (touch == _first) ios::push({ios::EventKind::Move, false, 0, x, y});
        else ios::push({ios::EventKind::Finger, true, [_ids objectForKey:touch].unsignedIntValue, x, y});
    }
}

- (void)touchesEnded:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event {
    for (UITouch* touch in touches) {
        const CGPoint p = [self pixels:touch];
        const f32 x = static_cast<f32>(p.x), y = static_cast<f32>(p.y);
        if (touch == _first) {
            _first = nil;
            ios::push({ios::EventKind::Button, false, static_cast<u32>(MouseButton::Left), x, y});
        } else {
            if (touch == _second) {
                _second = nil;
                ios::push({ios::EventKind::Button, false, static_cast<u32>(MouseButton::Right), x, y});
            }
            ios::push({ios::EventKind::Finger, false, [_ids objectForKey:touch].unsignedIntValue, x, y});
        }
        [_ids removeObjectForKey:touch];
    }
}

- (void)touchesCancelled:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event {
    [self touchesEnded:touches withEvent:event];
}

@end

// ---------------------------------------------------------------- View controller: the whole screen, hardware keys

@interface MealKitViewController : UIViewController
@end

@implementation MealKitViewController

- (void)loadView {
    self.view = [[MealKitView alloc] initWithFrame:UIScreen.mainScreen.bounds];
}
- (BOOL)prefersStatusBarHidden {
    return YES;
}
// A swipe from an edge belongs to the game first; the second one is the system's
- (UIRectEdge)preferredScreenEdgesDeferringSystemGestures {
    return UIRectEdgeAll;
}
- (BOOL)canBecomeFirstResponder {
    return YES;
}
- (void)viewDidAppear:(BOOL)animated {
    [super viewDidAppear:animated];
    [self becomeFirstResponder];
}

- (BOOL)keys:(NSSet<UIPress*>*)presses down:(bool)down {
    bool any = false;
    for (UIPress* press in presses) {
        const u8 vk = press.key ? ios::vkFromHid(static_cast<long>(press.key.keyCode)) : 0;
        if (!vk) continue;
        any = true;
        ios::push({ios::EventKind::Key, down, vk});
    }
    return any;
}
- (void)pressesBegan:(NSSet<UIPress*>*)presses withEvent:(UIPressesEvent*)event {
    if (![self keys:presses down:true]) [super pressesBegan:presses withEvent:event];
}
- (void)pressesEnded:(NSSet<UIPress*>*)presses withEvent:(UIPressesEvent*)event {
    if (![self keys:presses down:false]) [super pressesEnded:presses withEvent:event];
}
- (void)pressesCancelled:(NSSet<UIPress*>*)presses withEvent:(UIPressesEvent*)event {
    if (![self keys:presses down:false]) [super pressesCancelled:presses withEvent:event];
}

@end

// ---------------------------------------------------------------- Scene and app

namespace mealkit::ios {
static void showLoading(UIView* over);
}

@interface MealKitSceneDelegate : UIResponder <UIWindowSceneDelegate>
@property(nonatomic, strong) UIWindow* window;
@end

@implementation MealKitSceneDelegate

- (void)scene:(UIScene*)scene willConnectToSession:(UISceneSession*)session options:(UISceneConnectionOptions*)options {
    if (![scene isKindOfClass:[UIWindowScene class]]) return;
    if (!ios::g_controller) { // kept when the system drops the scene: the game draws to its layer
        ios::g_controller = [MealKitViewController new];
        ios::showLoading(ios::g_controller.view);
    }
    self.window = [[UIWindow alloc] initWithWindowScene:(UIWindowScene*)scene];
    self.window.rootViewController = ios::g_controller;
    [self.window makeKeyAndVisible];
}

- (void)sceneWillResignActive:(UIScene*)scene {
    ios::push({ios::EventKind::Blur});
}

- (void)sceneDidBecomeActive:(UIScene*)scene {
    // Sound that a phone call or the background stopped needs an active session again; the mixer starts its device by itself
    [AVAudioSession.sharedInstance setActive:YES error:nil];
    ios::push({ios::EventKind::Focus});
}

// Returns when the game's thread has stopped drawing. A game that is loading may take longer than the system allows: then it goes on
- (void)sceneDidEnterBackground:(UIScene*)scene {
    ios::Shared& s = ios::shared();
    std::unique_lock<std::mutex> lock(s.mutex);
    s.background = true;
    if (!s.changed.wait_for(lock, std::chrono::seconds(3), [&] { return s.parked; })) NSLog(@"MealKit: the game did not stop for the background");
}

- (void)sceneWillEnterForeground:(UIScene*)scene {
    ios::Shared& s = ios::shared();
    {
        std::lock_guard<std::mutex> lock(s.mutex);
        s.background = false;
    }
    s.changed.notify_all();
}

@end

@interface MealKitAppDelegate : UIResponder <UIApplicationDelegate>
@end

@implementation MealKitAppDelegate

- (BOOL)application:(UIApplication*)application didFinishLaunchingWithOptions:(NSDictionary*)options {
    application.idleTimerDisabled = YES; // a gamepad player doesn't touch the screen
    return YES;
}

- (UISceneConfiguration*)application:(UIApplication*)application
    configurationForConnectingSceneSession:(UISceneSession*)session
                                   options:(UISceneConnectionOptions*)options {
    UISceneConfiguration* configuration = [UISceneConfiguration configurationWithName:nil sessionRole:session.role];
    configuration.delegateClass = [MealKitSceneDelegate class];
    return configuration;
}

@end

// ---------------------------------------------------------------- Loading screen and text dialog

namespace mealkit::ios {

// The icon, the name and something that moves: at the first start the system compiles every shader before the game can draw, for many seconds
static void showLoading(UIView* over) {
    UIView* view = [[UIView alloc] initWithFrame:over.bounds];
    view.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight;
    view.backgroundColor = UIColor.blackColor;
    view.userInteractionEnabled = NO;
    UIImageView* icon = [[UIImageView alloc] initWithImage:[UIImage imageNamed:@"Icon60"]];
    icon.layer.cornerRadius = 18;
    icon.clipsToBounds = YES;
    UILabel* name = [UILabel new];
    name.text = [NSBundle.mainBundle objectForInfoDictionaryKey:@"CFBundleDisplayName"];
    name.textColor = UIColor.whiteColor;
    name.font = [UIFont systemFontOfSize:20 weight:UIFontWeightMedium];
    UIActivityIndicatorView* wheel = [[UIActivityIndicatorView alloc] initWithActivityIndicatorStyle:UIActivityIndicatorViewStyleLarge];
    wheel.color = UIColor.whiteColor;
    [wheel startAnimating];
    UIStackView* column = [[UIStackView alloc] initWithArrangedSubviews:@[icon, name, wheel]];
    column.axis = UILayoutConstraintAxisVertical;
    column.alignment = UIStackViewAlignmentCenter;
    column.spacing = 18;
    column.translatesAutoresizingMaskIntoConstraints = NO;
    [view addSubview:column];
    [over addSubview:view];
    [NSLayoutConstraint activateConstraints:@[
        [icon.widthAnchor constraintEqualToConstant:84], [icon.heightAnchor constraintEqualToConstant:84],
        [column.centerXAnchor constraintEqualToAnchor:view.centerXAnchor], [column.centerYAnchor constraintEqualToAnchor:view.centerYAnchor]
    ]];
    g_loading = view;
}

void hideLoading() {
    dispatch_async(dispatch_get_main_queue(), ^{
        UIView* view = g_loading;
        g_loading = nil;
        [UIView animateWithDuration:0.25 animations:^{ view.alpha = 0; } completion:^(BOOL) { [view removeFromSuperview]; }];
    });
}

void showTextDialog(const std::string& current, u32 maxChars) {
    NSString* text = [NSString stringWithUTF8String:current.c_str()] ?: @"";
    dispatch_async(dispatch_get_main_queue(), ^{
        UIAlertController* dialog = [UIAlertController alertControllerWithTitle:nil message:nil preferredStyle:UIAlertControllerStyleAlert];
        [dialog addTextFieldWithConfigurationHandler:^(UITextField* field) {
            field.text = text;
            field.clearButtonMode = UITextFieldViewModeWhileEditing;
            field.returnKeyType = UIReturnKeyDone;
        }];
        const auto answer = ^(bool ok) {
            NSString* typed = ok ? dialog.textFields.firstObject.text ?: @"" : @"";
            if (maxChars) { // whole characters, counted in code points like the game's text fields
                NSMutableString* kept = [NSMutableString string];
                __block u32 left = maxChars;
                [typed enumerateSubstringsInRange:NSMakeRange(0, typed.length) options:NSStringEnumerationByComposedCharacterSequences
                                       usingBlock:^(NSString* part, NSRange, NSRange, BOOL* stop) {
                                           const u32 points = static_cast<u32>([part lengthOfBytesUsingEncoding:NSUTF32LittleEndianStringEncoding] / 4);
                                           if (points > left) {
                                               *stop = YES;
                                               return;
                                           }
                                           left -= points;
                                           [kept appendString:part];
                                       }];
                typed = kept;
            }
            Shared& s = shared();
            {
                std::lock_guard<std::mutex> lock(s.mutex);
                s.answered = true;
                s.answerOk = ok;
                s.answer = typed.UTF8String;
            }
            [g_controller becomeFirstResponder]; // hardware keys go to the game again
        };
        NSBundle* system = [NSBundle bundleForClass:[UIApplication class]]; // UIKit's own words, in the player's language
        [dialog addAction:[UIAlertAction actionWithTitle:[system localizedStringForKey:@"Cancel" value:@"Cancel" table:nil] style:UIAlertActionStyleCancel
                                                 handler:^(UIAlertAction*) { answer(false); }]];
        UIAlertAction* accept = [UIAlertAction actionWithTitle:[system localizedStringForKey:@"OK" value:@"OK" table:nil] style:UIAlertActionStyleDefault
                                                       handler:^(UIAlertAction*) { answer(true); }];
        [dialog addAction:accept];
        dialog.preferredAction = accept; // the keyboard's Done
        if (!g_controller || g_controller.presentedViewController) answer(false);
        else [g_controller presentViewController:dialog animated:YES completion:nil];
    });
}

} // namespace mealkit::ios

int main(int argc, char** argv) {
    ios::g_argc = argc;
    ios::g_argv = argv;
    @autoreleasepool {
        return UIApplicationMain(argc, argv, nil, NSStringFromClass([MealKitAppDelegate class]));
    }
}
