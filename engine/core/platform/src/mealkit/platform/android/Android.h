#pragma once
// Android app state shared by the platform files (platform/android/, posix/ on Android). Not part of the platform API.
// Activity.cpp sets it when the NativeActivity starts; headless exes run from adb have none (nullptr, empty strings).
#include "mealkit/platform/Gamepad.h"

#include <string>

struct android_app;

namespace mealkit::android {

android_app* app();                  // the native_app_glue state, nullptr outside an APK
const std::string& filesDirectory(); // the app's internal files folder (the extracted game files, user data), empty outside an APK

// The pad the activity's input callback (Window.cpp) fills from gamepad key and joystick motion events; Gamepads::update copies it.
// Both run on the thread that pumps the looper, so no lock. NDK input events carry no connect/disconnect, so a pad stays connected
// once it has sent an event (until the process ends).
PadState& padInput();

void setApp(android_app* app, const std::string& filesDirectory); // Activity.cpp only

} // namespace mealkit::android
