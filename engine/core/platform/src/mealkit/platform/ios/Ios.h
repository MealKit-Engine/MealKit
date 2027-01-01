#pragma once

// What UIKit's main thread and the game's thread share on iOS (platform/ios only). Everything is read and written under `mutex`.
#include "mealkit/platform/Input.h"

#include <condition_variable>
#include <mutex>
#include <string>
#include <vector>

namespace mealkit::ios {

enum class EventKind : u8 { Button, Move, Finger, Key, Focus, Blur };

struct Event {
    EventKind kind;
    bool down = false;
    u32 value = 0; // mouse button, finger id, key
    f32 x = 0.0f, y = 0.0f;
};

struct Shared {
    std::mutex mutex;
    std::condition_variable changed;
    void* layer = nullptr; // the view's CAMetalLayer, which lives as long as the program
    u32 width = 0, height = 0; // pixels
    SafeArea safe;
    f32 scale = 1.0f; // pixels a point
    bool tablet = false;
    std::vector<Event> events;
    // The system stops a program that draws in the background: the game's thread waits in pumpMessages (parked) until it is back in front
    bool background = false, parked = false;
    // The text dialog's answer
    bool answered = false, answerOk = false;
    std::string answer;
};

Shared& shared();
// Shows a dialog with a text field and the system's keyboard; its answer arrives in Shared. Any thread
void showTextDialog(const std::string& current, u32 maxChars);
// Takes the loading screen away: the game draws. Any thread
void hideLoading();

} // namespace mealkit::ios
