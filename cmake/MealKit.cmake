# Attaches the MealKit engine to a CMake project. Shared by the engine repo (D:\MealKit) and game project folders.
#
#   cmake_minimum_required(VERSION 3.25)
#   project(MyGame LANGUAGES CXX)
#   include(${MEALKIT_ROOT}/cmake/MealKit.cmake)
#   mealkit_add_game(MyGame)   # source/sim, source/view, source/app
#
# Build kind (MEALKIT_BUILD_KIND, set by build_project.bat):
#   Game    shipping: a single <name>.exe with the engine as a static library (static CRT). build/<os>/Release, Debug, Profile
#   Editor  for the editor: engine is mealkit.dll (dynamic CRT), game code is <name>_game.dll. build/<os>/Editor
#   (<os> = MEALKIT_BUILD_OS: windows, linux, macos; tools/build_dirs.ps1, docs/DECISIONS.md 2026-11-24 "Build trees per OS")
#           The engine repo builds mealkit.dll and MkEditor.exe; game projects import them (MealKitTargets.cmake) and build only the game DLL.
#
# Must be included from the top-level CMakeLists.txt: the global settings below (C++20, CRT) must apply to game targets too for linking.
include_guard(GLOBAL)

# The OS folder of build trees and exports (build/<os>/<Config>, export/<os>/<name>); the same names as tools/build_dirs.ps1
if(CMAKE_HOST_WIN32)
    set(MEALKIT_BUILD_OS windows)
elseif(CMAKE_HOST_APPLE)
    set(MEALKIT_BUILD_OS macos)
else()
    set(MEALKIT_BUILD_OS linux)
endif()

# Windows uses MSVC (or clang-cl). Linux/macOS build headless targets (<game>_headless, engine unit tests) with Clang/GCC (CI determinism comparison).
# Linux also builds the front end (X11 window, Vulkan renderer, editor) with MEALKIT_LINUX_FRONTEND=ON (build.ps1 Editor/Vulkan; macOS: ROADMAP stage 5).
if(WIN32)
    if(NOT MSVC)
        message(FATAL_ERROR "MealKit on Windows needs MSVC or clang-cl.")
    endif()
    # build.ps1 HeadlessOnly: the Linux/macOS CI build (core only) on Windows, to catch front-end leaks before pushing
    option(MEALKIT_FORCE_HEADLESS_ONLY "Build only the core and headless targets, as on Linux/macOS" OFF)
    set(MEALKIT_HEADLESS_ONLY ${MEALKIT_FORCE_HEADLESS_ONLY})
else()
    if(NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
        message(FATAL_ERROR "MealKit headless builds need Clang or GCC (got ${CMAKE_CXX_COMPILER_ID}).")
    endif()
    set(MEALKIT_HEADLESS_ONLY ON)
    if(EMSCRIPTEN)
        option(MEALKIT_FORCE_HEADLESS_ONLY "Build only the core and headless targets, as wasm that runs under node" OFF)
        # Emscripten's default stack is 64 KB, which the simulation overflows (silently: it corrupts memory, then hangs or
        # reads out of bounds). 1 MB is what a Windows main thread has
        add_link_options(-sSTACK_SIZE=1MB)
    endif()
    if(EMSCRIPTEN AND MEALKIT_FORCE_HEADLESS_ONLY)
        # build.ps1 WebHeadless: <game>_headless and the engine tests as wasm, to compare the browser's simulation with
        # desktop builds (replays, per-tick hashes). They run under node with the host's files
        add_compile_definitions(MEALKIT_WEB_HEADLESS=1) # files are on disk, nothing to download (platform/Pack.cpp)
        add_link_options(-sSTACK_OVERFLOW_CHECK=1 -sNODERAWFS=1 -sENVIRONMENT=node -sALLOW_MEMORY_GROWTH=1 -sEXIT_RUNTIME=1)
    elseif(EMSCRIPTEN)
        # Browser (build.ps1 WebExport, Emscripten toolchain): the shipping game only, on WebGPU, one thread (no SharedArrayBuffer
        # needed, unless voice turns on the AudioWorklet below), multiplayer only through a relay server (tools/relay.py), no live connection. Built on a Linux host; exports go to export/web/<name>
        set(MEALKIT_HEADLESS_ONLY OFF)
        set(MEALKIT_RHI "WebGPU" CACHE STRING "RHI backend: DX12 / Vulkan / WebGPU" FORCE)
        set(MEALKIT_ONLINE "None" CACHE STRING "Online backend: Auto, Steam, EOS, None" FORCE)
        # Voice chat (docs/DECISIONS.md 2026-12-16): miniaudio captures and plays on an AudioWorklet instead of the main thread's
        # ScriptProcessorNode, which needs Wasm Workers and so shared memory (SharedArrayBuffer): the page must be cross-origin
        # isolated (COOP and COEP headers; the export writes a `_headers` file, tools/serve_web.py serves them locally). Off unless
        # asked: build.ps1 WebExport turns it on for a project whose code includes mealkit/voice/ (MEALKIT_WEB_AUDIO_WORKLET=0|1
        # in the environment overrides). A game without voice stays single-threaded and needs no headers.
        option(MEALKIT_WEB_AUDIO_WORKLET "Browser: sound on an AudioWorklet (voice chat); the page must be cross-origin isolated" OFF)
        if(MEALKIT_WEB_AUDIO_WORKLET)
            add_compile_definitions(MA_ENABLE_AUDIO_WORKLETS)
            add_compile_options(-sWASM_WORKERS=1)
            # Real pthreads beside the Wasm Workers: Emscripten's Wasm Workers-only libc lacks most of pthreads (libc++, miniaudio and
            # Jolt need them), and -sAUDIO_WORKLET needs WASM_WORKERS. The job system stays on the main thread (jobs/Jobs.cpp)
            add_compile_definitions(MEALKIT_WEB_AUDIO_WORKLET=1)
            add_compile_options(-pthread)
            add_link_options(-pthread -sAUDIO_WORKLET=1 -sWASM_WORKERS=1 -sPTHREAD_POOL_SIZE=1)
        endif()
    elseif(ANDROID)
        # Android arm64 (cmake/toolchains/android-ndk.cmake): build.ps1 AndroidHeadless passes MEALKIT_FORCE_HEADLESS_ONLY for the
        # determinism comparison; otherwise the shipping game as a NativeActivity library (lib<name>.so) on Vulkan, packed into an
        # APK by build.ps1 AndroidExport (cmake/AndroidApk.cmake). No online backend, debug UI or live connection there yet
        option(MEALKIT_FORCE_HEADLESS_ONLY "Build only the core and headless targets (exes run from adb)" OFF)
        if(NOT MEALKIT_FORCE_HEADLESS_ONLY)
            set(MEALKIT_HEADLESS_ONLY OFF)
            set(MEALKIT_RHI "Vulkan" CACHE STRING "RHI backend: DX12 / Vulkan / WebGPU" FORCE)
            set(MEALKIT_ONLINE "None" CACHE STRING "Online backend: Auto, Steam, EOS, None" FORCE)
            enable_language(C) # the NDK's native_app_glue
        endif()
    elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        option(MEALKIT_LINUX_FRONTEND "Linux: build the X11 window, Vulkan renderer and editor (build.ps1 Editor/Vulkan pass ON)" OFF)
        if(MEALKIT_LINUX_FRONTEND)
            set(MEALKIT_HEADLESS_ONLY OFF)
            if(NOT MEALKIT_RHI STREQUAL "WebGPU") # Vulkan, or WebGPU (build.ps1 WebGPU/WebGPUEditor); no DX12 here
                set(MEALKIT_RHI "Vulkan" CACHE STRING "RHI backend: DX12 / Vulkan / WebGPU" FORCE)
            endif()
        endif()
    elseif(CMAKE_SYSTEM_NAME STREQUAL "iOS")
        # iPhone and iPad (cmake/toolchains/ios.cmake; build.ps1 IosSimulator, IosExport): the shipping game only (platform/ios/,
        # cmake/IosApp.cmake). Devices: Vulkan through the MoltenVK framework inside the .app. Simulator: WebGPU through Dawn, because its
        # Metal has no argument buffers, which Vulkan's texture arrays need. No live connection or online backend
        set(MEALKIT_HEADLESS_ONLY OFF)
        set(MEALKIT_ONLINE "None" CACHE STRING "Online backend: Auto, Steam, EOS, None" FORCE)
        enable_language(OBJCXX)
        if(MEALKIT_IOS_SIMULATOR)
            set(MEALKIT_RHI "WebGPU" CACHE STRING "RHI backend: DX12 / Vulkan / WebGPU" FORCE)
            include("${CMAKE_CURRENT_LIST_DIR}/DawnSimulator.cmake")
        else()
            set(MEALKIT_RHI "Vulkan" CACHE STRING "RHI backend: DX12 / Vulkan / WebGPU" FORCE)
            include("${CMAKE_CURRENT_LIST_DIR}/MoltenVK.cmake")
        endif()
    elseif(APPLE)
        # macOS: a Cocoa window with a CAMetalLayer, Vulkan through MoltenVK (platform/macos/; build.ps1 passes ON for every front end
        # configuration). The Vulkan SDK supplies MoltenVK, the loader and DXC. No editor or online backend there yet
        option(MEALKIT_MACOS_FRONTEND "macOS: build the Cocoa window and the Vulkan (MoltenVK) renderer" OFF)
        if(MEALKIT_MACOS_FRONTEND)
            set(MEALKIT_HEADLESS_ONLY OFF)
            set(MEALKIT_RHI "Vulkan" CACHE STRING "RHI backend: DX12 / Vulkan / WebGPU" FORCE)
            set(MEALKIT_ONLINE "None" CACHE STRING "Online backend: Auto, Steam, EOS, None" FORCE)
            enable_language(OBJCXX) # platform/macos/Window.mm
        endif()
    endif()
endif()

get_filename_component(MEALKIT_ENGINE_DIR "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
# Builds that run on another device (cmake/toolchains/android-ndk.cmake sets MEALKIT_DEVICE_ROOT) bake device paths instead of host
# ones where an exe remembers a folder (dev project folder, the engine folder the tests read): the engine folder becomes the root,
# and a project outside it becomes <root>/<name>. tools/android_test.ps1 pushes the files to the same places
set(MEALKIT_DEVICE_ROOT "" CACHE STRING "Folder on the target device that stands for the engine folder (empty: run on this computer)")
function(mealkit_device_path out path name)
    if(MEALKIT_DEVICE_ROOT)
        string(FIND "${path}/" "${MEALKIT_ENGINE_DIR}/" at)
        if(at EQUAL 0)
            string(REPLACE "${MEALKIT_ENGINE_DIR}" "${MEALKIT_DEVICE_ROOT}" path "${path}")
        else()
            set(path "${MEALKIT_DEVICE_ROOT}/${name}")
        endif()
    endif()
    set(${out} "${path}" PARENT_SCOPE)
endfunction()
# Engine version (repo root VERSION). Compared with the project's mealkit.project engineVersion.
file(STRINGS "${MEALKIT_ENGINE_DIR}/VERSION" MEALKIT_VERSION LIMIT_COUNT 1)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${MEALKIT_ENGINE_DIR}/VERSION")
# Docs address that engine messages point to (docs repo MealKit-Docs, not yet open before release).
# Before 1.0 the docs have one branch, master, so latest; from 1.0, the docs branch of the engine MINOR version (docs/DECISIONS.md 2026-10-21)
string(REGEX MATCH "^[0-9]+\.[0-9]+" MEALKIT_VERSION_MINOR "${MEALKIT_VERSION}")
if(MEALKIT_VERSION VERSION_LESS 1.0)
    set(MEALKIT_DOCS_URL "https://mealkit.readthedocs.io/en/latest/")
else()
    set(MEALKIT_DOCS_URL "https://mealkit.readthedocs.io/en/${MEALKIT_VERSION_MINOR}/")
endif()
get_filename_component(mealkit_source_dir "${CMAKE_SOURCE_DIR}" ABSOLUTE)
if(mealkit_source_dir STREQUAL MEALKIT_ENGINE_DIR)
    set(MEALKIT_IS_ENGINE ON)
else()
    set(MEALKIT_IS_ENGINE OFF)
endif()

set(MEALKIT_BUILD_KIND "Game" CACHE STRING "Game: shipping static exe / Editor: mealkit.dll + MkEditor + game DLL")
set_property(CACHE MEALKIT_BUILD_KIND PROPERTY STRINGS Game Editor)
if(NOT MEALKIT_BUILD_KIND MATCHES "^(Game|Editor)$")
    message(FATAL_ERROR "MEALKIT_BUILD_KIND must be Game or Editor (got '${MEALKIT_BUILD_KIND}')")
endif()
if(ANDROID AND MEALKIT_BUILD_KIND STREQUAL "Editor")
    message(FATAL_ERROR "The Android build is the game only (build.ps1 AndroidExport); the editor runs on Windows and Linux.")
endif()
if(APPLE AND MEALKIT_BUILD_KIND STREQUAL "Editor")
    message(FATAL_ERROR "The macOS and iOS builds are the game only for now; the editor runs on Windows and Linux.")
endif()
if(EMSCRIPTEN AND MEALKIT_BUILD_KIND STREQUAL "Editor")
    message(FATAL_ERROR "The browser build is the game only (build.ps1 WebExport); the editor runs on Windows and Linux.")
endif()
if(MEALKIT_HEADLESS_ONLY AND MEALKIT_BUILD_KIND STREQUAL "Editor")
    message(FATAL_ERROR "The editor build needs a front end: Windows, or Linux with -DMEALKIT_LINUX_FRONTEND=ON (build.ps1 Editor). macOS: ROADMAP stage 5.")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

# Build speed (clang/GCC only; MSVC keeps its own setup: ccache there needs /Z7 instead of PDBs).
# ccache, when installed: rebuilds after a branch switch, a module or sample bump, or a fresh build tree come from the cache.
# Settings go on the command line (ccache 4.8+): PCH files are reused across compiles (pch_defines, time_macros, with clang's
# -fno-pch-timestamp below). No base_dir: it would make __FILE__ and debug info paths relative.
# MEALKIT_CCACHE_ANY_FOLDER (default: where tools/build_cache.sh has a shared folder, so cloud machines) takes that so that a second checkout
# (a git worktree) finds what the first one compiled. No precompiled headers then: they hold the full paths of the checkout that made them.
option(MEALKIT_CCACHE "Compile through ccache when it is installed (clang/GCC)" ON)
set(mealkit_shared_cache "$ENV{MEALKIT_SHARED_CACHE}")
if(NOT mealkit_shared_cache)
    set(mealkit_shared_cache /mnt/project-files/build-cache)
endif()
if(CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux" AND IS_DIRECTORY "${mealkit_shared_cache}/")
    set(mealkit_any_folder ON)
else()
    set(mealkit_any_folder OFF)
endif()
option(MEALKIT_CCACHE_ANY_FOLDER "Objects in ccache fit any folder this repository is checked out to" ${mealkit_any_folder})
if(MEALKIT_CCACHE AND NOT MSVC AND NOT EMSCRIPTEN AND NOT CMAKE_CXX_COMPILER_LAUNCHER)
    find_program(MEALKIT_CCACHE_PROGRAM ccache)
    if(MEALKIT_CCACHE_PROGRAM)
        execute_process(COMMAND "${MEALKIT_CCACHE_PROGRAM}" --version OUTPUT_VARIABLE ccache_version_text ERROR_QUIET)
        string(REGEX MATCH "version ([0-9]+\\.[0-9]+)" ccache_version_match "${ccache_version_text}")
        if(CMAKE_MATCH_1 VERSION_GREATER_EQUAL 4.8)
            set(ccache_launcher "${MEALKIT_CCACHE_PROGRAM}" "sloppiness=pch_defines,time_macros")
            if(MEALKIT_CCACHE_ANY_FOLDER)
                # The project being built: a game finds the engine's objects by the engine's full path, wherever the game itself is
                list(APPEND ccache_launcher "base_dir=${CMAKE_SOURCE_DIR}" "hash_dir=false")
                set(CMAKE_DISABLE_PRECOMPILE_HEADERS ON)
            endif()
            set(CMAKE_C_COMPILER_LAUNCHER ${ccache_launcher})
            set(CMAKE_CXX_COMPILER_LAUNCHER ${ccache_launcher})
            if(CMAKE_CXX_COMPILER_ID MATCHES "Clang") # AppleClang too
                add_compile_options("SHELL:-Xclang -fno-pch-timestamp")
            endif()
        endif()
    endif()
endif()
# MSVC through sccache on a developer PC (build.bat with MEALKIT_SCCACHE=1 in the environment, when the build tree is made): debug info goes
# into the objects (/Z7), and Jolt gives up its precompiled header so its files are cached. Game view/ and app/ files keep theirs
# (MEALKIT_GAME_PCH below) and are compiled as before: sccache passes precompiled-header compiles through. OFF: on
# GitHub's Windows machines a full rebuild took 233 s instead of 615 s with it, but everyday edits 15 to 40% longer (2027-01-01).
option(MEALKIT_SCCACHE "Compile through sccache when it is installed (MSVC)" OFF)
set(MEALKIT_SCCACHE_ACTIVE OFF)
if(MEALKIT_SCCACHE AND MSVC AND NOT CMAKE_CXX_COMPILER_LAUNCHER)
    find_program(MEALKIT_SCCACHE_PROGRAM sccache)
    if(MEALKIT_SCCACHE_PROGRAM)
        set(MEALKIT_SCCACHE_ACTIVE ON)
        set(CMAKE_MSVC_DEBUG_INFORMATION_FORMAT "$<$<CONFIG:Debug,RelWithDebInfo>:Embedded>")
    else()
        message(WARNING "MEALKIT_SCCACHE is on but sccache was not found: compiling without a cache")
    endif()
endif()
# MSVC through sccache (set by CI, CMAKE_CXX_COMPILER_LAUNCHER): it caches neither PDB debug info (/Zi) nor precompiled headers,
# so debug info goes into the objects (/Z7) and Jolt's own /Zi and PCH are turned off.
if(MSVC AND CMAKE_CXX_COMPILER_LAUNCHER MATCHES "sccache")
    set(CMAKE_MSVC_DEBUG_INFORMATION_FORMAT "$<$<CONFIG:Debug,RelWithDebInfo>:Embedded>")
    set(GENERATE_DEBUG_SYMBOLS OFF CACHE BOOL "Jolt: add /Zi" FORCE)
    set(CMAKE_DISABLE_PRECOMPILE_HEADERS ON)
endif()
if(MEALKIT_SCCACHE_ACTIVE) # after the CI block above, which would turn every precompiled header off
    set(CMAKE_C_COMPILER_LAUNCHER "${MEALKIT_SCCACHE_PROGRAM}")
    set(CMAKE_CXX_COMPILER_LAUNCHER "${MEALKIT_SCCACHE_PROGRAM}")
endif()
# Linux: link with lld (much faster than GNU ld on libmealkit.so and the editor) when it is installed. Android's NDK already uses lld.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT ANDROID AND CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
    find_program(MEALKIT_LLD_PROGRAM ld.lld)
    if(MEALKIT_LLD_PROGRAM)
        add_link_options(-fuse-ld=lld)
    endif()
endif()

if(MEALKIT_BUILD_KIND STREQUAL "Editor")
    # Dynamic CRT so the editor and game DLL share a heap with the engine (mealkit.dll). Link-time optimization is off (faster game DLL rebuilds).
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")
    # Linux/macOS: the static libraries linked into libmealkit.so/.dylib (Jolt, ImGui, mkcontract ...) must be position independent
    set(CMAKE_POSITION_INDEPENDENT_CODE ON)
else()
    # Static CRT: runs without a redistributable, and every PC runs the same CRT code, which also helps determinism.
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    # Link-time optimization: MSVC, and clang where lld links (Linux, and the Windows build cross-compiled on Linux). The clang-cl
    # build on Windows is for determinism comparison and stays without it; macOS, Android and web aren't set up.
    # MSVC compiles the whole program again in every link, so there only Export has it (tools/build.ps1): a Release build took 16 minutes
    # with it and 6 without on GitHub's Windows machines. MEALKIT_LTO=1 or 0 in the environment (when the build tree is made) decides instead:
    # CI on main tests the optimized kind that ships
    set(mealkit_lto_default ON)
    if(MSVC AND NOT CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
        set(mealkit_lto_default OFF)
    endif()
    if("$ENV{MEALKIT_LTO}" MATCHES "^[01]$")
        set(mealkit_lto_default $ENV{MEALKIT_LTO})
    endif()
    option(MEALKIT_LTO "Link-time optimization of Release builds" ${mealkit_lto_default})
    if(NOT MEALKIT_LTO)
        message(STATUS "Link-time optimization is off (MEALKIT_LTO)")
    elseif(MSVC AND NOT CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
        set(CMAKE_INTERPROCEDURAL_OPTIMIZATION_RELEASE ON)
        # Such a link compiles the program with four threads and takes gigabytes: with one per core, GitHub's machine (4 cores, 16 GB) ran out of
        # memory and needed 25 minutes for 16 links. Two at a time
        set_property(GLOBAL APPEND PROPERTY JOB_POOLS mealkit_link=2)
        set(CMAKE_JOB_POOL_LINK mealkit_link)
    elseif(CMAKE_CXX_COMPILER_ID STREQUAL "Clang" AND NOT ANDROID AND NOT EMSCRIPTEN
            AND ((CMAKE_SYSTEM_NAME STREQUAL "Linux" AND MEALKIT_LLD_PROGRAM) OR (WIN32 AND CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux")))
        set(CMAKE_INTERPROCEDURAL_OPTIMIZATION_RELEASE ON)
        if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
            # ThinLTO cache: a relink optimizes only what changed. In the build tree, so it goes when the tree is deleted; lld prunes it to the size limit
            option(MEALKIT_THINLTO_CACHE "Keep link-time optimization results in the build tree for faster relinks (Linux, lld)" ON)
            if(MEALKIT_THINLTO_CACHE)
                add_link_options("-Wl,--thinlto-cache-dir=${CMAKE_BINARY_DIR}/lto-cache" "-Wl,--thinlto-cache-policy=cache_size_bytes=2g")
            endif()
            # Each ThinLTO link uses every core, whatever the build's job count. On a PC that limits its builds (CMAKE_BUILD_PARALLEL_LEVEL
            # in the environment), keep to that limit: one link at a time, with that many threads
            if("$ENV{CMAKE_BUILD_PARALLEL_LEVEL}" MATCHES "^[1-9][0-9]*$")
                add_link_options("-Wl,--thinlto-jobs=$ENV{CMAKE_BUILD_PARALLEL_LEVEL}")
                set_property(GLOBAL APPEND PROPERTY JOB_POOLS mealkit_link=1)
                set(CMAKE_JOB_POOL_LINK mealkit_link)
            endif()
        endif()
    endif()
    if(NOT MSVC)
        # Linux/macOS shipping exe: drop unused functions and data (MSVC's /OPT:REF); the symbol table goes in Export builds
        # (after MEALKIT_DEBUG_UI is decided below). Code layout only: floating-point results don't change (-ffp-contract=off stays).
        add_compile_options($<$<COMPILE_LANGUAGE:C,CXX>:-ffunction-sections> $<$<COMPILE_LANGUAGE:C,CXX>:-fdata-sections>)
        add_link_options($<IF:$<BOOL:${APPLE}>,-Wl$<COMMA>-dead_strip,-Wl$<COMMA>--gc-sections>)
    endif()
endif()

# Graphics API backend (mkrhi in MkRender, one per build). Shipping Windows builds use DX12; Vulkan via build.bat Vulkan/VulkanEditor.
# WebGPU (Linux for now: Dawn, build.ps1 WebGPU/WebGPUEditor) is the backend the browser build will use; no shader hot reload
set(MEALKIT_RHI "DX12" CACHE STRING "RHI backend: DX12 / Vulkan / WebGPU")
set_property(CACHE MEALKIT_RHI PROPERTY STRINGS DX12 Vulkan WebGPU)
if(NOT MEALKIT_RHI MATCHES "^(DX12|Vulkan|WebGPU)$")
    message(FATAL_ERROR "MEALKIT_RHI must be DX12, Vulkan or WebGPU (got '${MEALKIT_RHI}')")
endif()
if(MEALKIT_RHI STREQUAL "WebGPU" AND NOT CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT EMSCRIPTEN AND NOT IOS)
    message(FATAL_ERROR "MEALKIT_RHI WebGPU is built on Linux (Dawn, X11), in the browser (Emscripten) and for the iOS Simulator for now")
endif()

option(MEALKIT_PROFILE "Enable Tracy profiling markers (build.bat Profile)" OFF)
# Memory checkers, for test runs (build.ps1 Sanitize; MkQA "Memory check"): a bad read, write or free stops the program with a
# report, and so does undefined behavior with clang and GCC. Never for a build that ships
option(MEALKIT_SANITIZE "Build with AddressSanitizer (and UndefinedBehaviorSanitizer with clang and GCC)" OFF)
if(MEALKIT_SANITIZE)
    if(MSVC)
        add_compile_options($<$<COMPILE_LANGUAGE:C,CXX>:/fsanitize=address> $<$<COMPILE_LANGUAGE:C,CXX>:/Zi>)
        # MSVC's runtime is a DLL beside the compiler: a copy goes beside the programs, so they start outside a developer prompt too
        get_filename_component(mealkit_compiler_dir "${CMAKE_CXX_COMPILER}" DIRECTORY)
        file(GLOB mealkit_asan_dll "${mealkit_compiler_dir}/clang_rt.asan*dynamic-x86_64.dll")
        file(COPY ${mealkit_asan_dll} DESTINATION "${CMAKE_BINARY_DIR}/bin")
    else()
        # Left out: memcpy of 0 bytes from an empty container's null pointer and unaligned stores (the script interpreter does
        # them), which run as written on every processor the engine targets
        set(mealkit_sanitize -fsanitize=address,undefined -fno-sanitize=nonnull-attribute,alignment -fno-sanitize-recover=undefined -fno-omit-frame-pointer -g)
        add_compile_options(${mealkit_sanitize})
        add_link_options(-fsanitize=address,undefined)
    endif()
endif()
# Debug UI (Dear ImGui): included in dev builds (build/<os>/Release, Debug, Profile) and the editor, excluded from shipping builds (build.bat Export → build/<os>/Export).
# When on, the engine target passes MEALKIT_DEBUG_UI=1 and the imgui.h path to the game. Game code wraps it in #if MEALKIT_DEBUG_UI.
option(MEALKIT_DEBUG_UI "Include the debug UI (Dear ImGui) (OFF for build.bat Export)" ON)
# Dev build (loads source assets and remembers the project folder) or shipping one: what was asked for (Export passes OFF), before the
# headless builds turn the debug UI off below
set(MEALKIT_DEV_BUILD ${MEALKIT_DEBUG_UI})
# Phones have no dev build: their app is a shipping one, with the debug UI added for a test (ios_simulator.ps1 -DebugUi). F1 or four fingers open it
option(MEALKIT_PHONE_DEBUG_UI "Android, iOS: the debug UI in the exported app" OFF)
if(MEALKIT_HEADLESS_ONLY OR MEALKIT_BUILD_KIND STREQUAL "Editor")
    set(MEALKIT_DEV_BUILD ON)
endif()
if(MEALKIT_HEADLESS_ONLY)
    set(MEALKIT_DEBUG_UI OFF)
elseif(ANDROID OR IOS)
    set(MEALKIT_DEBUG_UI ${MEALKIT_PHONE_DEBUG_UI})
elseif(MEALKIT_BUILD_KIND STREQUAL "Editor")
    set(MEALKIT_DEBUG_UI ON) # the editor draws with ImGui
endif()
if(NOT MSVC AND NOT MEALKIT_DEV_BUILD) # shipping game exe
    # No dev folder in the exe: the build RUNPATH (the Steam library folder) is dropped (the explicit $ORIGIN one stays) and
    # __FILE__ paths under the engine and project folders are shortened
    set(CMAKE_SKIP_BUILD_RPATH ON)
    add_compile_options("-ffile-prefix-map=${CMAKE_CURRENT_LIST_DIR}/..=." "-ffile-prefix-map=${CMAKE_SOURCE_DIR}=.")
endif()
# Symbols of game exes, so that a crash report's call stack gets function names and lines (MkQA; platform/System.h installCrashHandler).
# Debug info changes no code. MSVC: a PDB beside the exe. Elsewhere: in the dev exe itself; of a shipping one it goes into <exe>.debug
# (macOS: .dSYM) and the exe is stripped. Export keeps those of every shipped build in build/symbols/<build id> (MealKitExport.cmake).
# Off by default for the dev builds of a CI run, which nobody plays; no crash handler in headless, editor and browser builds
set(mealkit_symbols_default ON)
if(MEALKIT_DEV_BUILD AND DEFINED ENV{CI})
    set(mealkit_symbols_default OFF)
endif()
option(MEALKIT_SYMBOLS "Debug info for the call stacks of crash reports" ${mealkit_symbols_default})
if(MEALKIT_HEADLESS_ONLY OR EMSCRIPTEN OR MEALKIT_BUILD_KIND STREQUAL "Editor")
    set(MEALKIT_SYMBOLS OFF)
endif()
if(MEALKIT_SYMBOLS)
    if(MSVC)
        add_compile_options($<$<AND:$<CONFIG:Release>,$<COMPILE_LANGUAGE:C,CXX>>:/Z7>) # in the objects: works with sccache too
        # /DEBUG alone would keep unused code; the PDB is named without its folder
        add_link_options($<$<CONFIG:Release>:/DEBUG> $<$<CONFIG:Release>:/OPT:REF> $<$<CONFIG:Release>:/OPT:ICF> $<$<CONFIG:Release>:/INCREMENTAL:NO>
            $<$<CONFIG:Release>:/PDBALTPATH:%_PDB%>)
    else()
        add_compile_options($<$<AND:$<CONFIG:Release>,$<COMPILE_LANGUAGE:C,CXX>>:-g1>) # functions and lines only
    endif()
endif()
if(NOT MSVC AND NOT APPLE AND NOT EMSCRIPTEN)
    add_link_options(-Wl,--build-id=sha1) # not every clang asks for one
endif()
if(NOT MSVC AND NOT MEALKIT_DEV_BUILD AND NOT MEALKIT_SYMBOLS AND NOT EMSCRIPTEN) # emcc reads -s as a setting; a release wasm has no names section anyway
    add_link_options(-s) # shipping exe (build.ps1 Export): no symbol table (with MEALKIT_SYMBOLS it is stripped after linking)
endif()
# Live connection (mealkit/live/Server.h, the contract between tools): dev build game exes open a 127.0.0.1 server. Excluded from shipping builds (Export).
# The editor opens it regardless of this value. When on, the engine target passes MEALKIT_LIVE=1
option(MEALKIT_LIVE "Include the live connection server (OFF for build.bat Export)" ON)
if(MEALKIT_HEADLESS_ONLY OR EMSCRIPTEN OR ANDROID OR APPLE)
    set(MEALKIT_LIVE OFF)
endif()

# Engine modules a project uses (docs/ENGINE_MODULES.md "Module selection"). Like source modules: the folders in <project>/modules/ whose
# module.txt says "type engine" (tools\module.ps1 add/update/remove), built from there. A project with none has only the kernel; the engine's
# own samples (samples/<name>) use every engine module of the engine folder. Presets (standard, solo) are only for the engine's own checks: mealkit_add_game(PRESET/WITHOUT) and
# MEALKIT_EXTRA_PRESETS. Every distinct selection gets a key; the engine's full set is "" (the plain mealkit_core/mealkit libraries).
set(MEALKIT_PRESETS standard solo)
set(MEALKIT_PRESET_solo_WITHOUT net online)

# Reads one module.txt into mk_<prefix>_{name,version,type,kind,requires,optional} (requires/optional as name;min;name;min ...)
macro(mealkit_read_manifest manifest prefix)
    file(STRINGS "${manifest}" mk_lines ENCODING UTF-8)
    set(${prefix}_name "")
    set(${prefix}_version "")
    set(${prefix}_type "")
    set(${prefix}_kind "")
    set(${prefix}_requires "")
    set(${prefix}_optional "")
    foreach(mk_line ${mk_lines})
        if(mk_line MATCHES "^name (.+)$")
            set(${prefix}_name ${CMAKE_MATCH_1})
        elseif(mk_line MATCHES "^version (.+)$")
            set(${prefix}_version ${CMAKE_MATCH_1})
        elseif(mk_line MATCHES "^type (.+)$")
            set(${prefix}_type ${CMAKE_MATCH_1})
        elseif(mk_line MATCHES "^kind (.+)$")
            set(${prefix}_kind ${CMAKE_MATCH_1})
        elseif(mk_line MATCHES "^(requires|optional)[ \t]+(.+)$")
            set(mk_key ${CMAKE_MATCH_1})
            string(REGEX REPLACE "[ \t]+" ";" mk_words "${CMAKE_MATCH_2}")
            list(APPEND ${prefix}_${mk_key} ${mk_words})
        endif()
    endforeach()
endmacro()

# Every vendored engine module once: MEALKIT_ENGINE_MODULE_NAMES, MEALKIT_EM_<name>_{DIR,VERSION,KIND,REQUIRES,OPTIONAL}
set(MEALKIT_ENGINE_MODULE_NAMES "")
file(GLOB mealkit_vendored_manifests "${MEALKIT_ENGINE_DIR}/modules/*/module.txt" "${MEALKIT_ENGINE_DIR}/editor/module.txt")
foreach(manifest ${mealkit_vendored_manifests})
    mealkit_read_manifest("${manifest}" mk_m)
    if(NOT mk_m_type STREQUAL "engine")
        continue()
    endif()
    get_filename_component(mk_dir "${manifest}" DIRECTORY)
    list(APPEND MEALKIT_ENGINE_MODULE_NAMES ${mk_m_name})
    set(MEALKIT_EM_${mk_m_name}_DIR "${mk_dir}")
    set(MEALKIT_EM_${mk_m_name}_VERSION ${mk_m_version})
    set(MEALKIT_EM_${mk_m_name}_KIND ${mk_m_kind})
    set(MEALKIT_EM_${mk_m_name}_REQUIRES ${mk_m_requires})
    set(MEALKIT_EM_${mk_m_name}_OPTIONAL ${mk_m_optional})
endforeach()
list(SORT MEALKIT_ENGINE_MODULE_NAMES)

# Names with their backends: "online" -> online, online-eos, online-steam
function(mealkit_with_backends names out)
    set(result "")
    foreach(n ${names})
        foreach(m ${MEALKIT_ENGINE_MODULE_NAMES})
            if(m STREQUAL n OR m MATCHES "^${n}-")
                list(APPEND result ${m})
            endif()
        endforeach()
    endforeach()
    list(REMOVE_DUPLICATES result)
    set(${out} ${result} PARENT_SCOPE)
endfunction()

# Resolves a project's selection. out_key: "" for the engine's full set, else a short key; the selection is kept in global properties
# MEALKIT_SEL_<key or std>_{ENABLED,WITHOUT,OVERRIDES,DESCRIBE} (OVERRIDES: name=folder pairs) for the engine and the sim version.
# preset_override and the extra arguments (modules to take out) are the engine's checks (sandbox_solo, sandbox_noaudio)
function(mealkit_project_engine project_file preset_override out_key)
    set(extra_without "${ARGN}")
    set(preset standard)
    if(preset_override)
        set(preset ${preset_override})
    endif()
    if(NOT preset IN_LIST MEALKIT_PRESETS)
        message(FATAL_ERROR "preset '${preset}' is not one of ${MEALKIT_PRESETS}")
    endif()
    set(project_root "")
    if(project_file)
        get_filename_component(project_root "${project_file}" DIRECTORY)
    endif()
    # Lines of the earlier way of choosing (enginePreset standard alone means what a project without them gets, so it's only reported)
    if(EXISTS "${project_file}")
        file(STRINGS "${project_file}" old_lines REGEX "^[ \t]*engine(Preset|Modules|Without|ModuleVersion)[ \t]" ENCODING UTF-8)
        foreach(line IN LISTS old_lines)
            string(STRIP "${line}" line)
            if(NOT line MATCHES "^enginePreset[ \t]+standard$")
                message(FATAL_ERROR "${project_file}: '${line}': engine modules are chosen like source modules now, in the project's modules/ folder (docs/ENGINE_MODULES.md \"Module selection\"). Run: powershell -ExecutionPolicy Bypass -File \"${MEALKIT_ENGINE_DIR}/tools/upgrade_project.ps1\" -Project \"${project_root}\"")
            endif()
        endforeach()
    endif()

    # The project's engine modules: modules/<name>/module.txt with "type engine"
    set(local_names "")
    set(overrides "")
    if(project_root)
        file(GLOB local_manifests CONFIGURE_DEPENDS "${project_root}/modules/*/module.txt")
        foreach(manifest ${local_manifests})
            mealkit_read_manifest("${manifest}" mk_l)
            if(NOT mk_l_type STREQUAL "engine")
                continue()
            endif()
            get_filename_component(dir "${manifest}" DIRECTORY)
            get_filename_component(folder "${dir}" NAME)
            if(NOT mk_l_name STREQUAL folder)
                message(FATAL_ERROR "${manifest}: 'name ${mk_l_name}' must match the folder name '${folder}'")
            endif()
            if(NOT folder IN_LIST MEALKIT_ENGINE_MODULE_NAMES OR folder STREQUAL "editor")
                message(FATAL_ERROR "${manifest}: '${folder}' is not an engine module this engine has (${MEALKIT_ENGINE_MODULE_NAMES})")
            endif()
            list(APPEND local_names ${folder})
            list(APPEND overrides "${folder}=${dir}")
        endforeach()
    endif()

    # A game project builds with exactly the engine modules in its modules/ (none there = only the kernel). The full set is for the engine's own
    # samples (samples/<name>, their checks take some out with PRESET/WITHOUT) and the editor's mealkit.dll (no project file)
    set(from_project OFF)
    if(project_root)
        file(TO_CMAKE_PATH "${project_root}" root_cmake)
        string(FIND "${root_cmake}/" "${MEALKIT_ENGINE_DIR}/samples/" in_samples)
        if(NOT in_samples EQUAL 0)
            set(from_project ON)
        endif()
    endif()
    if(from_project)
        set(enabled ${local_names})
    else()
        set(enabled ${MEALKIT_ENGINE_MODULE_NAMES})
    endif()
    set(removed ${MEALKIT_PRESET_${preset}_WITHOUT} ${extra_without})
    mealkit_with_backends("${removed}" removed_all)
    if(removed_all)
        list(REMOVE_ITEM enabled ${removed_all})
    endif()
    list(REMOVE_DUPLICATES enabled)
    list(REMOVE_ITEM enabled editor) # the editor app is only in mealkit.dll (Editor builds), never in a game's selection
    # Modules that need a left-out module go with it (online without net), except game: that's an error below with both names
    set(changed ON)
    while(changed)
        set(changed OFF)
        foreach(m ${enabled})
            if(m STREQUAL "game")
                continue()
            endif()
            foreach(r ${MEALKIT_EM_${m}_REQUIRES})
                if(r IN_LIST MEALKIT_ENGINE_MODULE_NAMES AND NOT r IN_LIST enabled AND NOT r STREQUAL "editor")
                    list(REMOVE_ITEM enabled ${m})
                    set(left_with_${m} " (left out with ${r}, which it requires)")
                    message(STATUS "${project_file}: engine module ${m} is left out with ${r}, which it requires")
                    set(changed ON)
                    break()
                endif()
            endforeach()
        endforeach()
    endwhile()
    list(SORT enabled)

    # Versions: the project's copies replace the vendored ones; read their manifests
    foreach(m ${enabled})
        set(version_${m} ${MEALKIT_EM_${m}_VERSION})
        set(requires_${m} ${MEALKIT_EM_${m}_REQUIRES})
    endforeach()
    foreach(o ${overrides})
        string(REPLACE "=" ";" parts "${o}")
        list(GET parts 0 n)
        list(GET parts 1 dir)
        mealkit_read_manifest("${dir}/module.txt" mk_o)
        set(version_${n} ${mk_o_version})
        set(requires_${n} ${mk_o_requires})
    endforeach()

    # Every chosen module's hard requirements are chosen too, at a new enough version
    foreach(m ${enabled})
        set(reqs ${requires_${m}})
        list(LENGTH reqs count)
        set(i 0)
        while(i LESS count)
            list(GET reqs ${i} r)
            math(EXPR j "${i} + 1")
            list(GET reqs ${j} min)
            math(EXPR i "${i} + 2")
            if(r STREQUAL "core" OR r STREQUAL "platform" OR r STREQUAL "jobs")
                continue()
            endif()
            if(NOT r IN_LIST enabled AND from_project)
                message(FATAL_ERROR "${project_file}: engine module ${m} requires ${r}${left_with_${r}}, which isn't in this project's modules/. Add it: powershell -ExecutionPolicy Bypass -File \"${MEALKIT_ENGINE_DIR}/tools/module.ps1\" add ${r} -Project \"${project_root}\"")
            elseif(NOT r IN_LIST enabled)
                message(FATAL_ERROR "engine module ${m} requires ${r}${left_with_${r}}, which preset ${preset} without '${extra_without}' leaves out")
            endif()
            if(version_${r} VERSION_LESS min)
                message(FATAL_ERROR "${project_file}: engine module ${m} ${version_${m}} requires ${r} ${min} or newer, this build has ${r} ${version_${r}} (tools\\module.ps1 update ${r})")
            endif()
        endwhile()
    endforeach()

    set(without ${MEALKIT_ENGINE_MODULE_NAMES})
    if(enabled)
        list(REMOVE_ITEM without ${enabled})
    endif()
    list(REMOVE_ITEM without editor)
    set(kept_overrides "")
    foreach(o ${overrides})
        string(REGEX REPLACE "=.*$" "" n "${o}")
        if(n IN_LIST enabled)
            list(APPEND kept_overrides "${o}")
        endif()
    endforeach()
    if(NOT without AND NOT kept_overrides)
        set(key "")
        set(slot std)
    else()
        string(MD5 hash "without:${without}|copies:${kept_overrides}")
        string(SUBSTRING "${hash}" 0 8 key)
        set(slot ${key})
    endif()
    set_property(GLOBAL PROPERTY MEALKIT_SEL_${slot}_ENABLED "${enabled}")
    set_property(GLOBAL PROPERTY MEALKIT_SEL_${slot}_WITHOUT "${without}")
    set_property(GLOBAL PROPERTY MEALKIT_SEL_${slot}_OVERRIDES "${kept_overrides}")
    if(from_project)
        if(NOT enabled)
            set(enabled_text "none, only the kernel")
        else()
            set(enabled_text "${enabled}")
        endif()
        set_property(GLOBAL PROPERTY MEALKIT_SEL_${slot}_DESCRIBE "the project's modules/: ${enabled_text}")
    else()
        set_property(GLOBAL PROPERTY MEALKIT_SEL_${slot}_DESCRIBE "the engine's modules without: ${without}")
    endif()
    set(${out_key} "${key}" PARENT_SCOPE)
endfunction()

# Selections the engine builds: those of the projects in this build (engine repo: samples/*, plus MEALKIT_EXTRA_PRESETS for CI)
set(MEALKIT_EXTRA_PRESETS "" CACHE STRING "Extra engine presets to build (solo); samples built with them get a _<preset> suffix")
set(MEALKIT_VARIANTS_USED "")
if(MEALKIT_IS_ENGINE)
    file(GLOB mealkit_project_files "${MEALKIT_ENGINE_DIR}/samples/*/mealkit.project")
else()
    set(mealkit_project_files "${CMAKE_SOURCE_DIR}/mealkit.project")
endif()
# Every engine module some project in this build selects: online backends (engine/CMakeLists.txt) are built only when one selects them
set(MEALKIT_SELECTED_MODULES "")
foreach(f ${mealkit_project_files})
    mealkit_project_engine("${f}" "" used)
    if(used)
        list(APPEND MEALKIT_VARIANTS_USED ${used})
        get_property(selected GLOBAL PROPERTY MEALKIT_SEL_${used}_ENABLED)
    else()
        get_property(selected GLOBAL PROPERTY MEALKIT_SEL_std_ENABLED)
    endif()
    list(APPEND MEALKIT_SELECTED_MODULES ${selected})
endforeach()
# An extra is "<preset>" or "<preset>/<module>/<module>..." (that preset without those modules), for every project of the build
foreach(extra ${MEALKIT_EXTRA_PRESETS})
    string(REPLACE "/" ";" extra_parts "${extra}")
    list(POP_FRONT extra_parts extra_preset)
    foreach(f "" ${mealkit_project_files})
        mealkit_project_engine("${f}" "${extra_preset}" used ${extra_parts})
        if(used)
            list(APPEND MEALKIT_VARIANTS_USED ${used})
        endif()
    endforeach()
endforeach()
list(REMOVE_DUPLICATES MEALKIT_VARIANTS_USED)
list(REMOVE_DUPLICATES MEALKIT_SELECTED_MODULES)

# mealkit_rules (engine/CMakeLists.txt "Rules module"). Also made in a project's editor build, which takes the rest of the engine as built
function(mealkit_add_rules_library)
    if(TARGET mealkit_rules OR NOT EXISTS "${MEALKIT_ENGINE_DIR}/modules/rules/module.txt")
        return()
    endif()
    add_subdirectory("${MEALKIT_ENGINE_DIR}/third_party/luau" "${CMAKE_BINARY_DIR}/engine/luau" EXCLUDE_FROM_ALL)
    add_library(mealkit_rules INTERFACE)
    target_link_libraries(mealkit_rules INTERFACE mealkit_luau)
    target_sources(mealkit_rules INTERFACE "${MEALKIT_ENGINE_DIR}/modules/rules/src/mealkit/rules/Rules.cpp")
endfunction()

if(MEALKIT_BUILD_KIND STREQUAL "Editor" AND NOT MEALKIT_IS_ENGINE)
    # ---------------------------------------------------------------- Editor build of a game project: imports the engine
    # The Vulkan editor (build.bat VulkanEditor) uses the engine's build/windows/VulkanEditor. Linux has only Vulkan, in build/linux/Editor
    if(MEALKIT_RHI STREQUAL "Vulkan" AND WIN32)
        set(mealkit_editor_build VulkanEditor)
    elseif(MEALKIT_RHI STREQUAL "WebGPU")
        set(mealkit_editor_build WebGPUEditor) # build.ps1 WebGPUEditor
    else()
        set(mealkit_editor_build Editor)
    endif()
    # An engine built or installed before build/<os>/ has its editor build in build/<Config>
    set(mealkit_editor_sdk "${MEALKIT_ENGINE_DIR}/build/${MEALKIT_BUILD_OS}/${mealkit_editor_build}")
    if(NOT EXISTS "${mealkit_editor_sdk}/MealKitTargets.cmake" AND EXISTS "${MEALKIT_ENGINE_DIR}/build/${mealkit_editor_build}/MealKitTargets.cmake")
        set(mealkit_editor_sdk "${MEALKIT_ENGINE_DIR}/build/${mealkit_editor_build}")
    endif()
    set(MEALKIT_EDITOR_SDK "${mealkit_editor_sdk}" CACHE PATH "Engine editor build folder (mealkit.dll, MkEditor.exe)")
    if(NOT EXISTS "${MEALKIT_EDITOR_SDK}/MealKitTargets.cmake")
        message(FATAL_ERROR "Engine editor build not found in ${MEALKIT_EDITOR_SDK}. Run ${MEALKIT_ENGINE_DIR}\\build.bat ${mealkit_editor_build} first.")
    endif()
    if(NOT WIN32)
        find_package(Threads REQUIRED) # the exported mealkit target's link interface names Threads::Threads
    endif()
    include("${MEALKIT_EDITOR_SDK}/MealKitTargets.cmake")
    mealkit_add_rules_library()
    set(MEALKIT_STEAM_DLL "")
    set(MEALKIT_EOS_DLL "")
endif()

# Built libraries of an installed engine, for a game's Release and Export builds (cmake/MealKitLibs.cmake says when they fit)
include("${CMAKE_CURRENT_LIST_DIR}/MealKitLibs.cmake")
set(MEALKIT_LIBS_USED OFF)
if(MEALKIT_BUILD_KIND STREQUAL "Game" AND NOT MEALKIT_IS_ENGINE)
    mealkit_use_libs(MEALKIT_LIBS_USED)
endif()

if(MEALKIT_BUILD_KIND STREQUAL "Game" AND NOT MEALKIT_LIBS_USED OR MEALKIT_IS_ENGINE)
    # ---------------------------------------------------------------- Build the engine from source

    # Jolt Physics: deterministic build. Uses up to SSE4.2 only so it runs on office CPUs too (including Pentium/Celeron).
    # The same executable runs the same instructions on any CPU, so determinism holds.
    foreach(jolt_off
            TARGET_UNIT_TESTS TARGET_HELLO_WORLD TARGET_PERFORMANCE_TEST TARGET_SAMPLES TARGET_VIEWER
            ENABLE_INSTALL ENABLE_ALL_WARNINGS OVERRIDE_CXX_FLAGS GENERATE_DEBUG_SYMBOLS
            USE_AVX USE_AVX2 USE_AVX512 USE_LZCNT USE_TZCNT USE_F16C USE_FMADD
            DEBUG_RENDERER_IN_DEBUG_AND_RELEASE PROFILER_IN_DEBUG_AND_RELEASE ENABLE_OBJECT_STREAM
            FLOATING_POINT_EXCEPTIONS_ENABLED JPH_USE_DX12 JPH_USE_VK JPH_USE_MTL JPH_USE_CPU_COMPUTE)
        set(${jolt_off} OFF CACHE BOOL "" FORCE)
    endforeach()
    set(CROSS_PLATFORM_DETERMINISTIC ON CACHE BOOL "" FORCE)
    # Jolt's LTO follows the engine's. Clang's LTO libraries are LLVM bitcode that GNU ld can't read.
    if(NOT MSVC)
        if(CMAKE_INTERPROCEDURAL_OPTIMIZATION_RELEASE)
            set(INTERPROCEDURAL_OPTIMIZATION ON CACHE BOOL "" FORCE)
        else()
            set(INTERPROCEDURAL_OPTIMIZATION OFF CACHE BOOL "" FORCE)
        endif()
    endif()
    set(USE_SSE4_1 ON CACHE BOOL "" FORCE)
    set(USE_SSE4_2 ON CACHE BOOL "" FORCE)
    # Jolt forces a static CRT by default. In the editor build, match mealkit.dll's dynamic CRT.
    if(MEALKIT_BUILD_KIND STREQUAL "Editor")
        set(USE_STATIC_MSVC_RUNTIME_LIBRARY OFF CACHE BOOL "" FORCE)
    else()
        set(USE_STATIC_MSVC_RUNTIME_LIBRARY ON CACHE BOOL "" FORCE)
    endif()
    add_subdirectory(${MEALKIT_ENGINE_DIR}/third_party/JoltPhysics/Build ${CMAKE_BINARY_DIR}/third_party/jolt EXCLUDE_FROM_ALL)
    if(MEALKIT_SCCACHE_ACTIVE)
        set_target_properties(Jolt PROPERTIES DISABLE_PRECOMPILE_HEADERS ON)
    endif()
    # Jolt's Windows branch doesn't pass -ffp-contract=off to clang-cl (MSVC gets it via /fp:precise).
    if(MSVC AND CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
        target_compile_options(Jolt PRIVATE /clang:-ffp-contract=off)
    endif()

    # Tracy: marker headers are always used; the client is linked only in profile builds.
    if(MEALKIT_PROFILE)
        add_library(mealkit_tracy STATIC ${MEALKIT_ENGINE_DIR}/third_party/tracy/public/TracyClient.cpp)
        # Collect only when a profiler is attached, and accept connections only on 127.0.0.1 (avoids the firewall prompt)
        target_compile_definitions(mealkit_tracy PUBLIC TRACY_ENABLE TRACY_ON_DEMAND TRACY_ONLY_LOCALHOST)
        if(WIN32)
            target_compile_options(mealkit_tracy PRIVATE /W0)
            target_link_libraries(mealkit_tracy PUBLIC ws2_32 dbghelp)
        endif()
    else()
        add_library(mealkit_tracy INTERFACE)
    endif()
    target_include_directories(mealkit_tracy SYSTEM INTERFACE ${MEALKIT_ENGINE_DIR}/third_party/tracy/public)

    add_subdirectory(${MEALKIT_ENGINE_DIR}/engine ${CMAKE_BINARY_DIR}/engine)

    # build.ps1 LibsRelease, LibsExport, LibsHeadless: everything a game takes from the engine, for the engine package
    if(MEALKIT_LIBS)
        mealkit_export_libs(mealkit_core mealkit mealkit_tracy mealkit_voice mealkit_script mealkit_rules mealkit_hrtf mealkit_audio_opus
            mealkit_simcheck mealkit_layoutcheck mealkit_stringcheck mealkit_soundnames mealkit_imagecompare mealkit_verify_server)
    endif()
endif()

# ---------------------------------------------------------------- Game

# mealkit_add_game(<name>
#     [SOURCE_DIR <folder>]           game code folder (default source). Uses all .h/.cpp under its sim/ view/ app/.
#                                     Adding files needs no CMakeLists.txt edits (CONFIGURE_DEPENDS GLOB). This is also the include base folder.
#     [GAME_MAIN <main.cpp>]          shipping game executable <name>.exe (Game build). Default <SOURCE_DIR>/app/main.cpp
#     [MODULE <GameModule.cpp>]       file with MEALKIT_GAME_MODULE → <name>_game.dll (Editor build). Default <SOURCE_DIR>/app/GameModule.cpp
#     [HEADLESS <Headless.cpp>]       file with MEALKIT_HEADLESS_GAME → <name>_headless executable (Game build, sim/ + this file only, no window/renderer).
#                                     Default <SOURCE_DIR>/app/Headless.cpp. If missing, no headless target is made (required on Linux/macOS)
#     [SOURCES <game code...>]        old style: list files directly (if given, used instead of GLOB)
#     [STRINGS <pattern...>]          more game text files to check against the fonts (from the project folder, e.g. content/Mods/*/strings/*.txt)
#     [STEAM_APP_ID <id>])            default 480 (Valve test app Spacewar)
#
# Files with a sim/ folder in their path are checked for determinism rules by SimCheck (engine/tools/SimCheck.cpp) before the build; violations fail the build.
# Project third_party/<lib>/ (folders with mealkit.txt): if it has a CMakeLists.txt, add_subdirectory then link mealkit.txt's cmakeTarget;
# otherwise header-only: the include folder (mealkit.txt's include, default that folder) is attached only to the game exe/DLL. Not usable in sim/ (SimCheck SIM011).
# The project folder is where the top-level CMakeLists.txt is. assets/ under it is used, and shipping builds go to export/<os>/<name>/.
# game_export target: gathers game executable + assets + Steam DLL + license notices into export/<os>/<name>/ (build.bat Export).
# Precompiled header for game targets (Game exe and Editor DLL): cmake/MealKitGamePch.h holds the standard and engine headers most view/ and app/
# files include. sim/ files and the headless file are left out: they also build in <game>_headless against the kernel only, and a force-included
# header there would hide a missing include until that build. OFF (-DMEALKIT_GAME_PCH=OFF) restores plain compiles, for measuring or a compiler problem.
option(MEALKIT_GAME_PCH "Precompiled header for game view/ and app/ files" ON)
function(mealkit_game_pch target)
    if(NOT MEALKIT_GAME_PCH)
        return()
    endif()
    target_precompile_headers(${target} PRIVATE "${MEALKIT_ENGINE_DIR}/cmake/MealKitGamePch.h")
    set_source_files_properties(${ARGN} PROPERTIES SKIP_PRECOMPILE_HEADERS ON)
endfunction()

function(mealkit_add_game name)
    cmake_parse_arguments(PARSE_ARGV 1 ARG "" "SOURCE_DIR;GAME_MAIN;MODULE;HEADLESS;STEAM_APP_ID;PRESET" "SOURCES;WITHOUT;STRINGS")
    if(NOT ARG_SOURCE_DIR)
        set(ARG_SOURCE_DIR source)
    endif()
    get_filename_component(source_dir "${ARG_SOURCE_DIR}" ABSOLUTE BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
    if(NOT ARG_GAME_MAIN)
        set(ARG_GAME_MAIN "${source_dir}/app/main.cpp")
    endif()
    if(NOT ARG_MODULE)
        set(ARG_MODULE "${source_dir}/app/GameModule.cpp")
    endif()
    if(NOT ARG_HEADLESS)
        set(ARG_HEADLESS "${source_dir}/app/Headless.cpp")
    endif()
    get_filename_component(ARG_HEADLESS "${ARG_HEADLESS}" ABSOLUTE BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
    get_filename_component(ARG_GAME_MAIN "${ARG_GAME_MAIN}" ABSOLUTE BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
    get_filename_component(ARG_MODULE "${ARG_MODULE}" ABSOLUTE BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
    if(NOT ARG_STEAM_APP_ID)
        set(ARG_STEAM_APP_ID 480)
    endif()
    # Project folder = the folder whose CMakeLists.txt calls this (a game project's root, or samples/<name> in the engine repo)
    set(project_dir ${CMAKE_CURRENT_SOURCE_DIR})
    # Engine modules this game is built with (its modules/<name>/ with "type engine"; the engine's samples every engine module; PRESET/WITHOUT take some out,
    # for the samples' checks). The editor's mealkit.dll has every module at the engine's version
    mealkit_project_engine("${project_dir}/mealkit.project" "${ARG_PRESET}" engine_key ${ARG_WITHOUT})
    set(project_slot std) # the project's own selection (the editor build below switches to mealkit.dll's)
    if(engine_key)
        set(project_slot ${engine_key})
    endif()
    set(engine_suffix "")
    set(engine_slot std)
    if(engine_key AND NOT MEALKIT_BUILD_KIND STREQUAL "Editor")
        set(engine_suffix _${engine_key})
        set(engine_slot ${engine_key})
    elseif(engine_key)
        get_property(engine_describe GLOBAL PROPERTY MEALKIT_SEL_${engine_key}_DESCRIBE)
        message(STATUS "${name}: the editor uses every engine module at the engine's version; this project's selection (${engine_describe}) applies to its shipping and headless builds")
        mealkit_project_engine("" "standard" engine_key) # editor: the sim version of what mealkit.dll has
    endif()

    # Game libraries (docs/CODING_MODEL.md "Placing external libraries"). The engine repo's third_party/ holds engine libraries, so it isn't scanned here.
    set(game_libs "")
    set(game_lib_includes "")
    get_filename_component(project_dir_abs "${project_dir}" ABSOLUTE)
    if(NOT project_dir_abs STREQUAL MEALKIT_ENGINE_DIR)
        file(GLOB lib_metas CONFIGURE_DEPENDS "${project_dir}/third_party/*/mealkit.txt")
        foreach(meta IN LISTS lib_metas)
            get_filename_component(lib_dir "${meta}" DIRECTORY)
            get_filename_component(lib_name "${lib_dir}" NAME)
            file(STRINGS "${meta}" lib_lines ENCODING UTF-8)
            set(lib_target "")
            set(lib_include "")
            foreach(line IN LISTS lib_lines)
                if(line MATCHES "^[ \t]*cmakeTarget[ \t]+(.+)$")
                    string(STRIP "${CMAKE_MATCH_1}" lib_target)
                elseif(line MATCHES "^[ \t]*include[ \t]+(.+)$")
                    string(STRIP "${CMAKE_MATCH_1}" lib_include)
                endif()
            endforeach()
            if(EXISTS "${lib_dir}/CMakeLists.txt")
                if(NOT lib_target)
                    message(FATAL_ERROR "${meta}: the library has a CMakeLists.txt - name the target to link with 'cmakeTarget <target>'")
                endif()
                add_subdirectory("${lib_dir}" "${CMAKE_BINARY_DIR}/third_party/game_${lib_name}" EXCLUDE_FROM_ALL)
                list(APPEND game_libs ${lib_target})
            endif()
            if(lib_include)
                list(APPEND game_lib_includes "${lib_dir}/${lib_include}")
            else()
                list(APPEND game_lib_includes "${lib_dir}")
            endif()
        endforeach()
    endif()
    set(simcheck_third_party "")
    foreach(dir IN LISTS game_lib_includes)
        list(APPEND simcheck_third_party --third-party "${dir}")
    endforeach()

    if(ARG_SOURCES)
        set(game_sources "")
        foreach(f IN LISTS ARG_SOURCES)
            get_filename_component(f "${f}" ABSOLUTE BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
            list(APPEND game_sources "${f}")
        endforeach()
    else()
        file(GLOB_RECURSE game_sources CONFIGURE_DEPENDS
            "${source_dir}/sim/*.h" "${source_dir}/sim/*.cpp"
            "${source_dir}/view/*.h" "${source_dir}/view/*.cpp"
            "${source_dir}/app/*.h" "${source_dir}/app/*.cpp")
        if(NOT game_sources)
            message(FATAL_ERROR "mealkit_add_game(${name}): no game code in ${source_dir}/sim, view, app")
        endif()
    endif()
    list(REMOVE_ITEM game_sources "${ARG_GAME_MAIN}" "${ARG_MODULE}")

    # Game code including an engine module the project doesn't have (outside #if MEALKIT_HAS_<NAME>) stops here with the module and the lines,
    # instead of compiling and failing to link. Checked in Editor builds too, although mealkit.dll has every module: the shipping build would fail
    get_property(project_enabled GLOBAL PROPERTY MEALKIT_SEL_${project_slot}_ENABLED)
    set(missing_uses "")
    set(missing_names "")
    foreach(f IN LISTS game_sources ARG_GAME_MAIN ARG_MODULE)
        if(NOT EXISTS "${f}")
            continue()
        endif()
        file(STRINGS "${f}" include_lines REGEX "^[ \t]*#[ \t]*include[ \t]*[\"<]mealkit/[a-z0-9_-]+/" ENCODING UTF-8)
        if(NOT include_lines)
            continue()
        endif()
        file(READ "${f}" file_text)
        file(RELATIVE_PATH rel "${project_dir}" "${f}")
        foreach(line IN LISTS include_lines)
            string(REGEX MATCH "mealkit/([a-z0-9_-]+)/" _ "${line}")
            set(m ${CMAKE_MATCH_1})
            if(NOT m IN_LIST MEALKIT_ENGINE_MODULE_NAMES OR m IN_LIST project_enabled OR m STREQUAL "editor")
                continue()
            endif()
            string(TOUPPER "MEALKIT_HAS_${m}" guard)
            string(REPLACE "-" "_" guard "${guard}")
            string(FIND "${file_text}" "${guard}" guarded)
            if(NOT guarded EQUAL -1)
                continue()
            endif()
            string(STRIP "${line}" line)
            list(APPEND missing_uses "  ${rel}: ${line}")
            list(APPEND missing_names ${m})
        endforeach()
    endforeach()
    if(missing_names)
        list(REMOVE_DUPLICATES missing_names)
        list(SORT missing_names)
        list(JOIN missing_uses "\n" uses_text)
        list(JOIN missing_names " " names_text)
        get_property(sel_describe GLOBAL PROPERTY MEALKIT_SEL_${project_slot}_DESCRIBE)
        message(FATAL_ERROR "${name}: game code uses engine modules this project doesn't have (${names_text}). The project has ${sel_describe}.\n"
            "${uses_text}\n"
            "Add them (tools/module.ps1 add <name> -WithRequires -Project \"${project_dir}\", or add -Preset standard), "
            "or delete those includes / keep that code inside #if MEALKIT_HAS_<NAME>.")
    endif()
    foreach(f "${ARG_GAME_MAIN}" "${ARG_MODULE}")
        if(NOT EXISTS "${f}")
            message(FATAL_ERROR "mealkit_add_game(${name}): ${f} not found")
        endif()
    endforeach()

    # sim/ determinism check: leaves a stamp when it passes, reruns only when sim/ files change
    set(sim_sources "")
    foreach(f IN LISTS game_sources)
        file(RELATIVE_PATH rel "${source_dir}" "${f}")
        if(rel MATCHES "(^|/)sim/")
            list(APPEND sim_sources "${f}")
        endif()
    endforeach()

    # Source modules (docs/MODULES.md): for each folder with modules/<name>/module.txt (not "type engine": those are engine modules, above), gather sim/, view/ and app/ like game code, and editor/ for the editor only.
    # The installed list is the folder itself. Include path is modules/ → #include "cooldown/sim/Cooldown.h".
    # Module sim/ goes through SimCheck (--modules: SIM013 if it includes game source/, SIM014 for modules not in requires) and into the simulation version.
    set(modules_dir "${project_dir}/modules")
    # The game's own editor windows: source/editor/
    file(GLOB_RECURSE editor_sources CONFIGURE_DEPENDS "${source_dir}/editor/*.h" "${source_dir}/editor/*.cpp")
    set(module_includes "")
    set(simcheck_modules "")
    file(GLOB module_metas CONFIGURE_DEPENDS "${modules_dir}/*/module.txt")
    set(module_names "")
    foreach(meta IN LISTS module_metas)
        get_filename_component(module_dir "${meta}" DIRECTORY)
        get_filename_component(module_folder "${module_dir}" NAME)
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${meta}")
        file(STRINGS "${meta}" module_lines ENCODING UTF-8)
        set(m_name "")
        set(m_version "0")
        set(m_engine "")
        set(m_requires "")
        set(m_type "")
        foreach(line IN LISTS module_lines)
            if(line MATCHES "^[ \t]*type[ \t]+(.+)$")
                string(STRIP "${CMAKE_MATCH_1}" m_type)
            elseif(line MATCHES "^[ \t]*(name|version|engine|requires)([ \t]+(.*))?$")
                string(STRIP "${CMAKE_MATCH_3}" value)
                if(CMAKE_MATCH_1 STREQUAL "name")
                    set(m_name "${value}")
                elseif(CMAKE_MATCH_1 STREQUAL "version")
                    set(m_version "${value}")
                elseif(CMAKE_MATCH_1 STREQUAL "engine")
                    set(m_engine "${value}")
                else()
                    string(REGEX REPLACE "[ \t]+" ";" m_requires "${value}")
                endif()
            endif()
        endforeach()
        if(m_type STREQUAL "engine")
            continue()
        endif()
        if(NOT m_name STREQUAL module_folder)
            message(FATAL_ERROR "${meta}: 'name ${m_name}' must match the folder name '${module_folder}'")
        endif()
        if(NOT m_name MATCHES "^[a-z0-9_]+$" OR m_name MATCHES "^(sim|view|app|assets|mealkit|std)$")
            message(FATAL_ERROR "${meta}: module name '${m_name}' must be lowercase letters, digits and _ (and not sim, view, app, assets, mealkit, std)")
        endif()
        # "0.9" is every 0.9 engine, "0.9.74" is 0.9 engines from 0.9.74 on (tools/module.ps1 Test-EngineFits)
        string(REGEX MATCH "^[0-9]+\\.[0-9]+" m_engine_minor "${m_engine}")
        if(m_engine AND (NOT m_engine_minor VERSION_EQUAL MEALKIT_VERSION_MINOR OR m_engine VERSION_GREATER MEALKIT_VERSION))
            message(WARNING "Module ${m_name} ${m_version} is made for engine ${m_engine}, this engine is ${MEALKIT_VERSION}. Check its docs (modules/${m_name}/docs) when it does not build.")
        endif()
        list(APPEND module_names ${m_name})
        set(module_version_${m_name} "${m_version}")
        set(module_requires_${m_name} "${m_requires}")
    endforeach()
    # requires: "name [minVersion] ..." — a word starting with a digit is the previous module's minimum version. A name can be a source
    # module or an engine module of this build
    get_property(engine_chosen GLOBAL PROPERTY MEALKIT_SEL_${engine_slot}_ENABLED)
    foreach(m IN LISTS module_names)
        set(req "")
        foreach(word IN LISTS module_requires_${m})
            if(word MATCHES "^[0-9]")
                if(req AND DEFINED module_version_${req} AND module_version_${req} VERSION_LESS word)
                    message(FATAL_ERROR "Module ${m} needs ${req} ${word} or newer, modules/${req} is ${module_version_${req}}")
                endif()
            else()
                set(req "${word}")
                if(req IN_LIST engine_chosen OR req STREQUAL "core" OR req STREQUAL "platform" OR req STREQUAL "jobs")
                    # an engine module this build has (its version is checked with the engine modules)
                elseif(NOT req IN_LIST module_names)
                    message(FATAL_ERROR "Module ${m} needs the module '${req}': add it with tools/module.ps1 add ${req}")
                endif()
            endif()
        endforeach()
        file(GLOB_RECURSE m_sim CONFIGURE_DEPENDS "${modules_dir}/${m}/sim/*.h" "${modules_dir}/${m}/sim/*.cpp")
        file(GLOB_RECURSE m_view CONFIGURE_DEPENDS "${modules_dir}/${m}/view/*.h" "${modules_dir}/${m}/view/*.cpp")
        # app/ (since 2026-11-15): screen/session code the game calls from its own app/; view side like view/, never in headless
        file(GLOB_RECURSE m_app CONFIGURE_DEPENDS "${modules_dir}/${m}/app/*.h" "${modules_dir}/${m}/app/*.cpp")
        list(APPEND game_sources ${m_sim} ${m_view} ${m_app})
        list(APPEND sim_sources ${m_sim})
        # editor/: the module's own editor windows and demo (docs/MODULES.md "Module windows"), only in the library the editor loads
        file(GLOB_RECURSE m_editor CONFIGURE_DEPENDS "${modules_dir}/${m}/editor/*.h" "${modules_dir}/${m}/editor/*.cpp")
        list(APPEND editor_sources ${m_editor})
    endforeach()
    if(module_names)
        set(module_includes "${modules_dir}")
        set(simcheck_modules --modules "${modules_dir}")
        list(JOIN module_names ", " module_list)
        message(STATUS "${name}: modules ${module_list}")
    endif()

    if(sim_sources)
        set(sim_stamp "${CMAKE_CURRENT_BINARY_DIR}/${name}_simcheck.stamp")
        add_custom_command(OUTPUT "${sim_stamp}"
            COMMAND mealkit_simcheck "${sim_stamp}" ${simcheck_third_party} ${simcheck_modules} ${sim_sources}
            DEPENDS mealkit_simcheck ${sim_sources}
            COMMENT "SimCheck ${name}: sim/ determinism rules"
            VERBATIM)
        add_custom_target(${name}_simcheck DEPENDS "${sim_stamp}")
    endif()

    # Build info (cmake/BuildInfo.cmake, every build): game version (mealkit.project version), git commit, simulation version → mealkit_build_info.cpp (declared in mealkit_build_info.h).
    # The simulation version is a hash of sources that touch the simulation (game sim/ + headless file + engine core folders + Jolt version):
    # same source gives the same value even across executables (other OS/compiler), so this is compared on connect instead of the executable (mealkit/game/BuildInfo.h)
    set(build_info_dir "${CMAKE_CURRENT_BINARY_DIR}/${name}_build_info")
    # The values live in one generated .cpp compiled into each game target; the header only declares them, so a new commit or sim/ edit recompiles that file alone
    set(build_info_source "${build_info_dir}/mealkit_build_info.cpp")
    # Engine side: the kernel (engine/core) and every engine module whose manifest says "kind sim" (docs/ENGINE_MODULES.md)
    file(GLOB_RECURSE engine_sim_sources CONFIGURE_DEPENDS "${MEALKIT_ENGINE_DIR}/engine/core/*.h" "${MEALKIT_ENGINE_DIR}/engine/core/*.cpp")
    get_property(engine_enabled GLOBAL PROPERTY MEALKIT_SEL_${engine_slot}_ENABLED)
    get_property(engine_overrides GLOBAL PROPERTY MEALKIT_SEL_${engine_slot}_OVERRIDES)
    foreach(m ${engine_enabled})
        set(module_dir "${MEALKIT_EM_${m}_DIR}")
        foreach(o ${engine_overrides})
            if(o MATCHES "^${m}=(.+)$")
                set(module_dir "${CMAKE_MATCH_1}")
            endif()
        endforeach()
        file(STRINGS "${module_dir}/module.txt" module_kind REGEX "^kind ")
        if(module_kind STREQUAL "kind sim")
            file(GLOB_RECURSE module_sim_sources CONFIGURE_DEPENDS "${module_dir}/*.h" "${module_dir}/*.cpp")
            file(GLOB_RECURSE module_editor_sources CONFIGURE_DEPENDS "${module_dir}/editor/*.h" "${module_dir}/editor/*.cpp")
            if(module_editor_sources) # editor panels are not simulation code
                list(REMOVE_ITEM module_sim_sources ${module_editor_sources})
            endif()
            list(APPEND engine_sim_sources ${module_sim_sources})
        endif()
    endforeach()
    list(SORT engine_sim_sources)
    set(engine_game "${MEALKIT_ENGINE_DIR}/modules/game")
    foreach(o ${engine_overrides})
        if(o MATCHES "^game=(.+)$")
            set(engine_game "${CMAKE_MATCH_1}")
        endif()
    endforeach()
    foreach(f include/mealkit/game/Simulation.h include/mealkit/game/GameData.h src/mealkit/game/GameData.cpp
              include/mealkit/game/Loadout.h include/mealkit/game/InputRecord.h src/mealkit/game/InputRecord.cpp)
        if(NOT EXISTS "${engine_game}/${f}")
            message(FATAL_ERROR "simulation version source ${engine_game}/${f} moved: update cmake/MealKit.cmake")
        endif()
        list(APPEND engine_sim_sources "${engine_game}/${f}")
    endforeach()
    list(APPEND engine_sim_sources
        "${MEALKIT_ENGINE_DIR}/third_party/JoltPhysics/mealkit.txt")
    if("rules" IN_LIST engine_enabled)
        list(APPEND engine_sim_sources "${MEALKIT_ENGINE_DIR}/third_party/luau/mealkit.txt")
    endif()
    set(build_info_sources ${sim_sources})
    list(SORT build_info_sources)
    list(APPEND build_info_sources "${ARG_HEADLESS}" ${engine_sim_sources})
    string(REPLACE ";" "\n" build_info_list "${build_info_sources}")
    file(CONFIGURE OUTPUT "${build_info_dir}/sim_sources.txt" CONTENT "${build_info_list}\n" @ONLY)
    # Dev builds (and Linux/macOS headless) remember the project folder so an exe built outside it (the engine repo's samples) still finds its assets; shipping builds don't
    set(dev_project_dir "")
    if(MEALKIT_LIVE OR MEALKIT_DEV_BUILD)
        set(dev_project_dir "${project_dir_abs}")
        mealkit_device_path(dev_project_dir "${dev_project_dir}" "${name}")
    endif()
    add_custom_target(${name}_buildinfo
        COMMAND ${CMAKE_COMMAND} "-DOUT=${build_info_dir}/mealkit_build_info.h" "-DOUT_SOURCE=${build_info_source}"
            "-DLIST=${build_info_dir}/sim_sources.txt"
            "-DPROJECT_FILE=${project_dir}/mealkit.project" "-DPROJECT_DIR=${project_dir_abs}" "-DENGINE_DIR=${MEALKIT_ENGINE_DIR}"
            "-DDEV_PROJECT_DIR=${dev_project_dir}"
            -P "${MEALKIT_ENGINE_DIR}/cmake/BuildInfo.cmake"
        BYPRODUCTS "${build_info_dir}/mealkit_build_info.h" "${build_info_source}"
        COMMENT "Build info ${name}: version, commit, simulation version"
        VERBATIM)
    set_source_files_properties("${build_info_source}" PROPERTIES GENERATED TRUE SKIP_PRECOMPILE_HEADERS ON)

    # Whether every character in the string tables (assets/strings/*.txt and STRINGS) exists in the fonts in assets/fonts (windowed builds, mealkit_stringcheck)
    set(string_check "")
    if(NOT MEALKIT_HEADLESS_ONLY)
        # STRINGS: patterns from the project folder for string tables elsewhere (the mods the game brings, platform/Paths.h setAssetOverlays)
        set(string_globs "${project_dir}/assets/strings/*.txt")
        foreach(pattern ${ARG_STRINGS})
            list(APPEND string_globs "${project_dir}/${pattern}")
        endforeach()
        file(GLOB string_files CONFIGURE_DEPENDS ${string_globs})
        list(FILTER string_files EXCLUDE REGEX "/editor\\.[^/]*\\.txt$") # shown by the editor in its own font, never by the game
        file(GLOB_RECURSE font_files CONFIGURE_DEPENDS "${project_dir}/assets/fonts/*.ttf" "${project_dir}/assets/fonts/*.otf"
             "${project_dir}/assets/fonts/*.ttc")
        if(string_files)
            set(string_stamp "${CMAKE_CURRENT_BINARY_DIR}/${name}_stringcheck.stamp")
            add_custom_command(OUTPUT "${string_stamp}"
                COMMAND mealkit_stringcheck "${string_stamp}" --fonts "${project_dir}/assets/fonts" ${string_files}
                DEPENDS mealkit_stringcheck ${string_files} ${font_files}
                COMMENT "StringCheck ${name}: characters of assets/strings are in assets/fonts"
                VERBATIM)
            add_custom_target(${name}_stringcheck DEPENDS "${string_stamp}")
            set(string_check ${name}_stringcheck)
        endif()
    endif()

    # The names of assets/sounds.events as constants (engine/tools/SoundNames.cpp): #include "mealkit_sounds.h" in view/ and app/. Made by the build, so
    # it always matches the file and is never committed. sim/ can't use it (SimCheck SIM009). No sounds.events, no header
    set(sound_names "")
    set(sound_names_dir "${CMAKE_CURRENT_BINARY_DIR}/${name}_sound_names")
    if(NOT MEALKIT_HEADLESS_ONLY)
        file(GLOB sound_events CONFIGURE_DEPENDS "${project_dir}/assets/sounds.events")
        if(sound_events)
            set(sound_stamp "${CMAKE_CURRENT_BINARY_DIR}/${name}_soundnames.stamp")
            # The header itself is a byproduct: it keeps its time when its text stays, so only the stamp says the step ran
            add_custom_command(OUTPUT "${sound_stamp}"
                BYPRODUCTS "${sound_names_dir}/mealkit_sounds.h"
                COMMAND mealkit_soundnames "${sound_stamp}" "${sound_events}" "${sound_names_dir}/mealkit_sounds.h"
                DEPENDS mealkit_soundnames "${sound_events}"
                COMMENT "Sound names ${name}: assets/sounds.events"
                VERBATIM)
            add_custom_target(${name}_soundnames DEPENDS "${sound_stamp}")
            set(sound_names ${name}_soundnames)
        endif()
    endif()

    # Rules in Luau (docs/RULES.md): a project with assets/rules/main.luau gets the rules module's library, others nothing of it
    set(rules_lib "")
    file(GLOB rules_main CONFIGURE_DEPENDS "${project_dir}/assets/rules/main.luau")
    if(rules_main)
        if(NOT TARGET mealkit_rules OR NOT "rules" IN_LIST engine_enabled)
            message(FATAL_ERROR "${name}: assets/rules/main.luau needs the engine module rules (tools/module.ps1 add rules -Project <folder>)")
        endif()
        set(rules_lib mealkit_rules)
    endif()

    # Headless (docs/CODING_MODEL.md "How to run the game without a window (headless/CI)"): sim/ + Headless.cpp only, links only the engine core (mealkit_core). No window/renderer/audio.
    # CI also builds this on Linux/macOS to compare per-tick hashes. Headless.cpp also goes into the shipping exe (--headless, GameSession uses the same functions).
    if(NOT MEALKIT_BUILD_KIND STREQUAL "Editor")
        if(EXISTS "${ARG_HEADLESS}")
            add_executable(${name}_headless "${ARG_HEADLESS}" ${sim_sources} "${build_info_source}")
            # View systems (MEALKIT_SYSTEM in view/ and app/) aren't in this exe, but game.compose names them: they are known by name
            # (systems::registerElsewhere), so a wrong name is still an error
            set(view_systems "")
            foreach(f IN LISTS game_sources)
                if(f MATCHES "\\.cpp$" AND NOT f IN_LIST sim_sources)
                    file(STRINGS "${f}" system_lines REGEX "^MEALKIT_SYSTEM\\([^,]+, *\"[^\"]+\"\\)")
                    foreach(line IN LISTS system_lines)
                        string(REGEX REPLACE "^MEALKIT_SYSTEM\\([^,]+, *\"([^\"]+)\".*$" "\\1" system_name "${line}")
                        list(APPEND view_systems "${system_name}")
                        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${f}")
                    endforeach()
                endif()
            endforeach()
            if(view_systems)
                list(JOIN view_systems "," view_systems)
                set_source_files_properties("${ARG_HEADLESS}" TARGET_DIRECTORY ${name}_headless PROPERTIES COMPILE_DEFINITIONS "MEALKIT_VIEW_SYSTEMS=\"${view_systems}\"")
            endif()
            target_link_libraries(${name}_headless PRIVATE mealkit_core${engine_suffix} ${rules_lib})
            target_include_directories(${name}_headless PRIVATE ${source_dir} ${module_includes})
            target_compile_definitions(${name}_headless PRIVATE MEALKIT_GAME_NAME="${name}" MEALKIT_HEADLESS_TARGET=1)
            target_include_directories(${name}_headless PRIVATE "${build_info_dir}")
            add_dependencies(${name}_headless ${name}_buildinfo)
            if(sim_sources)
                add_dependencies(${name}_headless ${name}_simcheck)
            endif()
        elseif(MEALKIT_HEADLESS_ONLY)
            message(FATAL_ERROR "mealkit_add_game(${name}): ${ARG_HEADLESS} not found (needed for headless builds)")
        endif()
        if(MEALKIT_HEADLESS_ONLY)
            return()
        endif()
    endif()

    if(MEALKIT_BUILD_KIND STREQUAL "Editor")
        # Game code loaded by the editor. The engine comes from mealkit.dll.
        add_library(${name}_game SHARED ${ARG_MODULE} ${game_sources} ${editor_sources} "${build_info_source}")
        # <name>_game.dll/.so/.dylib next to the editor (no "lib" prefix; shared libraries go to bin/ on every OS)
        set_target_properties(${name}_game PROPERTIES PREFIX "" LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
        target_link_libraries(${name}_game PRIVATE mealkit ${game_libs} ${rules_lib})
        mealkit_game_pch(${name}_game ${sim_sources} "${ARG_HEADLESS}")
        target_include_directories(${name}_game PRIVATE ${source_dir} ${module_includes})
        target_include_directories(${name}_game SYSTEM PRIVATE ${game_lib_includes})
        target_compile_definitions(${name}_game PRIVATE MEALKIT_GAME_NAME="${name}")
        target_include_directories(${name}_game PRIVATE "${build_info_dir}")
        add_dependencies(${name}_game ${name}_buildinfo)
        if(sim_sources)
            add_dependencies(${name}_game ${name}_simcheck)
        endif()
        if(string_check)
            add_dependencies(${name}_game ${string_check})
        endif()
        if(sound_names)
            target_include_directories(${name}_game PRIVATE "${sound_names_dir}")
            add_dependencies(${name}_game ${sound_names})
        endif()
        return()
    endif()

    # Executable icon: mealkit.project's icon (icon.png if empty, relative to project folder) → multi-size .ico → icon resource 1.
    # Window uses it as the window icon. Without an image, the engine default icon (MealKit) is used.
    set(icon_image "icon.png")
    set(project_file "${project_dir}/mealkit.project")
    if(EXISTS "${project_file}")
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${project_file}")
        file(STRINGS "${project_file}" icon_lines REGEX "^[ \t]*icon([ \t=]|$)" ENCODING UTF-8)
        foreach(line IN LISTS icon_lines)
            string(REGEX REPLACE "^[ \t]*icon[ \t]*=?[ \t]*" "" line "${line}")
            string(STRIP "${line}" line)
            if(line)
                set(icon_image "${line}")
            endif()
        endforeach()
    endif()
    file(TO_CMAKE_PATH "${icon_image}" icon_image)
    get_filename_component(icon_image "${icon_image}" ABSOLUTE BASE_DIR "${project_dir}")
    # Watched with GLOB so it reconfigures if the image is added or removed later
    file(GLOB icon_found CONFIGURE_DEPENDS "${icon_image}")
    set(icon_rc "${CMAKE_CURRENT_BINARY_DIR}/${name}_icon.rc")
    if(icon_found)
        set(icon_file "${CMAKE_CURRENT_BINARY_DIR}/${name}.ico")
        add_custom_command(OUTPUT "${icon_file}"
            COMMAND powershell -NoProfile -ExecutionPolicy Bypass -File "${MEALKIT_ENGINE_DIR}/cmake/MakeIcon.ps1"
                -Image "${icon_image}" -Out "${icon_file}"
            DEPENDS "${icon_image}" "${MEALKIT_ENGINE_DIR}/cmake/MakeIcon.ps1"
            COMMENT "Game icon ${name}: ${icon_image}"
            VERBATIM)
    else()
        set(icon_file "${MEALKIT_ENGINE_DIR}/editor/res/MkEditor.ico")
    endif()
    file(CONFIGURE OUTPUT "${icon_rc}" CONTENT "#pragma code_page(65001)\n1 ICON \"${icon_file}\"\n" @ONLY)
    set_source_files_properties("${icon_rc}" PROPERTIES OBJECT_DEPENDS "${icon_file}")

    # Game exe: no editor. ImGui (debug UI) only with MEALKIT_DEBUG_UI (off and excluded for Export).
    if(ANDROID)
        # A library the NativeActivity loads (AndroidManifest.xml android.app.lib_name = the game name). The glue's entry point is
        # in the engine's static library, so the linker is told to keep it
        add_library(${name} SHARED ${ARG_GAME_MAIN} ${game_sources} "${build_info_source}")
        set_target_properties(${name} PROPERTIES LIBRARY_OUTPUT_DIRECTORY "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}")
        # Only the entry point is exported (the rest stays local, so unused code is dropped and the symbol table is small);
        # 16 KB pages for Android 15+ devices
        set(android_exports "${CMAKE_CURRENT_BINARY_DIR}/${name}_android_exports.map")
        file(CONFIGURE OUTPUT "${android_exports}" CONTENT "{ global: ANativeActivity_onCreate; Java_com_mealkit_MealKitActivity_*; local: *; };\n" @ONLY)
        target_link_options(${name} PRIVATE -u ANativeActivity_onCreate -Wl,-u,Java_com_mealkit_MealKitActivity_nativeTextAnswer -Wl,-u,Java_com_mealkit_MealKitActivity_nativeMicAnswer "-Wl,--version-script=${android_exports}" -Wl,-z,max-page-size=16384)
        set_property(TARGET ${name} APPEND PROPERTY LINK_DEPENDS "${android_exports}")
    else()
        add_executable(${name} ${ARG_GAME_MAIN} ${game_sources} "${build_info_source}")
    endif()
    if(WIN32)
        target_sources(${name} PRIVATE "${icon_rc}") # Linux: no resource section (desktop files carry icons)
    endif()
    if(icon_found AND WIN32)
        target_sources(${name} PRIVATE "${icon_file}")
    endif()
    target_link_libraries(${name} PRIVATE mealkit${engine_suffix} ${game_libs} ${rules_lib})
    mealkit_game_pch(${name} ${sim_sources} "${ARG_HEADLESS}")
    if(NOT MEALKIT_DEBUG_UI AND NOT EMSCRIPTEN AND NOT APPLE)
        # Shipping exe: a linker map beside it, for the size per library and module (tools/size_report.ps1). The exe doesn't change
        if(MSVC)
            target_link_options(${name} PRIVATE "/MAP:${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/${name}.map")
        else()
            target_link_options(${name} PRIVATE "-Wl,-Map=${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/${name}.map")
        endif()
    endif()
    if(MEALKIT_SYMBOLS AND NOT MSVC AND NOT MEALKIT_DEV_BUILD)
        # Shipping exe: the symbols go into a file of their own beside it, the exe keeps only its build id
        if(APPLE)
            add_custom_command(TARGET ${name} POST_BUILD
                COMMAND dsymutil "$<TARGET_FILE:${name}>" -o "$<TARGET_FILE:${name}>.dSYM"
                COMMAND ${CMAKE_STRIP} -x "$<TARGET_FILE:${name}>" VERBATIM)
        else()
            add_custom_command(TARGET ${name} POST_BUILD
                COMMAND ${CMAKE_OBJCOPY} --only-keep-debug "$<TARGET_FILE:${name}>" "$<TARGET_FILE:${name}>.debug"
                COMMAND ${CMAKE_STRIP} --strip-all "$<TARGET_FILE:${name}>" VERBATIM)
        endif()
    endif()
    if(EMSCRIPTEN)
        # Browser: <name>.html + .js + .wasm from the engine's page (cmake/web/shell.html, a canvas filling the window).
        # The pack is fetched by the page at start (platform/web/Web.cpp), not embedded, so it can be cached apart from the code
        set_target_properties(${name} PROPERTIES SUFFIX ".html")
        target_link_options(${name} PRIVATE "--shell-file=${MEALKIT_ENGINE_DIR}/cmake/web/shell.html" -sINITIAL_MEMORY=256MB
            -sEXIT_RUNTIME=0 -sENVIRONMENT=web)
        set_property(TARGET ${name} APPEND PROPERTY LINK_DEPENDS "${MEALKIT_ENGINE_DIR}/cmake/web/shell.html")
    endif()
    if(WIN32 AND MSVC AND NOT MEALKIT_DEBUG_UI)
        # Shipping exe (Export) is a GUI program: no console window behind it. main() stays the same; run from a command prompt, attachParentConsole attaches
        target_link_options(${name} PRIVATE /SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup)
    endif()
    target_include_directories(${name} PRIVATE ${source_dir} ${module_includes})
    target_include_directories(${name} SYSTEM PRIVATE ${game_lib_includes})
    target_compile_definitions(${name} PRIVATE MEALKIT_GAME_NAME="${name}")
    target_include_directories(${name} PRIVATE "${build_info_dir}")
    add_dependencies(${name} ${name}_buildinfo)
    if(sim_sources)
        add_dependencies(${name} ${name}_simcheck)
    endif()
    if(string_check)
        add_dependencies(${name} ${string_check})
    endif()
    if(sound_names)
        target_include_directories(${name} PRIVATE "${sound_names_dir}")
        add_dependencies(${name} ${sound_names})
    endif()
    if(MEALKIT_STEAM_DLL)
        add_custom_command(TARGET ${name} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different ${MEALKIT_STEAM_DLL} $<TARGET_FILE_DIR:${name}>)
        # For running during development. Change to your own app ID when shipping; if not 480 it isn't put in the shipping folder.
        file(WRITE ${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/steam_appid.txt "${ARG_STEAM_APP_ID}")
    endif()
    if(MEALKIT_EOS_DLL)
        add_custom_command(TARGET ${name} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different ${MEALKIT_EOS_DLL} $<TARGET_FILE_DIR:${name}>)
    endif()

    # Pre-ship checks: folder layout (mealkit_layoutcheck, engine/tools/LayoutCheck.cpp, fails on violation) → merge notices (MealKit + engine libraries in the game exe + game libraries + fonts)
    # → shipping folder (MealKitExport.cmake also checks the exe size budget)
    # Windows PowerShell where it exists, else PowerShell 7 (Linux has only "pwsh" unless an alias was installed)
    if(CMAKE_HOST_WIN32)
        set(powershell_names powershell pwsh)
    else()
        set(powershell_names pwsh)
    endif()
    # NO_CMAKE_FIND_ROOT_PATH: a host program, also when cross-compiling. Only pwsh off Windows: a Mac's "powershell" is the app that opens a Terminal
    find_program(MEALKIT_POWERSHELL NAMES ${powershell_names} NO_CMAKE_FIND_ROOT_PATH)
    if(NOT MEALKIT_POWERSHELL)
        set(mealkit_powershell powershell)
    else()
        set(mealkit_powershell "${MEALKIT_POWERSHELL}")
    endif()
    set(export_notices "${CMAKE_BINARY_DIR}/export_notices/${name}/THIRD_PARTY_NOTICES.txt")
    # Shipping folder: export/<os>/<name>, or export/<os>/<name>-<version> if mealkit.project's exportVersionFolder is on
    set(export_os ${MEALKIT_BUILD_OS})
    if(EMSCRIPTEN)
        set(export_os web)
    elseif(ANDROID)
        set(export_os android)
    elseif(IOS AND MEALKIT_IOS_SIMULATOR)
        set(export_os ios-simulator)
    elseif(IOS)
        set(export_os ios)
    elseif(WIN32)
        set(export_os windows) # also when cross-compiled from Linux, whose build trees stay in build/linux
    endif()
    set(export_dir "${project_dir}/export/${export_os}/${name}")
    if(EXISTS "${project_file}")
        file(STRINGS "${project_file}" export_lines REGEX "^[ \t]*(version|exportVersionFolder)([ \t=]|$)" ENCODING UTF-8)
        set(export_version "")
        set(export_with_version FALSE)
        foreach(line IN LISTS export_lines)
            if(line MATCHES "^[ \t]*version[ \t]*=?[ \t]*(.*)$")
                string(STRIP "${CMAKE_MATCH_1}" export_version)
            elseif(line MATCHES "^[ \t]*exportVersionFolder[ \t]*=?[ \t]*(true|1)")
                set(export_with_version TRUE)
            endif()
        endforeach()
        if(export_with_version AND export_version)
            set(export_dir "${project_dir}/export/${export_os}/${name}-${export_version}")
        endif()
    endif()
    # A build profile's "output" line (tools/build.ps1 profile:<name>) replaces the folder above, for a project built on its own
    # (the engine repo builds one export per reference sample, which would all go to the same folder)
    if(MEALKIT_EXPORT_DIR AND project_dir STREQUAL CMAKE_SOURCE_DIR)
        set(export_dir "${MEALKIT_EXPORT_DIR}")
    endif()
    # Cook step (game/Cook.h): the dev Release exe (build_project.bat Export builds it first, next to this build folder) packs the reached assets into one pack
    get_filename_component(build_root "${CMAKE_BINARY_DIR}" DIRECTORY)
    get_filename_component(export_symbols "${build_root}/../symbols" ABSOLUTE) # build/symbols: every OS and configuration in one place
    set(export_cooker "${build_root}/Release/bin/${name}${CMAKE_EXECUTABLE_SUFFIX}")
    if(EMSCRIPTEN OR ANDROID OR IOS OR (WIN32 AND CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux"))
        set(export_cooker "${build_root}/Release/bin/${name}") # the host's Release build cooks: Linux for the browser, Android and Windows, a Mac for iOS
    endif()
    set(export_pack "${build_root}/cook/${name}.pak")
    set(export_cook_args "")
    if(EMSCRIPTEN)
        # The browser downloads the pack before the game starts: a pack of its own, cooked smaller (game/Cook.h --cook-web)
        set(export_pack "${build_root}/cook-web/${name}.pak")
        set(export_cook_args --cook-web)
    elseif(ANDROID)
        # Phones: textures as ASTC, and the project's sound codec for Android (soundCodecAndroid)
        set(export_pack "${build_root}/cook-android/${name}.pak")
        set(export_cook_args --cook-android)
    elseif(IOS)
        set(export_pack "${build_root}/cook-ios/${name}.pak")
        set(export_cook_args --cook-ios)
    endif()
    add_custom_target(${name}_export
        COMMAND mealkit_layoutcheck --engine "${MEALKIT_ENGINE_DIR}" --project "${project_dir}"
        COMMAND "${export_cooker}" --cook "${export_pack}" ${export_cook_args}
        COMMAND "${mealkit_powershell}" -NoProfile -ExecutionPolicy Bypass -File "${MEALKIT_ENGINE_DIR}/tools/gen_notices.ps1"
            -Project "${project_dir}" -Out "${export_notices}" -Pack "${export_pack}.txt"
        COMMAND ${CMAKE_COMMAND}
            -DGAME_EXE=$<TARGET_FILE:${name}>
            -DPACK=${export_pack}
            -DPROJECT_FILE=${project_dir}/mealkit.project
            -DENGINE_VERSION=${MEALKIT_VERSION}
            -DOUT_DIR=${export_dir}
            -DSYMBOLS_DIR=$<$<BOOL:${MEALKIT_SYMBOLS}>:${export_symbols}>
            -DSTEAM_DLL=${MEALKIT_STEAM_DLL}
            -DEOS_DLL=${MEALKIT_EOS_DLL}
            -DSTEAM_APP_ID=${ARG_STEAM_APP_ID}
            -DNOTICES=${export_notices}
            -DWEB=${EMSCRIPTEN}
            -DWEB_WORKLET=${MEALKIT_WEB_AUDIO_WORKLET}
            -DANDROID=${ANDROID}
            -DGAME_NAME=${name}
            -DANDROID_SDK=${MEALKIT_ANDROID_SDK}
            -DANDROID_JDK=${MEALKIT_ANDROID_JDK}
            -DANDROID_MIN_SDK=${ANDROID_PLATFORM_LEVEL}
            -DENGINE_DIR=${MEALKIT_ENGINE_DIR}
            -DIOS=${IOS}
            -DIOS_SIMULATOR=${MEALKIT_IOS_SIMULATOR}
            -DMIN_IOS=${CMAKE_OSX_DEPLOYMENT_TARGET}
            -DMOLTENVK_FRAMEWORK=${MEALKIT_MOLTENVK_FRAMEWORK}
            -DICON=${icon_image}
            -P ${MEALKIT_ENGINE_DIR}/cmake/MealKitExport.cmake
        DEPENDS ${name}
        COMMENT "Exporting ${name}"
        VERBATIM)
    # build_project.bat Export builds game_export: every game in this build (the engine repo has one per reference sample)
    if(NOT TARGET game_export)
        add_custom_target(game_export)
    endif()
    add_dependencies(game_export ${name}_export)
    # What the Release build makes before an export (tools/build.ps1): the program that cooks, and the tools a cross-compiled export runs
    add_custom_target(${name}_cook DEPENDS ${name})
    foreach(tool mealkit_layoutcheck mealkit_simcheck mealkit_stringcheck mealkit_soundnames)
        if(TARGET ${tool})
            add_dependencies(${name}_cook ${tool})
        endif()
    endforeach()
    if(NOT TARGET game_cook)
        add_custom_target(game_cook)
    endif()
    add_dependencies(game_cook ${name}_cook)
endfunction()
