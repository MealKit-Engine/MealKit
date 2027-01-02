// macOS window: Cocoa (AppKit) with a CAMetalLayer as the view's backing layer. nativeHandle() is that CAMetalLayer*, which the
// Vulkan backend turns into a surface through MoltenVK (VK_EXT_metal_surface). Built with ARC (-fobjc-arc, engine/CMakeLists.txt).
// pumpMessages drains AppKit's event queue without blocking and applies keyboard and mouse events to Input like the other platforms.
// Sizes and mouse positions are physical pixels (backing pixels: 2x the points on a Retina screen), like Windows and Linux.
// Keys come from the physical key code (kVK_*: the ANSI layout's places, like Windows virtual keys on a US keyboard); text from the
// event's characters (no input method composition yet: Korean IME text arrives only once composed).
#include "mealkit/platform/Window.h"

#include "mealkit/core/Log.h"

#import <Cocoa/Cocoa.h>
#import <QuartzCore/CAMetalLayer.h>

#include <algorithm>

@interface MealKitView : NSView
@end

@implementation MealKitView
- (BOOL)wantsUpdateLayer {
    return YES;
}
- (CALayer*)makeBackingLayer {
    return [CAMetalLayer layer];
}
- (BOOL)acceptsFirstResponder {
    return YES;
}
- (BOOL)acceptsFirstMouse:(NSEvent*)event {
    return YES;
}
@end

@interface MealKitWindowDelegate : NSObject <NSWindowDelegate>
@property(nonatomic) bool closeRequested;
@end

@implementation MealKitWindowDelegate
- (BOOL)windowShouldClose:(NSWindow*)sender {
    self.closeRequested = true; // the game loop ends; the window goes with the Window object
    return NO;
}
@end

namespace mealkit {
namespace {

struct MacState {
    NSWindow* window = nil;
    MealKitView* view = nil;
    CAMetalLayer* layer = nil;
    MealKitWindowDelegate* delegate = nil;
    bool cursorHidden = false;
};

MacState* state(void* p) { return static_cast<MacState*>(p); }

// kVK_* key code (Carbon HIToolbox Events.h) → Win32 virtual key (platform/Input.h)
u8 vkFromKeyCode(unsigned short code) {
    static const u8 table[128] = {
        'A', 'S', 'D', 'F', 'H', 'G', 'Z', 'X',             // 0x00
        'C', 'V', 0, 'B', 'Q', 'W', 'E', 'R',               // 0x08
        'Y', 'T', '1', '2', '3', '4', '6', '5',             // 0x10
        0xBB, '9', '7', 0xBD, '8', '0', 0xDD, 'O',          // 0x18 = 9 7 - 8 0 ] O
        'U', 0xDB, 'I', 'P', 0x0D, 'L', 'J', 0xDE,          // 0x20 U [ I P Return L J '
        'K', 0xBA, 0xDC, 0xBC, 0xBF, 'N', 'M', 0xBE,        // 0x28 K ; \ , / N M .
        0x09, 0x20, 0xC0, 0x08, 0, 0x1B, 0x5C, 0x5B,        // 0x30 Tab Space ` Backspace - Esc RCmd Cmd
        0x10, 0x14, 0x12, 0x11, 0x10, 0x12, 0x11, 0,        // 0x38 Shift Caps Option Control RShift ROption RControl Fn
        0x86, 0x6E, 0, 0x6A, 0, 0x6B, 0, 0x90,              // 0x40 F17 KP. - KP* - KP+ - Clear(NumLock)
        0, 0, 0, 0x6F, 0x0D, 0, 0x6D, 0x87,                 // 0x48 - - - KP/ KPEnter - KP- F18
        0x88, 0, 0x60, 0x61, 0x62, 0x63, 0x64, 0x65,        // 0x50 F19 KP= KP0..KP5
        0x66, 0x67, 0x81, 0x68, 0x69, 0, 0, 0,              // 0x58 KP6 KP7 F20 KP8 KP9
        0x74, 0x75, 0x76, 0x72, 0x77, 0x78, 0, 0x7A,        // 0x60 F5 F6 F7 F3 F8 F9 - F11
        0, 0x7C, 0, 0x7D, 0, 0x79, 0, 0x7B,                 // 0x68 - F13 - F14 - F10 - F12
        0, 0x7E, 0x2D, 0x24, 0x21, 0x2E, 0x73, 0x23,        // 0x70 - F15 Help(Insert) Home PgUp Delete F4 End
        0x71, 0x22, 0x70, 0x25, 0x27, 0x28, 0x26, 0,        // 0x78 F2 PgDn F1 Left Right Down Up
    };
    return code < 128 ? table[code] : 0;
}

// Scale from points to backing pixels
CGFloat backingScale(const MacState& s) { return s.window ? s.window.backingScaleFactor : 1.0; }

// Mouse position in the view, top-left origin, physical pixels
NSPoint pixelPosition(const MacState& s, NSEvent* event) {
    const NSPoint p = [s.view convertPoint:event.locationInWindow fromView:nil];
    const CGFloat scale = backingScale(s);
    return NSMakePoint(p.x * scale, (s.view.bounds.size.height - p.y) * scale);
}

} // namespace

Window::~Window() {
    MacState* s = state(m_platform);
    if (!s) return;
    if (s->cursorHidden) {
        CGAssociateMouseAndMouseCursorPosition(true);
        [NSCursor unhide];
    }
    s->window.delegate = nil;
    [s->window close];
    delete s;
    m_platform = nullptr;
}

bool Window::create(const WindowDesc& desc) {
    @autoreleasepool {
        [NSApplication sharedApplication];
        // A plain executable (no .app bundle) gets a Dock icon, a menu bar and keyboard focus only as a regular app
        [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
        [NSApp finishLaunching];

        auto* s = new MacState;
        m_platform = s;
        const CGFloat scale = NSScreen.mainScreen ? NSScreen.mainScreen.backingScaleFactor : 1.0;
        const NSRect rect = NSMakeRect(0, 0, desc.width / scale, desc.height / scale);
        const NSWindowStyleMask style = NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | NSWindowStyleMaskMiniaturizable |
                                        NSWindowStyleMaskResizable;
        s->window = [[NSWindow alloc] initWithContentRect:rect styleMask:style backing:NSBackingStoreBuffered defer:NO];
        if (!s->window) {
            MEALKIT_ERROR("Cannot create the window (NSWindow)");
            return false;
        }
        s->window.releasedWhenClosed = NO; // ARC owns it
        s->delegate = [MealKitWindowDelegate new];
        s->window.delegate = s->delegate;
        s->window.acceptsMouseMovedEvents = YES;
        s->window.collectionBehavior = NSWindowCollectionBehaviorFullScreenPrimary;
        s->window.title = [NSString stringWithUTF8String:desc.title ? desc.title : "MealKit"];
        if (desc.captionColor != kDefaultCaptionColor) s->window.appearance = [NSAppearance appearanceNamed:NSAppearanceNameDarkAqua];

        s->view = [[MealKitView alloc] initWithFrame:rect];
        s->view.wantsLayer = YES;
        s->window.contentView = s->view;
        s->layer = (CAMetalLayer*)s->view.layer;
        s->layer.contentsScale = s->window.backingScaleFactor;
        [s->window center];
        [s->window makeKeyAndOrderFront:nil];
        [s->window makeFirstResponder:s->view];
        [NSApp activateIgnoringOtherApps:YES];

        const NSRect pixels = [s->view convertRectToBacking:s->view.bounds];
        m_width = static_cast<u32>(pixels.size.width);
        m_height = static_cast<u32>(pixels.size.height);
        s->layer.drawableSize = CGSizeMake(m_width, m_height);
        m_hwnd = (__bridge void*)s->layer;
        m_input.setDisplay(96.0f * static_cast<f32>(s->window.backingScaleFactor), DeviceKind::Desktop);
        MEALKIT_INFO("macOS window %ux%u (scale %.1f)", m_width, m_height, static_cast<double>(s->window.backingScaleFactor));
        return true;
    }
}

bool Window::pumpMessages() {
    m_input.beginFrame();
    MacState* s = state(m_platform);
    if (!s) return !m_quit;
    @autoreleasepool {
        while (NSEvent* event = [NSApp nextEventMatchingMask:NSEventMaskAny untilDate:[NSDate distantPast]
                                                      inMode:NSDefaultRunLoopMode dequeue:YES]) {
            // Key events stay here (AppKit would beep for keys no responder takes), except command shortcuts for the menu
            const bool key = event.type == NSEventTypeKeyDown || event.type == NSEventTypeKeyUp;
            const bool handled = handleMessage((__bridge void*)event, static_cast<u32>(event.type), 0, 0) != 0;
            if (!handled && (!key || (event.modifierFlags & NSEventModifierFlagCommand))) [NSApp sendEvent:event];
        }
    }
    if (s->delegate.closeRequested) m_quit = true, s->delegate.closeRequested = false; // once: keepOpen() takes it back

    const bool focused = s->window.isKeyWindow;
    if (focused != m_focused) {
        m_focused = focused;
        if (!focused) m_input.clear();
    }
    m_minimized = s->window.isMiniaturized; // not the occlusion state: a covered window (or a CI session) still draws

    // Size changes (resizing, fullscreen, moving to a screen with another scale) are read here rather than from notifications
    const NSRect pixels = [s->view convertRectToBacking:s->view.bounds];
    const u32 w = static_cast<u32>(pixels.size.width), h = static_cast<u32>(pixels.size.height);
    if (s->layer.contentsScale != s->window.backingScaleFactor) {
        s->layer.contentsScale = s->window.backingScaleFactor;
        m_input.setDisplay(96.0f * static_cast<f32>(s->window.backingScaleFactor), DeviceKind::Desktop);
    }
    if (w && h && (w != m_width || h != m_height)) {
        m_width = w;
        m_height = h;
        s->layer.drawableSize = CGSizeMake(w, h);
        m_resized = true;
    }
    return !m_quit;
}

void Window::close() { m_quit = true; }

bool Window::consumeResize() {
    const bool r = m_resized;
    m_resized = false;
    return r;
}

void Window::setTitle(const char* utf8) {
    if (MacState* s = state(m_platform)) s->window.title = [NSString stringWithUTF8String:utf8 ? utf8 : ""];
}

void Window::setCursorCaptured(bool captured) {
    MacState* s = state(m_platform);
    if (!s || captured == m_captured) return;
    m_captured = captured;
    // Hidden and held in place: mouse moves still arrive as deltas (camera rotation)
    CGAssociateMouseAndMouseCursorPosition(!captured);
    if (captured && !s->cursorHidden) [NSCursor hide];
    if (!captured && s->cursorHidden) [NSCursor unhide];
    s->cursorHidden = captured;
}

void Window::setCursorVisible(bool visible) {
    MacState* s = state(m_platform);
    if (!s || visible != m_cursorHidden) return;
    m_cursorHidden = !visible;
    if (visible) [NSCursor unhide];
    else [NSCursor hide]; // counted, like the capture's: each hide has its own unhide
}

void Window::setMode(WindowMode mode, u32 width, u32 height) {
    MacState* s = state(m_platform);
    if (!s) return;
    m_mode = mode;
    // Borderless and Fullscreen are both macOS fullscreen (its own space, the window over the whole screen)
    const bool wantFull = mode != WindowMode::Windowed;
    const bool isFull = (s->window.styleMask & NSWindowStyleMaskFullScreen) != 0;
    if (wantFull != isFull) [s->window toggleFullScreen:nil];
    if (!wantFull && width && height) {
        const CGFloat scale = backingScale(*s);
        [s->window setContentSize:NSMakeSize(width / scale, height / scale)];
    }
}

std::vector<DisplaySize> Window::displaySizes() const {
    std::vector<DisplaySize> sizes;
    MacState* s = state(m_platform);
    NSScreen* screen = s && s->window.screen ? s->window.screen : NSScreen.mainScreen;
    if (!screen) return sizes;
    const CGDirectDisplayID display = [screen.deviceDescription[@"NSScreenNumber"] unsignedIntValue];
    if (CFArrayRef modes = CGDisplayCopyAllDisplayModes(display, nullptr)) {
        for (CFIndex i = 0; i < CFArrayGetCount(modes); ++i) {
            auto mode = (CGDisplayModeRef)CFArrayGetValueAtIndex(modes, i);
            sizes.push_back({static_cast<u32>(CGDisplayModeGetPixelWidth(mode)), static_cast<u32>(CGDisplayModeGetPixelHeight(mode))});
        }
        CFRelease(modes);
    }
    if (sizes.empty()) {
        const NSRect pixels = [screen convertRectToBacking:screen.frame];
        sizes.push_back({static_cast<u32>(pixels.size.width), static_cast<u32>(pixels.size.height)});
    }
    std::sort(sizes.begin(), sizes.end(), [](const DisplaySize& a, const DisplaySize& b) {
        return a.width != b.width ? a.width > b.width : a.height > b.height;
    });
    sizes.erase(std::unique(sizes.begin(), sizes.end(),
                            [](const DisplaySize& a, const DisplaySize& b) { return a.width == b.width && a.height == b.height; }),
                sizes.end());
    return sizes;
}

// In points (screen coordinates, bottom-left origin): only this platform reads them back
WindowPlacement Window::placement() const {
    WindowPlacement p;
    MacState* s = state(m_platform);
    if (!s) return p;
    const NSRect frame = s->window.frame;
    p.x = static_cast<i32>(frame.origin.x);
    p.y = static_cast<i32>(frame.origin.y);
    p.width = static_cast<i32>(frame.size.width);
    p.height = static_cast<i32>(frame.size.height);
    p.maximized = s->window.isZoomed;
    return p;
}

void Window::setPlacement(const WindowPlacement& placement) {
    MacState* s = state(m_platform);
    if (!s || placement.width <= 0 || placement.height <= 0) return;
    // constrainFrameRect keeps a placement from a missing screen on one that is there
    const NSRect frame = NSMakeRect(placement.x, placement.y, placement.width, placement.height);
    [s->window setFrame:[s->window constrainFrameRect:frame toScreen:s->window.screen ?: NSScreen.mainScreen] display:YES];
    if (placement.maximized && !s->window.isZoomed) [s->window zoom:nil];
}

void Window::setMessageHook(MessageHook hook, void* user) {
    m_hook = hook;
    m_hookUser = user;
}

// hwnd is the NSEvent*, msg its NSEventType
std::intptr_t Window::handleMessage(void* hwnd, u32 msg, std::uintptr_t wparam, std::intptr_t lparam) {
    if (m_hook) {
        const std::intptr_t handled = m_hook(m_hookUser, hwnd, msg, wparam, lparam);
        if (handled) return handled;
    }
    MacState* s = state(m_platform);
    NSEvent* event = (__bridge NSEvent*)hwnd;
    if (!s || !event) return 0;
    const bool ours = event.window == s->window;
    switch (event.type) {
    case NSEventTypeKeyDown: {
        if ((event.modifierFlags & NSEventModifierFlagCommand) && event.keyCode == 0x0C) { // Cmd+Q
            m_quit = true;
            return 1;
        }
        if (const u8 vk = vkFromKeyCode(event.keyCode)) m_input.setKey(vk, true);
        if (event.modifierFlags & (NSEventModifierFlagCommand | NSEventModifierFlagControl)) return 1;
        NSString* text = event.characters;
        for (NSUInteger i = 0; i < text.length; ++i) {
            u32 c = [text characterAtIndex:i];
            if (c >= 0xD800 && c < 0xDC00 && i + 1 < text.length) { // surrogate pair
                const u32 low = [text characterAtIndex:++i];
                c = 0x10000 + ((c - 0xD800) << 10) + (low - 0xDC00);
            }
            if (c == 0x7F && (event.modifierFlags & NSEventModifierFlagOption)) continue; // Option+Backspace is a word (Input::presses)
            if (c == 0x7F) m_input.addText(8); // Backspace
            else if (c >= 0x20 && !(c >= 0xF700 && c <= 0xF8FF)) m_input.addText(c); // not the function key range
        }
        return 1;
    }
    case NSEventTypeKeyUp:
        if (const u8 vk = vkFromKeyCode(event.keyCode)) m_input.setKey(vk, false);
        return 1;
    case NSEventTypeFlagsChanged: {
        const NSEventModifierFlags f = event.modifierFlags;
        m_input.setKey(key::Shift, (f & NSEventModifierFlagShift) != 0);
        m_input.setKey(key::Control, (f & NSEventModifierFlagControl) != 0);
        m_input.setKey(key::Alt, (f & NSEventModifierFlagOption) != 0);
        m_input.setKey(0x5B, (f & NSEventModifierFlagCommand) != 0);
        break;
    }
    case NSEventTypeLeftMouseDown:
    case NSEventTypeLeftMouseUp:
    case NSEventTypeRightMouseDown:
    case NSEventTypeRightMouseUp:
    case NSEventTypeOtherMouseDown:
    case NSEventTypeOtherMouseUp: {
        if (!ours) break;
        const bool down = event.type == NSEventTypeLeftMouseDown || event.type == NSEventTypeRightMouseDown ||
                          event.type == NSEventTypeOtherMouseDown;
        const NSPoint p = pixelPosition(*s, event);
        // A click on the title bar or a window edge isn't the game's
        if (down && (p.y < 0 || p.x < 0 || p.x >= m_width || p.y >= m_height)) break;
        m_input.setMousePosition(static_cast<f32>(p.x), static_cast<f32>(p.y));
        const MouseButton button = event.type == NSEventTypeLeftMouseDown || event.type == NSEventTypeLeftMouseUp     ? MouseButton::Left
                                   : event.type == NSEventTypeRightMouseDown || event.type == NSEventTypeRightMouseUp ? MouseButton::Right
                                                                                                                      : MouseButton::Middle;
        if (button == MouseButton::Middle && event.buttonNumber != 2) break;
        m_input.setMouse(button, down);
        break;
    }
    case NSEventTypeMouseMoved:
    case NSEventTypeLeftMouseDragged:
    case NSEventTypeRightMouseDragged:
    case NSEventTypeOtherMouseDragged: {
        if (!ours && !m_captured) break;
        const NSPoint p = pixelPosition(*s, event);
        m_input.setMousePosition(static_cast<f32>(p.x), static_cast<f32>(p.y));
        const CGFloat scale = backingScale(*s);
        m_input.addMouseDelta(static_cast<f32>(event.deltaX * scale), static_cast<f32>(event.deltaY * scale)); // deltaY: + = down
        break;
    }
    case NSEventTypeScrollWheel: {
        if (!ours) break;
        // A wheel gives lines; a trackpad gives pixels, about 10 to a notch
        const CGFloat dy = event.hasPreciseScrollingDeltas ? event.scrollingDeltaY / 10.0 : event.scrollingDeltaY;
        if (dy != 0) m_input.addWheel(static_cast<f32>(dy));
        break;
    }
    default: break;
    }
    return 0;
}

bool clipboardText(std::string& out) {
    NSString* text = [NSPasteboard.generalPasteboard stringForType:NSPasteboardTypeString];
    if (text.length == 0) return false;
    out = text.UTF8String;
    return true;
}

void setClipboardText(const std::string& text) {
    NSString* string = [NSString stringWithUTF8String:text.c_str()];
    if (!string) return;
    [NSPasteboard.generalPasteboard clearContents];
    [NSPasteboard.generalPasteboard setString:string forType:NSPasteboardTypeString];
}

} // namespace mealkit
