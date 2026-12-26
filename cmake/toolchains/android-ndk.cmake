# Android arm64 from a Linux host (build.ps1 AndroidHeadless): the NDK's own toolchain file with MealKit's choices.
#   NDK: $ANDROID_NDK_HOME, else the newest <sdk>/ndk/<version> under $ANDROID_HOME or ~/.local/share/MealKit/tools/android-sdk
#   (build.ps1 finds it and passes MEALKIT_ANDROID_NDK; set it yourself when configuring by hand).
# Build tools that run during the build (SimCheck, StringCheck, SoundNames, LayoutCheck) come from a Linux build of the same project:
# MEALKIT_HOST_TOOLS=<project>/build/linux/<Release or Headless>/tools in the environment at configure time (windows-host-tool.sh
# runs the tool of the same name; it only strips an .exe suffix, so it serves Android too).
if(NOT MEALKIT_ANDROID_NDK AND DEFINED ENV{MEALKIT_ANDROID_NDK})
    set(MEALKIT_ANDROID_NDK "$ENV{MEALKIT_ANDROID_NDK}")
endif()
if(NOT EXISTS "${MEALKIT_ANDROID_NDK}/build/cmake/android.toolchain.cmake")
    message(FATAL_ERROR "No Android NDK at '${MEALKIT_ANDROID_NDK}' (set MEALKIT_ANDROID_NDK, see ${CMAKE_CURRENT_LIST_FILE})")
endif()
# try_compile projects re-read this file without the cache: pass the NDK path on
list(APPEND CMAKE_TRY_COMPILE_PLATFORM_VARIABLES MEALKIT_ANDROID_NDK)

# 64-bit ARM only: every phone sold with Vulkan 1.3 is arm64, and Google Play requires 64-bit
set(ANDROID_ABI arm64-v8a CACHE STRING "")
# API 26 (Android 8): AAudio and the NDK's posix functions the platform layer uses. The front end will raise it (Vulkan 1.3)
set(ANDROID_PLATFORM android-26 CACHE STRING "")
set(ANDROID_STL c++_static CACHE STRING "") # one static executable, like the other shipping builds
set(ANDROID_ARM_NEON ON)
# Where tools/android_test.ps1 puts the engine folder's files on the device (cmake/MealKit.cmake MEALKIT_DEVICE_ROOT)
set(MEALKIT_DEVICE_ROOT /data/local/tmp/mealkit CACHE STRING "")
include("${MEALKIT_ANDROID_NDK}/build/cmake/android.toolchain.cmake")

# APK tools (cmake/AndroidApk.cmake): the SDK the NDK sits in (<sdk>/ndk/<version>) and a JDK (JAVA_HOME or MealKit's tools folder)
get_filename_component(mealkit_android_sdk "${MEALKIT_ANDROID_NDK}/../.." ABSOLUTE)
set(MEALKIT_ANDROID_SDK "${mealkit_android_sdk}" CACHE PATH "Android SDK (build-tools, platforms) for the APK")
if(DEFINED ENV{JAVA_HOME})
    set(mealkit_android_jdk "$ENV{JAVA_HOME}")
else()
    set(mealkit_android_jdk "$ENV{HOME}/.local/share/MealKit/tools/jdk")
endif()
set(MEALKIT_ANDROID_JDK "${mealkit_android_jdk}" CACHE PATH "JDK (jar, keytool, java for apksigner) for the APK")

if(DEFINED ENV{MEALKIT_HOST_TOOLS})
    set(CMAKE_CROSSCOMPILING_EMULATOR "${CMAKE_CURRENT_LIST_DIR}/windows-host-tool.sh;$ENV{MEALKIT_HOST_TOOLS}")
endif()
