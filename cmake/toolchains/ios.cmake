# iOS and iPadOS, arm64, from a Mac with Xcode (build.ps1 IosSimulator, IosExport). MEALKIT_IOS_SIMULATOR=ON: for Xcode's Simulator
# (a Mac with Apple silicon), else for devices.
# Build tools that run during the build (SimCheck, StringCheck, SoundNames, LayoutCheck) come from the Mac's Release build of the same project:
# MEALKIT_HOST_TOOLS=<project>/build/macos/Release/tools in the environment at configure time, as for Android.
set(CMAKE_SYSTEM_NAME iOS)
set(CMAKE_SYSTEM_PROCESSOR arm64)
list(APPEND CMAKE_TRY_COMPILE_PLATFORM_VARIABLES MEALKIT_IOS_SIMULATOR)
if(MEALKIT_IOS_SIMULATOR)
    set(CMAKE_OSX_SYSROOT iphonesimulator CACHE STRING "")
else()
    set(CMAKE_OSX_SYSROOT iphoneos CACHE STRING "")
endif()
set(CMAKE_OSX_ARCHITECTURES arm64 CACHE STRING "")
set(CMAKE_OSX_DEPLOYMENT_TARGET 16.3 CACHE STRING "") # the C++ library writes floating-point numbers (std::to_chars) since 16.3
set(CMAKE_MACOSX_BUNDLE OFF) # plain programs; cmake/IosApp.cmake makes the .app
if(DEFINED ENV{MEALKIT_HOST_TOOLS})
    set(CMAKE_CROSSCOMPILING_EMULATOR "${CMAKE_CURRENT_LIST_DIR}/windows-host-tool.sh;$ENV{MEALKIT_HOST_TOOLS}")
endif()
