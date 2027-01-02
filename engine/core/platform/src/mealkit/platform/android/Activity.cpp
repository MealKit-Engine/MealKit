// Android entry point: the NativeActivity (no Java code) runs android_main on its own thread through the NDK's native_app_glue.
// It copies the game files packed in the APK's assets/ (the export folder: pack, chunks, build.txt, notices) into the app's
// internal files folder when they changed, so the engine reads them with plain file calls like on desktops (executableDirectory()
// is that folder here), then runs the game's main (MEALKIT_GAME_MAIN defines mealkitGameMain on Android).
#include "Android.h"

#include "mealkit/core/Log.h"
#include "mealkit/platform/Paths.h"

#include <android/asset_manager.h>
#include <android/log.h>
#include <android/native_activity.h>
#include <android/window.h>
#include <android_native_app_glue.h>

#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

int mealkitGameMain(int argc, char** argv); // MEALKIT_GAME_MAIN (mealkit/game/GameMain.h)

namespace {

bool readAsset(AAssetManager* assets, const char* name, std::string& out) {
    AAsset* a = AAssetManager_open(assets, name, AASSET_MODE_BUFFER);
    if (!a) return false;
    out.assign(static_cast<const char*>(AAsset_getBuffer(a)), static_cast<size_t>(AAsset_getLength(a)));
    AAsset_close(a);
    return true;
}

// Every file at the root of assets/, when build.txt (written by each export: version, commit, content, time) differs from the copy
bool extractGameFiles(AAssetManager* assets, const std::string& dir) {
    std::string stamp, current;
    readAsset(assets, "build.txt", stamp);
    if (!stamp.empty() && mealkit::readTextFile(dir + "/build.txt", current) && current == stamp) return true;
    AAssetDir* root = AAssetManager_openDir(assets, "");
    if (!root) return false;
    bool ok = true;
    std::vector<char> buffer(1 << 20);
    while (const char* name = AAssetDir_getNextFileName(root)) {
        AAsset* a = AAssetManager_open(assets, name, AASSET_MODE_STREAMING);
        if (!a) continue;
        const std::string path = dir + "/" + name, part = path + ".part";
        FILE* f = std::fopen(part.c_str(), "wb");
        int n = 0;
        while (f && (n = AAsset_read(a, buffer.data(), buffer.size())) > 0)
            if (std::fwrite(buffer.data(), 1, static_cast<size_t>(n), f) != static_cast<size_t>(n)) n = -1;
        AAsset_close(a);
        const bool written = f && n == 0 && std::fclose(f) == 0;
        if (!written || std::rename(part.c_str(), path.c_str()) != 0) {
            __android_log_print(ANDROID_LOG_ERROR, "MealKit", "Cannot copy %s to %s", name, path.c_str());
            ok = false;
        }
    }
    AAssetDir_close(root);
    return ok;
}

} // namespace

extern "C" void android_main(android_app* app) {
    ANativeActivity* activity = app->activity;
    const std::string files = activity->internalDataPath ? activity->internalDataPath : "";
    mealkit::android::setApp(app, files);
    ANativeActivity_setWindowFlags(activity, AWINDOW_FLAG_KEEP_SCREEN_ON | AWINDOW_FLAG_FULLSCREEN, 0);
    if (files.empty() || !mealkit::createDirectories(files) || !extractGameFiles(activity->assetManager, files)) {
        __android_log_print(ANDROID_LOG_ERROR, "MealKit", "Cannot set up the game files in '%s'", files.c_str());
    } else {
        // The library name stands for the exe name (argv[0])
        std::vector<std::string> args = {"mealkit"};
#if MEALKIT_DEBUG_UI
        // A test build (MEALKIT_PHONE_DEBUG_UI) takes options, one a line: adb push args.txt /sdcard/Android/data/<package>/files/
        std::string lines;
        if (activity->externalDataPath && mealkit::readTextFile(std::string(activity->externalDataPath) + "/args.txt", lines))
            for (size_t at = 0; at < lines.size();) {
                const size_t end = std::min(lines.find('\n', at), lines.size());
                if (end > at) args.push_back(lines.substr(at, end - at));
                at = end + 1;
            }
#endif
        std::vector<char*> argv;
        for (std::string& arg : args) argv.push_back(arg.data());
        argv.push_back(nullptr);
        const int code = mealkitGameMain(static_cast<int>(args.size()), argv.data());
        __android_log_print(ANDROID_LOG_INFO, "MealKit", "Game ended (%d)", code);
    }
    // Ask the activity to close and handle events until the system destroys it (native_app_glue must see the destroy)
    ANativeActivity_finish(activity);
    while (!app->destroyRequested) {
        android_poll_source* source = nullptr;
        if (ALooper_pollOnce(-1, nullptr, nullptr, reinterpret_cast<void**>(&source)) >= 0 && source) source->process(app, source);
    }
    mealkit::android::setApp(nullptr, files);
}
