#pragma once
// Android app state shared by the platform files (platform/android/, posix/ on Android). Not part of the platform API.
// Activity.cpp sets it when the NativeActivity starts; headless exes run from adb have none (nullptr, empty strings).
#include <string>

struct android_app;

namespace mealkit::android {

android_app* app();                  // the native_app_glue state, nullptr outside an APK
const std::string& filesDirectory(); // the app's internal files folder (the extracted game files, user data), empty outside an APK

void setApp(android_app* app, const std::string& filesDirectory); // Activity.cpp only

} // namespace mealkit::android
