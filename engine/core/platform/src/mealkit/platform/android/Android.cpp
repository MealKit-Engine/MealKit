// Android app state (Android.h). In the core sources so posix/Paths.cpp can ask for the files folder in every Android build;
// only the front end (Activity.cpp) ever sets it.
#include "Android.h"

namespace mealkit::android {
namespace {

android_app* g_app = nullptr;
std::string g_filesDirectory;

} // namespace

android_app* app() { return g_app; }

const std::string& filesDirectory() { return g_filesDirectory; }

void setApp(android_app* app, const std::string& filesDirectory) {
    g_app = app;
    g_filesDirectory = filesDirectory;
}

} // namespace mealkit::android
