// TextToSpeech, a Java object with callbacks: MealKitActivity holds it (cmake/android/MealKitActivity.java)
#include "mealkit/core/Log.h"
#include "mealkit/platform/Speech.h"
#include "mealkit/platform/android/Android.h"

#include <android_native_app_glue.h>

#include <algorithm>

namespace mealkit {
namespace {

f32 g_rate = 1.0f;

// Calls a method of the activity on this thread; false if this APK's activity doesn't have it (built by an older engine)
template <class Call>
bool withActivity(const char* name, const char* signature, Call&& call) {
    android_app* app = android::app();
    if (!app || !app->activity || !app->activity->vm) return false;
    JavaVM* vm = app->activity->vm;
    JNIEnv* env = nullptr;
    bool attached = false;
    if (vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6) != JNI_OK) {
        if (vm->AttachCurrentThread(&env, nullptr) != JNI_OK) return false;
        attached = true;
    }
    bool done = false;
    jclass cls = env->GetObjectClass(app->activity->clazz);
    if (jmethodID method = cls ? env->GetMethodID(cls, name, signature) : nullptr) done = call(env, app->activity->clazz, method);
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
        done = false;
    }
    if (cls) env->DeleteLocalRef(cls);
    if (attached) vm->DetachCurrentThread();
    return done;
}

} // namespace

bool speak(const std::string& text, bool now, const std::string& language) {
    return withActivity("speak", "([BZLjava/lang/String;F)Z", [&](JNIEnv* env, jobject activity, jmethodID method) {
        jbyteArray bytes = env->NewByteArray(static_cast<jsize>(text.size())); // UTF-8 as is: NewStringUTF takes Java's own kind of it
        env->SetByteArrayRegion(bytes, 0, static_cast<jsize>(text.size()), reinterpret_cast<const jbyte*>(text.data()));
        jstring lang = env->NewStringUTF(language.c_str());
        const bool said = env->CallBooleanMethod(activity, method, bytes, static_cast<jboolean>(now), lang, static_cast<jfloat>(g_rate)) == JNI_TRUE;
        env->DeleteLocalRef(lang);
        env->DeleteLocalRef(bytes);
        return said;
    });
}

void stopSpeaking() {
    withActivity("stopSpeaking", "()V", [](JNIEnv* env, jobject activity, jmethodID method) {
        env->CallVoidMethod(activity, method);
        return true;
    });
}

void setSpeechRate(f32 rate) { g_rate = std::clamp(rate, 0.5f, 3.0f); }

bool systemScreenReader() {
    return withActivity("systemScreenReader", "()Z", [](JNIEnv* env, jobject activity, jmethodID method) { return env->CallBooleanMethod(activity, method) == JNI_TRUE; });
}

} // namespace mealkit
