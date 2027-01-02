# The engine folder may not be top-level (included from a game project), so this path is used instead of CMAKE_SOURCE_DIR.
get_filename_component(MEALKIT_THIRD_PARTY "${CMAKE_CURRENT_SOURCE_DIR}/../third_party" ABSOLUTE)

# --- Shaders: the renderer's shaders and their DXC step are MkRender's (third_party/mkrender/shaders, added below with MKRENDER_DXC).
# DXC itself is downloaded here once (cmake/Dxc.cmake, a pinned release with SPIR-V support). Windows front end only
if(NOT MEALKIT_HEADLESS_ONLY)
    include(${CMAKE_CURRENT_SOURCE_DIR}/../cmake/Dxc.cmake)
endif()

# --- meshoptimizer (model optimization/LOD) ---
file(GLOB MEALKIT_MESHOPT_SOURCES ${MEALKIT_THIRD_PARTY}/meshoptimizer/src/*.cpp)
add_library(mealkit_meshopt STATIC ${MEALKIT_MESHOPT_SOURCES})
target_include_directories(mealkit_meshopt SYSTEM PUBLIC ${MEALKIT_THIRD_PARTY}/meshoptimizer/src)
if(MSVC)
    target_compile_options(mealkit_meshopt PRIVATE /W0)
else()
    target_compile_options(mealkit_meshopt PRIVATE -w)
endif()

# --- Recast (navmesh bake: asset/NavMeshBake.h; dev builds only, the simulation never calls it) ---
file(GLOB MEALKIT_RECAST_SOURCES ${MEALKIT_THIRD_PARTY}/recastnavigation/src/*.cpp)
add_library(mealkit_recast STATIC ${MEALKIT_RECAST_SOURCES})
target_include_directories(mealkit_recast SYSTEM PUBLIC ${MEALKIT_THIRD_PARTY}/recastnavigation/src)
if(MSVC)
    target_compile_options(mealkit_recast PRIVATE /W0)
else()
    target_compile_options(mealkit_recast PRIVATE -w -ffp-contract=off) # ARM compilers fuse multiply-adds by default: a Mac baked other polygons than a PC
endif()

# --- LZ4 (late-join snapshot compression) ---
set_source_files_properties(${MEALKIT_THIRD_PARTY}/lz4/lz4.c PROPERTIES LANGUAGE CXX) # the project only enables C++
add_library(mealkit_lz4 STATIC ${MEALKIT_THIRD_PARTY}/lz4/lz4.c)
set_target_properties(mealkit_lz4 PROPERTIES LINKER_LANGUAGE CXX)
target_include_directories(mealkit_lz4 SYSTEM PUBLIC ${MEALKIT_THIRD_PARTY}/lz4)
if(MSVC)
    target_compile_options(mealkit_lz4 PRIVATE /W0)
else()
    target_compile_options(mealkit_lz4 PRIVATE -w)
endif()

# --- zstd (pack file compression, platform/Pack.cpp) ---
set_source_files_properties(${MEALKIT_THIRD_PARTY}/zstd/zstd.c PROPERTIES LANGUAGE CXX) # the project only enables C++
add_library(mealkit_zstd STATIC ${MEALKIT_THIRD_PARTY}/zstd/zstd.c)
set_target_properties(mealkit_zstd PROPERTIES LINKER_LANGUAGE CXX)
target_include_directories(mealkit_zstd SYSTEM PUBLIC ${MEALKIT_THIRD_PARTY}/zstd)
if(MEALKIT_SANITIZE) # compiled as C++, its own calls into AddressSanitizer don't link; it is still checked like the rest
    target_compile_definitions(mealkit_zstd PRIVATE ZSTD_ADDRESS_SANITIZER=0)
endif()
if(MSVC)
    target_compile_options(mealkit_zstd PRIVATE /W0)
else()
    target_compile_options(mealkit_zstd PRIVATE -w)
endif()

# --- Monocypher (packet encryption for direct UDP, net/Secure.cpp) ---
set_source_files_properties(${MEALKIT_THIRD_PARTY}/monocypher/monocypher.c PROPERTIES LANGUAGE CXX) # the project only enables C++
add_library(mealkit_monocypher STATIC ${MEALKIT_THIRD_PARTY}/monocypher/monocypher.c)
set_target_properties(mealkit_monocypher PROPERTIES LINKER_LANGUAGE CXX)
target_include_directories(mealkit_monocypher SYSTEM PUBLIC ${MEALKIT_THIRD_PARTY}/monocypher)
if(MSVC)
    target_compile_options(mealkit_monocypher PRIVATE /W0)
else()
    target_compile_options(mealkit_monocypher PRIVATE -w)
endif()

# --- libogg + libvorbis (Ogg Vorbis encoder for the cook step; games decode with stb_vorbis, so only dev builds have it) ---
if(MEALKIT_DEV_BUILD)
    enable_language(C) # libvorbis doesn't compile as C++
    file(GLOB MEALKIT_VORBIS_SOURCES CONFIGURE_DEPENDS ${MEALKIT_THIRD_PARTY}/ogg/src/*.c ${MEALKIT_THIRD_PARTY}/vorbis/lib/*.c)
    add_library(mealkit_vorbisenc STATIC ${MEALKIT_VORBIS_SOURCES})
    set_target_properties(mealkit_vorbisenc PROPERTIES POSITION_INDEPENDENT_CODE ON)
    target_include_directories(mealkit_vorbisenc SYSTEM PUBLIC ${MEALKIT_THIRD_PARTY}/ogg/include ${MEALKIT_THIRD_PARTY}/vorbis/include)
    target_include_directories(mealkit_vorbisenc PRIVATE ${MEALKIT_THIRD_PARTY}/vorbis/lib)
    if(MSVC)
        target_compile_options(mealkit_vorbisenc PRIVATE /W0)
    else()
        target_compile_options(mealkit_vorbisenc PRIVATE -w)
        target_link_libraries(mealkit_vorbisenc PRIVATE m)
    endif()
endif()

# --- Opus (voice chat codec; linked by mealkit_tests now and by the opt-in voice module later) ---
# Plain floating-point C, no SIMD or DNN. Compiled as C++ like LZ4 and Monocypher (the project only enables C++).
file(GLOB MEALKIT_OPUS_SOURCES CONFIGURE_DEPENDS ${MEALKIT_THIRD_PARTY}/opus/celt/*.c ${MEALKIT_THIRD_PARTY}/opus/silk/*.c ${MEALKIT_THIRD_PARTY}/opus/silk/float/*.c ${MEALKIT_THIRD_PARTY}/opus/src/*.c)
set_source_files_properties(${MEALKIT_OPUS_SOURCES} PROPERTIES LANGUAGE CXX)
add_library(mealkit_opus STATIC ${MEALKIT_OPUS_SOURCES})
set_target_properties(mealkit_opus PROPERTIES LINKER_LANGUAGE CXX POSITION_INDEPENDENT_CODE ON)
target_include_directories(mealkit_opus SYSTEM PUBLIC ${MEALKIT_THIRD_PARTY}/opus/include)
target_include_directories(mealkit_opus PRIVATE ${MEALKIT_THIRD_PARTY}/opus ${MEALKIT_THIRD_PARTY}/opus/celt ${MEALKIT_THIRD_PARTY}/opus/silk ${MEALKIT_THIRD_PARTY}/opus/silk/float ${MEALKIT_THIRD_PARTY}/opus/src)
target_compile_definitions(mealkit_opus PRIVATE HAVE_CONFIG_H)
if(MSVC)
    target_compile_options(mealkit_opus PRIVATE /W0)
else()
    target_compile_options(mealkit_opus PRIVATE -w -fno-fast-math)
endif()

# --- Engine libraries ---
# Core (MEALKIT_CORE_SOURCES): minimal simulation/physics/network/data/platform features. Runs without a window or graphics (headless, also Linux/macOS).
# Front end (MEALKIT_FRONT_SOURCES): window, input, renderer, online services, platform features for the editor. Windows only (other OSes in stage 5).
# Game build: mealkit_core (static) + mealkit (static, links the core PUBLIC). The shipping exe uses mealkit, <game>_headless only mealkit_core.
# Editor build: both combined into mealkit.dll (shared by the editor and game DLL).
set(MEALKIT_CORE_SOURCES
    core/core/include/mealkit/core/Types.h
    core/core/include/mealkit/core/Version.h
    core/core/include/mealkit/core/Log.h
    core/core/src/mealkit/core/Log.cpp
    core/core/include/mealkit/core/Clock.h
    core/core/include/mealkit/core/Math.h
    core/core/include/mealkit/core/DetMath.h
    core/core/include/mealkit/core/Reflect.h
    core/core/include/mealkit/core/SystemRegistry.h
    core/core/include/mealkit/core/Composition.h
    core/core/src/mealkit/core/Composition.cpp
    core/core/include/mealkit/core/CompositionFix.h
    core/core/src/mealkit/core/CompositionFix.cpp
    core/core/src/mealkit/core/Reflect.cpp
    core/core/include/mealkit/core/TextFormat.h
    core/core/src/mealkit/core/TextFormat.cpp
    core/core/include/mealkit/core/Random.h
    core/core/include/mealkit/core/Hash.h
    core/core/include/mealkit/core/Compress.h
    core/core/src/mealkit/core/Compress.cpp
    core/core/include/mealkit/core/Zip.h
    core/core/src/mealkit/core/Zip.cpp
    core/core/include/mealkit/core/Profile.h
    core/core/src/mealkit/core/Profile.cpp
    core/core/include/mealkit/core/Memory.h
    core/core/src/mealkit/core/Memory.cpp
    core/core/include/mealkit/core/Services.h
    core/core/src/mealkit/core/Services.cpp
    core/core/include/mealkit/core/Modules.h
    core/core/src/mealkit/core/Modules.cpp
    ../modules/game/include/mealkit/game/GameContext.h
    ../modules/game/include/mealkit/game/GameInstance.h
    ../modules/game/include/mealkit/game/ModuleWindow.h
    ../modules/game/include/mealkit/game/BuildInfo.h
    ../modules/game/include/mealkit/game/DesyncDump.h
    ../modules/game/include/mealkit/game/GameData.h
    ../modules/game/src/mealkit/game/GameData.cpp
    ../modules/data/include/mealkit/data/Tables.h
    ../modules/data/include/mealkit/data/TextTable.h
    ../modules/data/src/mealkit/data/Tables.cpp
    ../modules/data/src/mealkit/data/TextTable.cpp
    ../modules/game/include/mealkit/game/GameOptions.h
    ../modules/game/src/mealkit/game/GameOptions.cpp
    ../modules/game/include/mealkit/game/Gym.h # header only (--gym, included by Headless.h)
    ../modules/game/include/mealkit/game/DevCommands.h
    ../modules/game/src/mealkit/game/DevCommands.cpp
    ../modules/game/include/mealkit/game/DataCheck.h
    ../modules/game/src/mealkit/game/DataCheck.cpp
    ../modules/game/include/mealkit/game/Headless.h
    ../modules/game/include/mealkit/game/Loadout.h
    ../modules/game/include/mealkit/game/Rounds.h
    ../modules/game/src/mealkit/game/Headless.cpp
    ../modules/game/include/mealkit/game/InputRecord.h
    ../modules/game/src/mealkit/game/InputRecord.cpp
    ../modules/game/include/mealkit/game/Scenario.h
    ../modules/game/src/mealkit/game/Scenario.cpp
    ../modules/game/include/mealkit/game/ProjectSettings.h
    ../modules/game/src/mealkit/game/ProjectSettings.cpp
    ../modules/game/include/mealkit/game/Save.h
    ../modules/game/src/mealkit/game/Save.cpp
    ../modules/game/include/mealkit/game/WorldSnapshot.h
    ../modules/game/include/mealkit/game/SimDebug.h
    ../modules/game/include/mealkit/game/Simulation.h
    ../modules/sim/include/mealkit/sim/Pool.h
    ../modules/sim/include/mealkit/sim/TickEvents.h
    ../modules/sim/include/mealkit/sim/TickTimer.h
    ../modules/sim/include/mealkit/sim/Movement.h
    ../modules/sim/include/mealkit/sim/Ragdoll.h
    ../modules/sim/include/mealkit/sim/NavGrid.h
    ../modules/sim/include/mealkit/sim/NavMesh.h
    ../modules/sim/include/mealkit/sim/Table.h
    ../modules/sim/include/mealkit/sim/Commands.h
    ../modules/input/include/mealkit/input/Actions.h
    ../modules/input/src/mealkit/input/Actions.cpp
    ../modules/loc/include/mealkit/loc/Strings.h
    ../modules/loc/src/mealkit/loc/Strings.cpp
    core/jobs/include/mealkit/jobs/Jobs.h
    core/jobs/src/mealkit/jobs/Jobs.cpp
    core/jobs/include/mealkit/jobs/JoltAllocator.h
    core/jobs/src/mealkit/jobs/JoltAllocator.cpp
    ../modules/physics/include/mealkit/physics/PhysicsWorld.h
    ../modules/physics/src/mealkit/physics/PhysicsWorld.cpp
    core/platform/include/mealkit/platform/Paths.h
    core/platform/src/mealkit/platform/Paths.cpp
    core/platform/include/mealkit/platform/Pack.h
    core/platform/src/mealkit/platform/Pack.cpp
    core/platform/include/mealkit/platform/System.h
    core/platform/src/mealkit/platform/System.cpp
    core/platform/include/mealkit/platform/Input.h   # header only (key/mouse state, read by input actions)
    core/platform/include/mealkit/platform/Gamepad.h # PadState is read by input actions. Gamepads implementation is front end (win32/Gamepad.cpp)
    ../modules/scene/include/mealkit/scene/Scene.h
    ../modules/scene/src/mealkit/scene/Scene.cpp
    ../modules/asset/include/mealkit/asset/Budget.h
    ../modules/asset/include/mealkit/asset/Cloth.h
    ../modules/asset/src/mealkit/asset/Cloth.cpp
    ../modules/asset/include/mealkit/asset/SpringBone.h
    ../modules/asset/src/mealkit/asset/SpringBone.cpp
    ../modules/asset/include/mealkit/asset/Attached.h
    ../modules/asset/src/mealkit/asset/Attached.cpp
    ../modules/asset/include/mealkit/asset/Deform.h
    ../modules/asset/src/mealkit/asset/Deform.cpp
    ../modules/asset/include/mealkit/asset/MeshData.h
    ../modules/asset/src/mealkit/asset/MeshData.cpp
    ../modules/asset/include/mealkit/asset/ModelGpu.h # implemented by render::ModelUploader (front end)
    ../modules/asset/include/mealkit/asset/MaterialInstance.h
    ../modules/asset/include/mealkit/asset/ModelCache.h
    ../modules/asset/src/mealkit/asset/ModelCache.cpp
    ../modules/asset/include/mealkit/asset/Cooked.h
    ../modules/asset/include/mealkit/asset/CollisionImport.h
    ../modules/asset/src/mealkit/asset/CollisionImport.cpp
    ../modules/asset/include/mealkit/asset/ModelCollision.h # inline: the body of a model
    ../modules/asset/src/mealkit/asset/Cooked.cpp
    ../modules/asset/src/mealkit/asset/ModelImport.cpp # glTF import, only with MEALKIT_ASSET_IMPORT (empty in shipping builds)
    ../modules/asset/include/mealkit/asset/NavMeshSettings.h
    ../modules/asset/include/mealkit/asset/NavMeshBake.h
    ../modules/asset/src/mealkit/asset/NavMeshBake.cpp # Recast navmesh bake, only with MEALKIT_ASSET_IMPORT
    ../modules/asset/include/mealkit/asset/SceneNavMesh.h
    ../modules/asset/src/mealkit/asset/SceneNavMesh.cpp
    ../modules/asset/include/mealkit/asset/RootMotion.h
    ../modules/asset/src/mealkit/asset/RootMotion.cpp
    ../modules/asset/include/mealkit/asset/Terrain.h
    ../modules/asset/include/mealkit/asset/Scatter.h
    ../modules/asset/src/mealkit/asset/Scatter.cpp
    ../modules/asset/src/mealkit/asset/Terrain.cpp # heightmap PNG decode/encode (static stb_image + stb_image_write copies, headless too)
    ../modules/asset/include/mealkit/asset/Animation.h
    ../modules/asset/src/mealkit/asset/Animation.cpp
    ../modules/asset/include/mealkit/asset/Retarget.h
    ../modules/asset/src/mealkit/asset/Retarget.cpp
    ../modules/asset/include/mealkit/asset/AnimIk.h
    ../modules/asset/include/mealkit/asset/AnimStates.h
    ../modules/asset/src/mealkit/asset/AnimStates.cpp
    ../modules/asset/src/mealkit/asset/AnimIk.cpp
    ../modules/asset/include/mealkit/asset/Vrm.h
    ../modules/asset/src/mealkit/asset/Vrm.cpp
    ../modules/asset/src/mealkit/asset/VrmImport.cpp
    ../modules/asset/include/mealkit/asset/Cutscene.h
    ../modules/asset/src/mealkit/asset/Cutscene.cpp
    ../modules/asset/include/mealkit/asset/Stage.h
    ../modules/asset/src/mealkit/asset/Stage.cpp
    ../modules/render/include/mealkit/render/DrawList.h
    ../modules/render/include/mealkit/render/Culling.h
    ../modules/render/include/mealkit/render/Mesh.h
    ../modules/render/include/mealkit/render/Renderer.h
    ../modules/render/include/mealkit/render/SurfaceParams.h
    ../modules/render/include/mealkit/render/Fwd.h
    ../modules/render/include/mealkit/render/MkRenderConfig.h
    ../modules/rhi/include/mealkit/rhi/Rhi.h # header only (GpuInfo in Renderer.h). Backend implementations are front end
    core/platform/include/mealkit/platform/Socket.h
    ../modules/session/include/mealkit/session/Session.h
    ../modules/session/include/mealkit/session/LocalSession.h
    ../modules/session/src/mealkit/session/Session.cpp
    ../modules/session/src/mealkit/session/LocalSession.cpp
    core/platform/src/mealkit/platform/Socket.cpp
    core/platform/include/mealkit/platform/WebSocket.h
    ../modules/net/include/mealkit/net/Relay.h
    ../modules/net/src/mealkit/net/Relay.cpp
    ../modules/net/include/mealkit/net/Transport.h
    ../modules/net/include/mealkit/net/Lockstep.h
    ../modules/net/src/mealkit/net/Lockstep.cpp
    ../modules/net/src/mealkit/net/LockstepImpl.h
    ../modules/net/src/mealkit/net/LockstepHost.cpp
    ../modules/net/src/mealkit/net/LockstepClient.cpp
    ../modules/net/src/mealkit/net/LockstepMigration.cpp
    ../modules/net/src/mealkit/net/LockstepVoice.cpp
    ../modules/net/include/mealkit/net/Conditions.h
    ../modules/net/src/mealkit/net/Conditions.cpp
    ../modules/net/include/mealkit/net/Rooms.h
    ../modules/net/src/mealkit/net/Rooms.cpp
    ../modules/net/include/mealkit/net/Secure.h
    ../modules/net/src/mealkit/net/Secure.cpp)
set(MEALKIT_FRONT_SOURCES
    core/platform/include/mealkit/platform/Window.h
    core/platform/include/mealkit/platform/Process.h
    core/platform/include/mealkit/platform/ProcessPool.h
    core/platform/src/mealkit/platform/ProcessPool.cpp
    core/platform/include/mealkit/platform/DynamicLibrary.h
    core/platform/include/mealkit/platform/FileDialog.h
    core/platform/include/mealkit/platform/Image.h
    ../modules/online/include/mealkit/online/Online.h
    ../modules/audio/include/mealkit/audio/Audio.h
    ../modules/audio/src/mealkit/audio/Audio.cpp
    ../modules/feedback/include/mealkit/feedback/Feedback.h
    ../modules/feedback/src/mealkit/feedback/Feedback.cpp
    ../modules/camera/include/mealkit/camera/Brain.h
    ../modules/camera/src/mealkit/camera/Brain.cpp
    ../modules/ui/include/mealkit/ui/Document.h
    ../modules/ui/include/mealkit/ui/Ui.h
    ../modules/ui/src/mealkit/ui/Ui.cpp
    ../modules/ui/src/mealkit/ui/StbImpl.cpp
    ../modules/settings/include/mealkit/settings/Settings.h
    ../modules/settings/src/mealkit/settings/Settings.cpp
    ../modules/live/include/mealkit/live/Server.h
    ../modules/live/src/mealkit/live/Server.cpp
    ../modules/game/include/mealkit/game/FrameStats.h
    ../modules/game/src/mealkit/game/FrameStats.cpp
    ../modules/game/src/mealkit/game/Benchmark.h
    ../modules/game/src/mealkit/game/Benchmark.cpp
    ../modules/game/include/mealkit/game/Frontend.h
    ../modules/game/include/mealkit/game/PhotoMode.h
    ../modules/game/src/mealkit/game/Frontend.cpp
    ../modules/game/include/mealkit/game/TouchControls.h
    ../modules/game/src/mealkit/game/TouchControls.cpp
    ../modules/game/src/mealkit/game/PhotoMode.cpp
    ../modules/game/include/mealkit/game/Views.h
    ../modules/game/src/mealkit/game/Views.cpp
    ../modules/game/include/mealkit/game/StageCues.h
    ../modules/game/src/mealkit/game/StageCues.cpp
    ../modules/game/include/mealkit/game/RenderStyle.h
    ../modules/game/src/mealkit/game/RenderStyle.cpp
    ../modules/game/include/mealkit/game/MatchService.h
    ../modules/game/src/mealkit/game/MatchService.cpp
    ../modules/game/include/mealkit/game/GameMain.h
    ../modules/game/src/mealkit/game/GameMain.cpp
    ../modules/game/include/mealkit/game/BugReport.h
    ../modules/game/src/mealkit/game/BugReport.cpp
    ../modules/game/src/mealkit/game/Cook.h
    ../modules/game/src/mealkit/game/Cook.cpp
    ../modules/game/include/mealkit/game/ModPack.h
    ../modules/game/src/mealkit/game/Moderation.cpp
    ../modules/game/src/mealkit/game/WordFilter.cpp
    ../modules/game/src/mealkit/game/ModPack.cpp
    ../modules/render/src/mealkit/render/Renderer.cpp
    ../modules/render/include/mealkit/render/TextureCache.h
    ../modules/render/src/mealkit/render/TextureCache.cpp
    ../modules/render/include/mealkit/render/Environment.h
    ../modules/render/src/mealkit/render/Environment.cpp
    ../modules/render/include/mealkit/render/ModelDraw.h
    ../modules/render/src/mealkit/render/ModelDraw.cpp
    ../modules/render/include/mealkit/render/SceneDraw.h
    ../modules/render/src/mealkit/render/SceneDraw.cpp
    ../modules/render/include/mealkit/render/Sprites.h
    ../modules/render/src/mealkit/render/Sprites.cpp
    ../modules/render/src/mealkit/render/ShaderReload.h
    ../modules/rhi/include/mealkit/rhi/GpuCapture.h
    ../modules/rhi/src/mealkit/rhi/GpuCapture.cpp
    ../modules/render/src/mealkit/render/ShaderReload.cpp
    ../modules/render/src/mealkit/render/SurfaceParams.cpp)

# Platform layer implementations (docs/CODING_MODEL.md "Graphics APIs and OS features"): OS APIs are called only inside platform/<os>/.
# posix/ has what headless (Linux/macOS) needs (time, files, UDP, logging), dynamic libraries, child processes and images.
# linux/ is the X11 window, input, gamepads and file dialogs (docs/DECISIONS.md 2026-11-22).
# macos/ is the Cocoa window with a CAMetalLayer (Vulkan through MoltenVK), keyboard, mouse and gamepads (GameController); file dialogs are a stub yet.
# ios/ is the UIKit app around the game (touch, the text dialog, voice); macos/ has the gamepads and the file dialog stub of both.
# web/ is the browser (Emscripten): the page's canvas, its input events, the Gamepad API and fetching the game pack; posix/ covers the rest.
# android/ is the NativeActivity (window, touch, the APK's game files, logcat) through the NDK's native_app_glue; posix/ covers the rest.
if(EMSCRIPTEN)
    list(APPEND MEALKIT_CORE_SOURCES core/platform/src/mealkit/platform/web/WebSocket.cpp)
else()
    list(APPEND MEALKIT_CORE_SOURCES core/platform/src/mealkit/platform/WebSocket.cpp)
endif()
if(WIN32)
    list(APPEND MEALKIT_CORE_SOURCES
        core/platform/src/mealkit/platform/win32/Clock.cpp
        core/platform/src/mealkit/platform/win32/Paths.cpp
        core/platform/src/mealkit/platform/win32/Socket.cpp
        core/platform/src/mealkit/platform/win32/System.cpp)
    list(APPEND MEALKIT_FRONT_SOURCES
        core/platform/src/mealkit/platform/win32/DynamicLibrary.cpp
        core/platform/src/mealkit/platform/win32/Gamepad.cpp
        core/platform/src/mealkit/platform/win32/FileDialog.cpp
        core/platform/src/mealkit/platform/win32/Image.cpp
        core/platform/src/mealkit/platform/win32/Process.cpp
        core/platform/src/mealkit/platform/win32/Speech.cpp
        core/platform/src/mealkit/platform/win32/Window.cpp)
else()
    list(APPEND MEALKIT_CORE_SOURCES
        core/platform/src/mealkit/platform/posix/Clock.cpp
        core/platform/src/mealkit/platform/posix/Paths.cpp
        core/platform/src/mealkit/platform/posix/Socket.cpp
        core/platform/src/mealkit/platform/posix/System.cpp)
    if(ANDROID)
        list(APPEND MEALKIT_CORE_SOURCES
            core/platform/src/mealkit/platform/android/Android.h
            core/platform/src/mealkit/platform/android/Android.cpp)
    endif()
    list(APPEND MEALKIT_FRONT_SOURCES
        core/platform/src/mealkit/platform/posix/DynamicLibrary.cpp
        core/platform/src/mealkit/platform/posix/Image.cpp
        core/platform/src/mealkit/platform/posix/Process.cpp)
    if(EMSCRIPTEN)
        list(APPEND MEALKIT_FRONT_SOURCES
            core/platform/src/mealkit/platform/web/FileDialog.cpp
            core/platform/src/mealkit/platform/web/Gamepad.cpp
            core/platform/src/mealkit/platform/web/Speech.cpp
            core/platform/src/mealkit/platform/web/Web.cpp
            core/platform/src/mealkit/platform/web/Window.cpp)
    elseif(ANDROID)
        list(APPEND MEALKIT_FRONT_SOURCES
            core/platform/src/mealkit/platform/android/Activity.cpp
            core/platform/src/mealkit/platform/android/FileDialog.cpp
            core/platform/src/mealkit/platform/android/Gamepad.cpp
            core/platform/src/mealkit/platform/android/Speech.cpp
            core/platform/src/mealkit/platform/android/Window.cpp
            ${ANDROID_NDK}/sources/android/native_app_glue/android_native_app_glue.c)
    elseif(IOS)
        list(APPEND MEALKIT_FRONT_SOURCES
            core/platform/src/mealkit/platform/ios/App.mm
            core/platform/src/mealkit/platform/ios/Ios.h
            core/platform/src/mealkit/platform/ios/Speech.mm
            core/platform/src/mealkit/platform/ios/Window.mm
            core/platform/src/mealkit/platform/macos/FileDialog.cpp
            core/platform/src/mealkit/platform/macos/Gamepad.mm)
    elseif(APPLE)
        list(APPEND MEALKIT_FRONT_SOURCES
            core/platform/src/mealkit/platform/macos/FileDialog.cpp
            core/platform/src/mealkit/platform/macos/Gamepad.mm
            core/platform/src/mealkit/platform/macos/Speech.mm
            core/platform/src/mealkit/platform/macos/Window.mm)
    elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        list(APPEND MEALKIT_FRONT_SOURCES
            core/platform/src/mealkit/platform/linux/X11Keys.h
            core/platform/src/mealkit/platform/linux/FileDialog.cpp
            core/platform/src/mealkit/platform/linux/Gamepad.cpp
            core/platform/src/mealkit/platform/linux/Speech.cpp
            core/platform/src/mealkit/platform/linux/Window.cpp)
    endif()
endif()

# RHI backend (MEALKIT_RHI, cmake/MealKit.cmake): graphics APIs are called only inside rhi/<api>/ (tools\check_platform.ps1)
# The backends are mkrhi in MkRender (third_party/mkrender, added below), the only place graphics APIs are called;
# modules/rhi is the glue (mealkit::rhi names, engine log, GPU capture tools)
list(APPEND MEALKIT_FRONT_SOURCES ../modules/rhi/src/mealkit/rhi/RhiLog.cpp)

# Debug UI (MEALKIT_DEBUG_UI, cmake/MealKit.cmake): ImGui glue layer. Shared by the editor and the dev game exe's overlay
if(MEALKIT_DEBUG_UI)
    list(APPEND MEALKIT_FRONT_SOURCES ../modules/debug/include/mealkit/debug/ImGuiLayer.h ../modules/debug/src/mealkit/debug/ImGuiLayer.cpp
        ../modules/debug/include/mealkit/debug/DebugDraw.h ../modules/debug/include/mealkit/debug/DebugDrawRender.h ../modules/debug/src/mealkit/debug/DebugDraw.cpp
        core/core/include/mealkit/core/AllocCount.h core/core/src/mealkit/core/AllocCount.cpp
        core/platform/include/mealkit/platform/ImGuiPlatform.h)
    if(WIN32)
        list(APPEND MEALKIT_FRONT_SOURCES core/platform/src/mealkit/platform/win32/ImGuiPlatform.cpp)
    elseif(APPLE OR ANDROID)
        list(APPEND MEALKIT_FRONT_SOURCES core/platform/src/mealkit/platform/ImGuiPlatform.cpp)
    else()
        list(APPEND MEALKIT_FRONT_SOURCES core/platform/src/mealkit/platform/linux/ImGuiPlatform.cpp)
    endif()
endif()

# Frame allocation counter (core/AllocCount.h): replaces operator new only in the dev game exe (static), not in mealkit.dll
if(MEALKIT_DEBUG_UI AND NOT MEALKIT_BUILD_KIND STREQUAL "Editor")
    set_source_files_properties(core/core/src/mealkit/core/AllocCount.cpp PROPERTIES COMPILE_DEFINITIONS MEALKIT_ALLOC_COUNT=1)
endif()

if(MEALKIT_BUILD_KIND STREQUAL "Editor")
    add_library(mealkit SHARED ${MEALKIT_CORE_SOURCES} ${MEALKIT_FRONT_SOURCES})
    set(mealkit_core_target mealkit)
    # Precompiled standard headers (cmake/MealKitEnginePch.h) for the editor's engine library, which is what gets rebuilt most.
    # Game builds stay plain. On Windows the export .def is made from the objects: the precompiled header's own is left out of it below.
    option(MEALKIT_ENGINE_PCH "Precompiled standard headers for the engine library in Editor builds" ON)
    if(MEALKIT_ENGINE_PCH)
        target_precompile_headers(mealkit PRIVATE "$<$<COMPILE_LANGUAGE:CXX>:${MEALKIT_ENGINE_DIR}/cmake/MealKitEnginePch.h>")
    endif()
else()
    add_library(mealkit_core STATIC ${MEALKIT_CORE_SOURCES})
    set(mealkit_core_target mealkit_core)
    if(NOT MEALKIT_HEADLESS_ONLY)
        add_library(mealkit STATIC ${MEALKIT_FRONT_SOURCES})
        target_link_libraries(mealkit PUBLIC mealkit_core)
    endif()
endif()
if(APPLE)
    target_link_libraries(${mealkit_core_target} PUBLIC "-framework CoreFoundation") # platform/posix/System.cpp systemLanguages
endif()

# mealkit.dll: exports all engine functions and classes (no __declspec markup). Enough as long as game code doesn't access engine globals directly.
# The def is generated the same way as CMake's WINDOWS_EXPORT_ALL_SYMBOLS (__create_def), but the bad lines ("==") left by
# MSVC CRT weak aliases are removed before linking (WINDOWS_EXPORT_ALL_SYMBOLS as-is fails with LNK2001).
# Clang/GCC on Linux/macOS get the same result with default symbol visibility: libmealkit.so/.dylib exports everything, no def file
if(MEALKIT_BUILD_KIND STREQUAL "Editor" AND NOT WIN32)
    set_target_properties(mealkit PROPERTIES CXX_VISIBILITY_PRESET default VISIBILITY_INLINES_HIDDEN OFF)
    target_link_libraries(mealkit PRIVATE ${CMAKE_DL_LIBS}) # dlopen (platform/posix/DynamicLibrary.cpp)
elseif(MEALKIT_BUILD_KIND STREQUAL "Editor")
    set(mealkit_def ${CMAKE_CURRENT_BINARY_DIR}/mealkit_exports.def)
    set(mealkit_objs ${CMAKE_CURRENT_BINARY_DIR}/mealkit_exports.objs)
    file(GENERATE OUTPUT ${mealkit_objs} CONTENT "$<JOIN:$<FILTER:$<TARGET_OBJECTS:mealkit>,EXCLUDE,cmake_pch>;$<TARGET_OBJECTS:mealkit_imgui>;$<TARGET_OBJECTS:mkkit_strings>;$<TARGET_OBJECTS:mkkit_core>;$<TARGET_OBJECTS:mkrhi>;$<TARGET_OBJECTS:mkrender>;$<TARGET_OBJECTS:mkbake>,\n>\n")
    add_custom_command(TARGET mealkit PRE_LINK
        COMMAND ${CMAKE_COMMAND} -E __create_def ${mealkit_def} ${mealkit_objs}
        COMMAND ${CMAKE_COMMAND} -DDEF_FILE=${mealkit_def} -P ${MEALKIT_ENGINE_DIR}/cmake/FixExportsDef.cmake
        WORKING_DIRECTORY ${CMAKE_BINARY_DIR}
        VERBATIM)
    target_link_options(mealkit PRIVATE /DEF:${mealkit_def})
endif()

# The PUBLIC settings below live on the core target (the Game build's mealkit inherits them by linking the core PUBLIC)
# Engine modules (docs/ENGINE_MODULES.md): the kernel in engine/core/<name>/, the rest in modules/<name>/, the editor in editor/, each with a module.txt (type engine).
# include/ holds the headers other modules and games may include (still "mealkit/<module>/X.h"), src/ the module's own files and private headers.
file(GLOB mealkit_module_manifests CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/core/*/module.txt ${CMAKE_CURRENT_SOURCE_DIR}/../modules/*/module.txt ${CMAKE_CURRENT_SOURCE_DIR}/../editor/module.txt)
set(MEALKIT_MODULE_INCLUDES "")
set(MEALKIT_MODULE_SOURCES_DIRS "")
set(MEALKIT_MODULE_EDITOR_DIRS "")
foreach(manifest ${mealkit_module_manifests})
    get_filename_component(module_dir ${manifest} DIRECTORY)
    get_filename_component(module_dir ${module_dir} ABSOLUTE)
    if(EXISTS ${module_dir}/include)
        list(APPEND MEALKIT_MODULE_INCLUDES ${module_dir}/include)
    endif()
    list(APPEND MEALKIT_MODULE_SOURCES_DIRS ${module_dir}/src)
    if(EXISTS ${module_dir}/editor) # the module's editor panels (docs/ENGINE_MODULES.md "Module layout"): mealkit_editor only
        list(APPEND MEALKIT_MODULE_EDITOR_DIRS ${module_dir}/editor)
    endif()
endforeach()
target_include_directories(${mealkit_core_target} PUBLIC ${MEALKIT_MODULE_INCLUDES} PRIVATE ${MEALKIT_MODULE_SOURCES_DIRS})
# Every engine module is in this library: MEALKIT_HAS_<NAME>=1 (docs/ENGINE_MODULES.md "Module selection"). Selections below set the left-out ones to 0
set(mealkit_has_defs "")
foreach(m ${MEALKIT_ENGINE_MODULE_NAMES})
    string(TOUPPER ${m} upper)
    string(REPLACE "-" "_" upper ${upper})
    list(APPEND mealkit_has_defs MEALKIT_HAS_${upper}=1)
endforeach()
target_compile_definitions(${mealkit_core_target} PUBLIC ${mealkit_has_defs})

# Dependency order of the modules for core/Modules.h: each module after its requires (and transitional), ties by name (Kahn's algorithm)
set(mealkit_module_pending "")
set(mealkit_kernel_modules "")
foreach(manifest ${mealkit_module_manifests})
    file(STRINGS ${manifest} lines)
    set(m_name "")
    set(m_version "")
    set(m_kind "")
    set(m_deps "")
    foreach(line ${lines})
        if(line MATCHES "^name (.+)$")
            set(m_name ${CMAKE_MATCH_1})
        elseif(line MATCHES "^version (.+)$")
            set(m_version ${CMAKE_MATCH_1})
        elseif(line MATCHES "^kind (.+)$")
            set(m_kind ${CMAKE_MATCH_1})
        elseif(line MATCHES "^(requires|transitional|optional) (.+)$")
            string(REPLACE " " ";" words "${CMAKE_MATCH_2}")
            foreach(w ${words})
                if(NOT w MATCHES "^[0-9.]+$")
                    list(APPEND m_deps ${w})
                endif()
            endforeach()
        endif()
    endforeach()
    list(APPEND mealkit_module_pending ${m_name})
    set(mealkit_module_info_${m_name} "{\"${m_name}\", \"${m_version}\", \"${m_kind}\"},")
    set(mealkit_module_deps_${m_name} ${m_deps})
    if(m_kind STREQUAL "kernel")
        list(APPEND mealkit_kernel_modules ${m_name})
    endif()
endforeach()
list(SORT mealkit_module_pending)
set(mealkit_module_order "")
# Kernel first (it's implied for every module and its members include each other)
foreach(k ${mealkit_kernel_modules})
    list(APPEND mealkit_module_order ${k})
    list(REMOVE_ITEM mealkit_module_pending ${k})
endforeach()
while(mealkit_module_pending)
    set(picked "")
    foreach(m ${mealkit_module_pending})
        set(ready ON)
        foreach(d ${mealkit_module_deps_${m}})
            if(NOT d IN_LIST mealkit_module_order)
                set(ready OFF)
            endif()
        endforeach()
        if(ready)
            set(picked ${m})
            break()
        endif()
    endforeach()
    if(NOT picked)
        message(FATAL_ERROR "engine modules have a requires cycle among: ${mealkit_module_pending} (tools\check_modules.ps1 shows it)")
    endif()
    list(APPEND mealkit_module_order ${picked})
    list(REMOVE_ITEM mealkit_module_pending ${picked})
endwhile()
set(mealkit_module_lines "")
foreach(m ${mealkit_module_order})
    string(APPEND mealkit_module_lines "${mealkit_module_info_${m}}
")
endforeach()
file(CONFIGURE OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/generated_modules/mealkit_engine_modules.inc CONTENT "${mealkit_module_lines}")
target_include_directories(${mealkit_core_target} PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/generated_modules)
if(TARGET mealkit AND NOT mealkit_core_target STREQUAL "mealkit")
    target_include_directories(mealkit PRIVATE ${MEALKIT_MODULE_SOURCES_DIRS})
endif()
target_include_directories(${mealkit_core_target} SYSTEM PRIVATE ${MEALKIT_THIRD_PARTY}/cgltf ${MEALKIT_THIRD_PARTY}/stb)
# Contract between tools: mkcontract (separate repo MealKit-Contract, version-pinned in third_party/mkcontract). Text format lines, live connection info,
# the editor's tool/project/module lists. Only the library without the client (the engine is the live server; sockets stay in platform/).
# When editing together with the contract: -DMEALKIT_MKCONTRACT_DIR=<MealKit-Contract checkout> (pull it in with tools\update_mkcontract.ps1 when done)
set(MEALKIT_MKCONTRACT_DIR "" CACHE PATH "Local MealKit-Contract checkout (empty uses third_party/mkcontract)")
if(MEALKIT_MKCONTRACT_DIR)
    set(mealkit_mkcontract_dir ${MEALKIT_MKCONTRACT_DIR})
    message(STATUS "MealKit: tool contract from ${MEALKIT_MKCONTRACT_DIR} (local checkout)")
else()
    set(mealkit_mkcontract_dir ${MEALKIT_THIRD_PARTY}/mkcontract)
endif()
set(MKCONTRACT_BUILD_TESTS OFF)
add_subdirectory(${mealkit_mkcontract_dir} ${CMAKE_CURRENT_BINARY_DIR}/mkcontract)
target_link_libraries(${mealkit_core_target} PRIVATE mkcontract)
target_include_directories(${mealkit_core_target} PUBLIC $<BUILD_INTERFACE:${mealkit_mkcontract_dir}/include>)
# Suite UI kit: MkKit (separate repo, version-pinned in third_party/mkkit): the theme, fonts, widgets, command table and
# palette the editor and the suite tools share. Its headers are on the core target (headless tests use its header-only
# parts); the library is added below with Dear ImGui.
# When editing together with MkKit: -DMEALKIT_MKKIT_DIR=<MkKit checkout> (pull it in with tools\update_mkkit.ps1 when done)
set(MEALKIT_MKKIT_DIR "" CACHE PATH "Local MkKit checkout (empty uses third_party/mkkit)")
if(MEALKIT_MKKIT_DIR)
    set(mealkit_mkkit_dir ${MEALKIT_MKKIT_DIR})
    message(STATUS "MealKit: tool kit from ${MEALKIT_MKKIT_DIR} (local checkout)")
else()
    set(mealkit_mkkit_dir ${MEALKIT_THIRD_PARTY}/mkkit)
endif()
target_include_directories(${mealkit_core_target} PUBLIC $<BUILD_INTERFACE:${mealkit_mkkit_dir}/include>)
# Renderer libraries: MkRender (separate repo, version-pinned in third_party/mkrender; mkrhi is wrapped by modules/rhi). The headers are on the
# core target because headless code reads render/rhi value types (GpuInfo); the libraries are added below only for builds with a window.
# When editing together with MkRender: -DMEALKIT_MKRENDER_DIR=<MkRender checkout> (pull it in with tools\update_mkrender.ps1 when done)
set(MEALKIT_MKRENDER_DIR "" CACHE PATH "Local MkRender checkout (empty uses third_party/mkrender)")
if(MEALKIT_MKRENDER_DIR)
    set(mealkit_mkrender_dir ${MEALKIT_MKRENDER_DIR})
    message(STATUS "MealKit: renderer libraries from ${MEALKIT_MKRENDER_DIR} (local checkout)")
else()
    set(mealkit_mkrender_dir ${MEALKIT_THIRD_PARTY}/mkrender)
endif()
target_include_directories(${mealkit_core_target} PUBLIC $<BUILD_INTERFACE:${mealkit_mkrender_dir}/include>)
# mkrender takes the engine's own math/mesh/image types (modules/render/include/mealkit/render/MkRenderConfig.h): every engine target and
# the library see the same definition
target_compile_definitions(${mealkit_core_target} PUBLIC MKRENDER_USER_CONFIG="mealkit/render/MkRenderConfig.h")
if(NOT MEALKIT_HEADLESS_ONLY)
    # Sound: the mkaudio runtime (separate repo MkAudio, version-pinned in third_party/mkaudio; miniaudio + stb_vorbis are the engine's)
    # is wrapped by mealkit/audio/ (glue layer). The game only sees mkaudio header types (Handle etc.) used by mealkit/audio/Audio.h, so only the include path is passed.
    # When editing together with the runtime: -DMEALKIT_MKAUDIO_DIR=<MkAudio checkout> (pull it in with tools\update_mkaudio.ps1 when done)
    set(MEALKIT_MKAUDIO_DIR "" CACHE PATH "Local MkAudio checkout (empty uses third_party/mkaudio)")
    if(MEALKIT_MKAUDIO_DIR)
        set(mealkit_mkaudio_dir ${MEALKIT_MKAUDIO_DIR})
        message(STATUS "MealKit: audio runtime from ${MEALKIT_MKAUDIO_DIR} (local checkout)")
    else()
        set(mealkit_mkaudio_dir ${MEALKIT_THIRD_PARTY}/mkaudio)
    endif()
    set(MKAUDIO_MINIAUDIO_DIR ${MEALKIT_THIRD_PARTY}/miniaudio)
    set(MKAUDIO_STB_DIR ${MEALKIT_THIRD_PARTY}/stb)
    # Directions for headphones (HRTF): MkAudio builds mkaudio_steam from Steam Audio's source when it is there; mealkit_hrtf below wraps it
    option(MEALKIT_HRTF "Build the opt-in library mealkit_hrtf when the source of Steam Audio is there" ON)
    set(MEALKIT_STEAMAUDIO_DIR ${MEALKIT_THIRD_PARTY}/steamaudio CACHE PATH "Steam Audio source for mealkit_hrtf")
    set(MKAUDIO_STEAMAUDIO_DIR "")
    if(MEALKIT_HRTF AND EXISTS ${MEALKIT_STEAMAUDIO_DIR}/core)
        set(MKAUDIO_STEAMAUDIO_DIR ${MEALKIT_STEAMAUDIO_DIR})
    endif()
    # Opus for clips: MkAudio builds mkaudio_opus (its own small Ogg reader) when it knows an Opus library; mealkit_audio_opus below wraps it
    set(MKAUDIO_OPUS_DIR ${MEALKIT_THIRD_PARTY}/opus)
    set(MKAUDIO_OPUS_TARGET mealkit_opus) # links this one instead of compiling the folder: a game with voice chat has it already
    set(MKAUDIO_BUILD_TESTS OFF)
    set(MKAUDIO_BUILD_TOOL OFF) # the authoring tool is built in the MkAudio repo
    add_subdirectory(${mealkit_mkaudio_dir} ${CMAKE_CURRENT_BINARY_DIR}/mkaudio)
    target_link_libraries(mealkit PRIVATE mkaudio)
    target_include_directories(mealkit PUBLIC $<BUILD_INTERFACE:${mealkit_mkaudio_dir}/include>)
    # Game UI: the mkui runtime (separate repo MkUI, version-pinned in third_party/mkui; stb_truetype and mkcontract are the engine's)
    # is wrapped by mealkit/ui/ (glue layer). mealkit/ui/Ui.h uses mkui value types (Action, ScreenInfo ...), so only the include path is passed on.
    # When editing together with the runtime: -DMEALKIT_MKUI_DIR=<MkUI checkout> (pull it in with tools\update_mkui.ps1 when done)
    set(MEALKIT_MKUI_DIR "" CACHE PATH "Local MkUI checkout (empty uses third_party/mkui)")
    if(MEALKIT_MKUI_DIR)
        set(mealkit_mkui_dir ${MEALKIT_MKUI_DIR})
        message(STATUS "MealKit: UI runtime from ${MEALKIT_MKUI_DIR} (local checkout)")
    else()
        set(mealkit_mkui_dir ${MEALKIT_THIRD_PARTY}/mkui)
    endif()
    set(MKUI_STB_DIR ${MEALKIT_THIRD_PARTY}/stb)
    set(MKUI_BUILD_TESTS OFF)
    add_subdirectory(${mealkit_mkui_dir} ${CMAKE_CURRENT_BINARY_DIR}/mkui)
    target_link_libraries(mealkit PRIVATE mkui)
    target_include_directories(mealkit PUBLIC $<BUILD_INTERFACE:${mealkit_mkui_dir}/include>)
    # Particle effects: the mkfx library (separate repo MkFx, version-pinned in third_party/mkfx), the .fx format and the particle update that MkFx
    # previews with. module-feedback plays effects with it (.cpp only, no public header includes it).
    # When editing together with it: -DMEALKIT_MKFX_DIR=<MkFx checkout> (pull it in with tools\update_tool.ps1 mkfx when done)
    set(MEALKIT_MKFX_DIR "" CACHE PATH "Local MkFx checkout (empty uses third_party/mkfx)")
    if(MEALKIT_MKFX_DIR)
        set(mealkit_mkfx_dir ${MEALKIT_MKFX_DIR})
        message(STATUS "MealKit: effect library from ${MEALKIT_MKFX_DIR} (local checkout)")
    else()
        set(mealkit_mkfx_dir ${MEALKIT_THIRD_PARTY}/mkfx)
    endif()
    set(MKFX_BUILD_TOOL OFF)
    add_subdirectory(${mealkit_mkfx_dir} ${CMAKE_CURRENT_BINARY_DIR}/mkfx)
    target_link_libraries(mealkit PRIVATE mkfx)
    # mkrhi and mkrender (MkRender, include folder set on the core target above): built only with a window. OBJECT libraries, so mealkit.dll
    # exports their symbols like its own (the editor calls rhi:: directly)
    set(MKRHI_BACKEND ${MEALKIT_RHI})
    set(MKRHI_VULKAN_INCLUDE_DIRS ${MEALKIT_THIRD_PARTY}/vulkan-headers/include ${MEALKIT_THIRD_PARTY}/volk ${MEALKIT_THIRD_PARTY}/vma)
    set(MKRHI_DX12_INCLUDE_DIRS ${MEALKIT_THIRD_PARTY}/d3d12ma)
    if(MEALKIT_DEBUG_UI)
        set(MKRHI_IMGUI_TARGET mealkit_imgui) # defined further down; mkrhi uses only its include folders
    endif()
    set(MKRHI_TRACY_TARGET mealkit_tracy)
    set(MKRENDER_OBJECT_LIBRARIES ON)
    set(MKRENDER_BUILD_TESTS OFF)
    set(MKRENDER_DEBUG_VIEWS ${MEALKIT_DEBUG_UI}) # the editor-only view modes (DebugView::BaseColor and later) stay out of shipping builds
    set(MKRENDER_DXC ${MEALKIT_SHADER_DXC})
    set(MKRENDER_USER_CONFIG "mealkit/render/MkRenderConfig.h")
    set(MKRENDER_USER_CONFIG_INCLUDE_DIRS ${MEALKIT_MODULE_INCLUDES})
    # mkbake (HDRI/probe/LUT baking, texture mips): BC compression only in dev builds, which create the texture cache; shipping builds only read it
    set(MKBAKE_BC ${MEALKIT_DEV_BUILD})
    set(MKBAKE_BC7ENC_DIR ${MEALKIT_THIRD_PARTY}/bc7enc)
    # ASTC for phones: dev builds make it (--cook-android, --cook-ios), a phone's own build only unpacks it where pixels are needed
    if(MEALKIT_DEV_BUILD)
        set(MKRHI_ASTC ENCODE)
    elseif(ANDROID OR IOS)
        set(MKRHI_ASTC DECODE)
    else()
        set(MKRHI_ASTC OFF)
    endif()
    set(MKRHI_ASTCENC_DIR ${MEALKIT_THIRD_PARTY}/astcenc)
    # mkterrain (MkRender's terrain/scatter editing data, used by its scene editor; the engine reads terrain through asset/Terrain.h) builds with the engine's stb
    set(MKTERRAIN_STB_DIR ${MEALKIT_THIRD_PARTY}/stb)
    add_subdirectory(${mealkit_mkrender_dir} ${CMAKE_CURRENT_BINARY_DIR}/mkrender)
    if(NOT TARGET mkrender)
        message(FATAL_ERROR "MkRender didn't build mkrender (no DXC at ${MEALKIT_SHADER_DXC})")
    endif()
    target_link_libraries(mealkit PRIVATE mkrhi mkrender mkbake)
    # Shader hot reload (render/ShaderReload.cpp): dev builds only. Rebuilds this backend's format from MkRender's shaders/ with the
    # same DXC and options as its build (MKRENDER_SHADER_DIR, MKRENDER_HOT_FLAGS come from MkRender's CMakeLists.txt)
    if(MEALKIT_DEV_BUILD)
        # WebGPU: none (its shaders also go through Tint into WGSL headers)
        if(NOT MEALKIT_RHI STREQUAL "WebGPU")
        set_source_files_properties(../modules/render/src/mealkit/render/ShaderReload.cpp PROPERTIES COMPILE_DEFINITIONS
            "MEALKIT_SHADER_HOT_RELOAD=1;MEALKIT_SHADER_SOURCE_DIR=\"${MKRENDER_SHADER_DIR}\";MEALKIT_SHADER_HOT_DIR=\"${CMAKE_CURRENT_BINARY_DIR}/shaders/hot\";MEALKIT_SHADER_DXC_PATH=\"${MEALKIT_SHADER_DXC}\";MEALKIT_SHADER_HOT_FLAGS=\"${MKRENDER_HOT_FLAGS}\"")
        endif()
    endif()
    # Disable warnings for external code implementation files
    target_include_directories(mealkit SYSTEM PRIVATE ${MEALKIT_THIRD_PARTY}/stb
                               ${MEALKIT_THIRD_PARTY}/renderdoc) # renderdoc_app.h: rhi/GpuCapture.cpp
    if(MSVC)
        set_source_files_properties(../modules/ui/src/mealkit/ui/StbImpl.cpp PROPERTIES COMPILE_OPTIONS "/W0")
    endif()
endif()

# Asset import (asset/Cooked.h): glTF reading (cgltf) and mesh optimization (meshoptimizer) only in builds that load source assets:
# dev builds, the editor, headless. The shipping exe (Export) reads cooked assets from the pack only, so those aren't linked into it
if(MEALKIT_DEV_BUILD)
    target_compile_definitions(${mealkit_core_target} PUBLIC MEALKIT_ASSET_IMPORT=1)
else()
    target_compile_definitions(${mealkit_core_target} PUBLIC MEALKIT_ASSET_IMPORT=0)
endif()
target_compile_definitions(${mealkit_core_target} PUBLIC
    MEALKIT_VERSION="${MEALKIT_VERSION}"
    MEALKIT_DOCS_URL="${MEALKIT_DOCS_URL}"
    $<$<CONFIG:Debug>:MEALKIT_DEBUG=1>)
if(WIN32)
    target_compile_definitions(${mealkit_core_target} PUBLIC NOMINMAX WIN32_LEAN_AND_MEAN UNICODE _UNICODE)
endif()
# MEALKIT_ASSERT is also on in the Editor build (editor + game DLL). It's PUBLIC so it reaches the game DLL via MealKitTargets.cmake.
if(MEALKIT_BUILD_KIND STREQUAL "Editor")
    target_compile_definitions(mealkit PUBLIC MEALKIT_ASSERTS=1)
endif()
# Live connection (cmake/MealKit.cmake MEALKIT_LIVE): dev build game exes open the server. 0 for shipping builds (Export)
# Headless builds have no mealkit target (only mealkit_core)
if(TARGET mealkit)
    if(MEALKIT_LIVE)
        target_compile_definitions(mealkit PUBLIC MEALKIT_LIVE=1)
    else()
        target_compile_definitions(mealkit PUBLIC MEALKIT_LIVE=0)
    endif()
endif()

# Floating-point determinism (docs/CODING_MODEL.md "Determinism rules"): no /fp:fast, /fp:contract, /arch:AVX2, -ffast-math.
# MSVC uses /fp:precise. clang-cl (build.bat ClangCL) defaults to precise but allows in-expression multiply-add fusion (fp-contract=on), so only that is turned off.
# Clang/GCC on Linux/macOS (headless) also use -ffp-contract=off, -fno-fast-math.
if(MSVC)
    target_compile_options(${mealkit_core_target} PUBLIC /W4 /permissive- /utf-8 /Zc:__cplusplus /GR-
        $<IF:$<CXX_COMPILER_ID:Clang>,/clang:-ffp-contract=off,/fp:precise>)
else()
    target_compile_options(${mealkit_core_target} PUBLIC -Wall -Wextra -fno-rtti -ffp-contract=off -fno-fast-math)
endif()

target_link_libraries(${mealkit_core_target} PUBLIC mealkit_tracy PRIVATE Jolt mealkit_meshopt mealkit_recast mealkit_lz4 mealkit_zstd mealkit_monocypher)
if(WIN32)
    target_link_libraries(${mealkit_core_target} PUBLIC ws2_32 shell32 ole32)
else()
    find_package(Threads REQUIRED)
    target_link_libraries(${mealkit_core_target} PUBLIC Threads::Threads)
endif()
if(ANDROID)
    target_link_libraries(${mealkit_core_target} PUBLIC log) # logcat (platform/posix/System.cpp debugOutput)
endif()
if(NOT MEALKIT_HEADLESS_ONLY)
    if(WIN32)
        target_link_libraries(mealkit PUBLIC windowscodecs uuid dwmapi comdlg32 xinput)
    elseif(EMSCRIPTEN)
        target_include_directories(mealkit PRIVATE ${MEALKIT_THIRD_PARTY}/stb) # posix/Image.cpp
    elseif(ANDROID)
        target_include_directories(mealkit PRIVATE ${MEALKIT_THIRD_PARTY}/stb ${ANDROID_NDK}/sources/android/native_app_glue)
        target_link_libraries(mealkit PUBLIC android ${CMAKE_DL_LIBS})
    elseif(IOS)
        target_include_directories(mealkit PRIVATE ${MEALKIT_THIRD_PARTY}/stb) # posix/Image.cpp
        target_link_libraries(mealkit PUBLIC "-framework UIKit" "-framework Foundation" "-framework QuartzCore" "-framework Metal" "-framework AVFoundation"
            "-framework GameController" ${CMAKE_DL_LIBS})
        set_source_files_properties(core/platform/src/mealkit/platform/ios/App.mm core/platform/src/mealkit/platform/ios/Speech.mm
            core/platform/src/mealkit/platform/ios/Window.mm core/platform/src/mealkit/platform/macos/Gamepad.mm PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
    elseif(APPLE)
        # Cocoa window (platform/macos/Window.mm); the Vulkan loader or MoltenVK is opened at runtime by volk
        target_include_directories(mealkit PRIVATE ${MEALKIT_THIRD_PARTY}/stb) # posix/Image.cpp
        target_link_libraries(mealkit PUBLIC "-framework Cocoa" "-framework QuartzCore" "-framework Metal" "-framework GameController" ${CMAKE_DL_LIBS})
        set_source_files_properties(core/platform/src/mealkit/platform/macos/Window.mm core/platform/src/mealkit/platform/macos/Gamepad.mm PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
    else()
        # X11 window (platform/linux/): Xlib, XInput2 raw motion, XRandR display modes. Ubuntu: libx11-dev libxi-dev libxrandr-dev
        find_package(X11 REQUIRED)
        if(NOT X11_Xi_FOUND OR NOT X11_Xrandr_FOUND)
            message(FATAL_ERROR "The Linux front end needs XInput2 and XRandR headers (Ubuntu: sudo apt install libxi-dev libxrandr-dev)")
        endif()
        target_link_libraries(mealkit PRIVATE X11::X11 X11::Xi X11::Xrandr ${CMAKE_DL_LIBS})
        target_include_directories(mealkit PRIVATE ${MEALKIT_THIRD_PARTY}/stb) # posix/Image.cpp
    endif()
    if(MEALKIT_RHI STREQUAL "Vulkan")
        # Built without the SDK: headers are in third_party, the loader (vulkan-1.dll) is loaded at runtime by volk
        set(MEALKIT_VULKAN_INCLUDES ${MEALKIT_THIRD_PARTY}/vulkan-headers/include ${MEALKIT_THIRD_PARTY}/volk ${MEALKIT_THIRD_PARTY}/vma)
    elseif(MEALKIT_RHI STREQUAL "DX12")
        target_link_libraries(mealkit PUBLIC d3d12 dxgi dxguid)
    endif()
endif()

# --- SimCheck: determinism rule check for the game's sim/ folder (build tool, mealkit_add_game runs it before the game code) ---
add_executable(mealkit_simcheck tools/SimCheck.cpp)
if(MSVC)
    target_compile_options(mealkit_simcheck PRIVATE /W4 /permissive- /utf-8)
else()
    target_compile_options(mealkit_simcheck PRIVATE -Wall -Wextra)
endif()
set_target_properties(mealkit_simcheck PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/tools)
if(EMSCRIPTEN) # build tools run under node (the toolchain's CMAKE_CROSSCOMPILING_EMULATOR) with the host's files
    target_link_options(mealkit_simcheck PRIVATE -sNODERAWFS=1 -sENVIRONMENT=node -sALLOW_MEMORY_GROWTH=1 -sEXIT_RUNTIME=1)
endif()

# --- LayoutCheck: project folder layout rules (Export runs it first, the editor when opening a project, tools/check_layout.ps1 forwards to it) ---
add_executable(mealkit_layoutcheck tools/LayoutCheck.cpp)
if(MSVC)
    target_compile_options(mealkit_layoutcheck PRIVATE /W4 /permissive- /utf-8)
else()
    target_compile_options(mealkit_layoutcheck PRIVATE -Wall -Wextra)
endif()
set_target_properties(mealkit_layoutcheck PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/tools)
if(EMSCRIPTEN)
    target_link_options(mealkit_layoutcheck PRIVATE -sNODERAWFS=1 -sENVIRONMENT=node -sALLOW_MEMORY_GROWTH=1 -sEXIT_RUNTIME=1)
endif()

# Pixel comparison of two PNGs (check.ps1 golden images, "Vulkan = DX12", Penpot screens; tools/compare_images.ps1 forwards to it)
add_executable(mealkit_imagecompare tools/ImageCompare.cpp)
target_include_directories(mealkit_imagecompare SYSTEM PRIVATE ${MEALKIT_THIRD_PARTY}/stb)
if(MSVC)
    target_compile_options(mealkit_imagecompare PRIVATE /W4 /permissive- /utf-8)
else()
    target_compile_options(mealkit_imagecompare PRIVATE -Wall -Wextra)
endif()
set_target_properties(mealkit_imagecompare PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/tools)
if(EMSCRIPTEN)
    target_link_options(mealkit_imagecompare PRIVATE -sNODERAWFS=1 -sENVIRONMENT=node -sALLOW_MEMORY_GROWTH=1 -sEXIT_RUNTIME=1)
endif()

# Verification server supervisor: runs <game>_headless --verify-job over recordings in a process pool (docs/IOCP_SERVER_DESIGN.md section 8)
if(TARGET mealkit)
    add_executable(mealkit_verify_server tools/VerifyServer.cpp)
    target_link_libraries(mealkit_verify_server PRIVATE mealkit)
    if(MSVC)
        target_compile_options(mealkit_verify_server PRIVATE /W4 /permissive- /utf-8)
    else()
        target_compile_options(mealkit_verify_server PRIVATE -Wall -Wextra)
    endif()
    set_target_properties(mealkit_verify_server PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/tools)
endif()

# Whether all characters in the string tables exist in the fonts (before the game build, mealkit_add_game). Windowed builds only (headless draws no text)
if(NOT MEALKIT_HEADLESS_ONLY)
    add_executable(mealkit_stringcheck tools/StringCheck.cpp)
    target_include_directories(mealkit_stringcheck SYSTEM PRIVATE ${MEALKIT_THIRD_PARTY}/stb)
    if(MSVC)
        target_compile_options(mealkit_stringcheck PRIVATE /W4 /permissive- /utf-8)
    else()
        target_compile_options(mealkit_stringcheck PRIVATE -Wall -Wextra)
    endif()
    set_target_properties(mealkit_stringcheck PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/tools)
    if(EMSCRIPTEN)
        target_link_options(mealkit_stringcheck PRIVATE -sNODERAWFS=1 -sENVIRONMENT=node -sALLOW_MEMORY_GROWTH=1 -sEXIT_RUNTIME=1)
    endif()

    # Writes mealkit_sounds.h, the names of the project's assets/sounds.events (before the game build, mealkit_add_game). Only the file reader
    # and Names.cpp of the static library end up in it
    add_executable(mealkit_soundnames tools/SoundNames.cpp)
    target_link_libraries(mealkit_soundnames PRIVATE mkaudio)
    if(MSVC)
        target_compile_options(mealkit_soundnames PRIVATE /W4 /permissive- /utf-8)
    else()
        target_compile_options(mealkit_soundnames PRIVATE -Wall -Wextra)
    endif()
    set_target_properties(mealkit_soundnames PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/tools)
    if(EMSCRIPTEN)
        target_link_options(mealkit_soundnames PRIVATE -sNODERAWFS=1 -sENVIRONMENT=node -sALLOW_MEMORY_GROWTH=1 -sEXIT_RUNTIME=1)
    endif()
endif()

if(MEALKIT_DEV_BUILD AND TARGET mealkit) # Cook.cpp is in the front end library
    target_link_libraries(mealkit PRIVATE mealkit_vorbisenc mealkit_opus) # Opus: only its encoder is called here
    target_compile_definitions(mealkit PRIVATE MEALKIT_COOK_OPUS=1)
endif()

# --- ModCook: converts a mod folder's glTF/HDR files into cooked files for --make-mod (docs/MODDING.md). Development builds only: they hold the glTF reader ---
if(MEALKIT_IS_ENGINE AND MEALKIT_DEV_BUILD AND TARGET mealkit) # the game module (Cook.cpp) is in the front end library
    add_executable(mealkit_modcook tools/ModCook.cpp)
    target_link_libraries(mealkit_modcook PRIVATE mealkit)
    if(MSVC)
        target_compile_options(mealkit_modcook PRIVATE /W4 /permissive- /utf-8)
    else()
        target_compile_options(mealkit_modcook PRIVATE -Wall -Wextra)
    endif()
endif()

# --- NavBake: a scene's navigation mesh without a built game (MkRender runs it). Next to MkEditor, whose engine library it uses; in the engine package
# (tools/package_engine.ps1). Headless builds have it for tools/ci_test.ps1, which compares it with what the samples' own exes bake ---
if(MEALKIT_IS_ENGINE AND MEALKIT_DEV_BUILD AND NOT EMSCRIPTEN AND NOT ANDROID AND NOT IOS)
    add_executable(mealkit_navbake tools/NavBake.cpp)
    target_link_libraries(mealkit_navbake PRIVATE ${mealkit_core_target})
    if(NOT WIN32)
        set_target_properties(mealkit_navbake PROPERTIES BUILD_RPATH "$ORIGIN") # the packaged libmealkit.so is beside it
    endif()
    if(MSVC)
        target_compile_options(mealkit_navbake PRIVATE /W4 /permissive- /utf-8)
    else()
        target_compile_options(mealkit_navbake PRIVATE -Wall -Wextra)
    endif()
endif()

# --- Voice chat module (opt-in: a separate library, linked by games that use voice and by mealkit_tests; modules/voice is vendored) ---
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/../modules/voice/module.txt)
    add_library(mealkit_voice STATIC ../modules/voice/src/mealkit/voice/Voice.cpp ../modules/voice/include/mealkit/voice/Voice.h)
    target_include_directories(mealkit_voice PUBLIC ../modules/voice/include)
    target_link_libraries(mealkit_voice PUBLIC ${mealkit_core_target} PRIVATE mealkit_opus)
    set_target_properties(mealkit_voice PROPERTIES POSITION_INDEPENDENT_CODE ON)
    if(TARGET mealkit) # the microphone and speaker glue needs the front end (audio engine, mkaudio)
        target_sources(mealkit_voice PRIVATE ../modules/voice/src/mealkit/voice/Device.cpp ../modules/voice/include/mealkit/voice/Device.h ../modules/voice/src/mealkit/voice/Service.cpp ../modules/voice/include/mealkit/voice/Service.h)
        target_link_libraries(mealkit_voice PUBLIC mealkit)
    endif()
endif()

# --- Directions for headphones (opt-in: a game that links mealkit_hrtf grows by about 1 MB, others by nothing). Not there without Steam Audio's source ---
# The glue file is compiled into the game, as for Opus below: linking `mealkit` here would give a game with a module selection of its own two engines
if(TARGET mealkit AND TARGET mkaudio_steam AND EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/../modules/audio/src/mealkit/audio/hrtf/Hrtf.cpp)
    set_target_properties(mkaudio_steam PROPERTIES POSITION_INDEPENDENT_CODE ON EXCLUDE_FROM_ALL ON)
    add_library(mealkit_hrtf INTERFACE)
    target_link_libraries(mealkit_hrtf INTERFACE mkaudio_steam)
    target_sources(mealkit_hrtf INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/../modules/audio/src/mealkit/audio/hrtf/Hrtf.cpp)
endif()

# --- Ogg Opus clips (opt-in: a game that links mealkit_audio_opus can ship sound events as Opus, others don't grow) ---
if(TARGET mealkit AND TARGET mkaudio_opus)
    set_target_properties(mkaudio_opus PROPERTIES POSITION_INDEPENDENT_CODE ON EXCLUDE_FROM_ALL ON)
    add_library(mealkit_audio_opus INTERFACE)
    if(NOT MEALKIT_BUILD_KIND STREQUAL "Editor") # the editor unloads the game's library, and hears the WAV files anyway
        target_link_libraries(mealkit_audio_opus INTERFACE mkaudio_opus)
        target_sources(mealkit_audio_opus INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/../modules/audio/src/mealkit/audio/opus/Register.cpp)
    endif()
endif()

# --- Script module (opt-in, docs/DECISIONS.md 2026-12-16 "Scripting": WebAssembly view scripts run by WAMR; a game links mealkit_script, as with voice) ---
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/../modules/script/module.txt AND NOT EMSCRIPTEN)
    add_subdirectory(${MEALKIT_THIRD_PARTY}/wamr ${CMAKE_CURRENT_BINARY_DIR}/wamr)
    add_library(mealkit_script STATIC ../modules/script/src/mealkit/script/Script.cpp ../modules/script/include/mealkit/script/Script.h)
    target_include_directories(mealkit_script PUBLIC ../modules/script/include)
    target_link_libraries(mealkit_script PUBLIC ${mealkit_core_target} PRIVATE mealkit_wamr)
    set_target_properties(mealkit_script PROPERTIES POSITION_INDEPENDENT_CODE ON)
    target_compile_definitions(mealkit_script PRIVATE WASM_RUNTIME_API_EXTERN=) # WAMR is static: MSVC must not import it
    if(TARGET mealkit) # the feedback glue needs the front end (feedback::Player)
        target_sources(mealkit_script PRIVATE ../modules/script/src/mealkit/script/Feedback.cpp ../modules/script/include/mealkit/script/Feedback.h)
        target_link_libraries(mealkit_script PUBLIC mealkit)
    endif()
endif()

# --- Rules module (opt-in, docs/DECISIONS.md 2027-01-01 "Rules in Luau", docs/RULES.md): game rules written in Luau, run inside the simulation.
# mealkit_add_game links it to a project that has assets/rules/main.luau (game, editor library and headless); others don't grow. Like mealkit_hrtf its
# file is compiled into the game: linking the core here would give a game with a module selection of its own two engines ---
mealkit_add_rules_library()

# --- Engine unit tests: engine repo build only (tools\check.ps1 runs them in Release and Editor builds). Uses only the core, no front end ---
# The kernel's tests are tests/Tests.cpp (with main); every module keeps its own in modules/<name>/tests/*.cpp (docs/ENGINE_MODULES.md "Tests")
# tests/SampleTests.cpp tests what the reference samples keep in headers
if(MEALKIT_IS_ENGINE)
    file(GLOB mealkit_module_tests CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/../modules/*/tests/*.cpp ${CMAKE_CURRENT_SOURCE_DIR}/../editor/tests/*.cpp)
    add_executable(mealkit_tests tests/Tests.cpp tests/SampleTests.cpp tests/TestRegistry.h ${mealkit_module_tests})
    target_include_directories(mealkit_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/tests) # TestRegistry.h for the module test files
    target_link_libraries(mealkit_tests PRIVATE ${mealkit_core_target} mealkit_opus)
    if(TARGET mealkit_script)
        target_link_libraries(mealkit_tests PRIVATE mealkit_script)
        target_compile_definitions(mealkit_tests PRIVATE MEALKIT_TEST_SCRIPT=1)
    endif()
    if(TARGET mealkit_rules)
        target_link_libraries(mealkit_tests PRIVATE mealkit_rules)
        target_compile_definitions(mealkit_tests PRIVATE MEALKIT_TEST_RULES=1)
    endif()
    if(TARGET mealkit_voice)
        target_link_libraries(mealkit_tests PRIVATE mealkit_voice)
        target_compile_definitions(mealkit_tests PRIVATE MEALKIT_TEST_VOICE=1)
    endif()
    if(TARGET mealkit_hrtf)
        target_link_libraries(mealkit_tests PRIVATE mealkit_hrtf)
        target_compile_definitions(mealkit_tests PRIVATE MEALKIT_TEST_HRTF=1)
    endif()
    if(TARGET mealkit_audio_opus AND NOT MEALKIT_HEADLESS_ONLY AND NOT MEALKIT_BUILD_KIND STREQUAL "Editor")
        target_link_libraries(mealkit_tests PRIVATE mealkit_audio_opus)
        target_compile_definitions(mealkit_tests PRIVATE MEALKIT_TEST_OPUS=1)
    endif()
    mealkit_device_path(mealkit_tests_engine_dir "${MEALKIT_ENGINE_DIR}" engine)
    target_compile_definitions(mealkit_tests PRIVATE MEALKIT_ENGINE_DIR="${mealkit_tests_engine_dir}") # Penpot plugin expected files
    if(NOT MEALKIT_HEADLESS_ONLY AND NOT MEALKIT_BUILD_KIND STREQUAL "Editor")
        target_link_libraries(mealkit_tests PRIVATE mealkit) # game screen UI layout tests (no window)
        target_compile_definitions(mealkit_tests PRIVATE MEALKIT_TEST_UI=1 MEALKIT_TEST_FRONT=1)
    elseif(MEALKIT_BUILD_KIND STREQUAL "Editor")
        target_link_libraries(mealkit_tests PRIVATE mkui) # mealkit.dll exports only engine objects; the tests call mkui (Source.h) directly
        target_compile_definitions(mealkit_tests PRIVATE MEALKIT_TEST_UI=1 MEALKIT_TEST_FRONT=1)
    endif()

    # Broken files into the readers (tests/FuzzTests.cpp): mealkit_fuzz, --fuzz-seconds 600 for a longer run
    add_executable(mealkit_fuzz tests/FuzzTests.cpp)
    target_link_libraries(mealkit_fuzz PRIVATE ${mealkit_core_target} mkcontract)
    if(TARGET mealkit) # the .feedback reader is front end, like feedback::Player
        target_link_libraries(mealkit_fuzz PRIVATE mealkit)
        target_compile_definitions(mealkit_fuzz PRIVATE MEALKIT_FUZZ_FRONT=1)
    endif()
endif()


# --- Module selections (docs/ENGINE_MODULES.md "Module selection and versions") ---
# The libraries above have every module at the locked version. A project's other selection (cmake/MealKit.cmake mealkit_project_engine)
# is the same library built again: without the left-out modules' sources and with MEALKIT_HAS_<NAME>=0, and with pinned modules taken
# from their fetched folder (the same file list; .cpp files new at the top of that version's src/mealkit/<name>/ are added, missing ones
# dropped). mealkit_core_<key> / mealkit_<key>, made only for selections a project in this build uses, at the end of configuration.
function(mealkit_engine_variant base key)
    set(variant ${base}_${key})
    if(TARGET ${variant})
        return()
    endif()
    get_property(without GLOBAL PROPERTY MEALKIT_SEL_${key}_WITHOUT)
    get_property(overrides GLOBAL PROPERTY MEALKIT_SEL_${key}_OVERRIDES)
    get_target_property(sources ${base} SOURCES)
    set(kept "")
    foreach(src ${sources})
        set(drop OFF)
        foreach(m ${without})
            if(src MATCHES "/modules/${m}/")
                set(drop ON)
            endif()
        endforeach()
        if(NOT drop)
            list(APPEND kept ${src})
        endif()
    endforeach()
    foreach(o ${overrides})
        string(REPLACE "=" ";" parts "${o}")
        list(GET parts 0 m)
        list(GET parts 1 dir)
        set(mapped "")
        foreach(src ${kept})
            if(src MATCHES "/modules/${m}/(.+)$")
                set(file "${dir}/${CMAKE_MATCH_1}")
                if(EXISTS "${file}")
                    list(APPEND mapped "${file}")
                    # What the build sets on that one file (ShaderReload.cpp: the shader compiler, without which an export can't cook surface shaders)
                    foreach(prop COMPILE_DEFINITIONS COMPILE_OPTIONS SKIP_PRECOMPILE_HEADERS)
                        get_source_file_property(value "${src}" ${prop})
                        if(value)
                            set_source_files_properties("${file}" PROPERTIES ${prop} "${value}")
                        endif()
                    endforeach()
                endif()
            else()
                list(APPEND mapped "${src}")
            endif()
        endforeach()
        # Files the engine lists for this module anywhere (both libraries), and which library takes new ones: the core when it has the module
        get_target_property(core_sources mealkit_core SOURCES)
        set(all_sources ${core_sources})
        if(TARGET mealkit) # a file the front library lists is not new for the core either
            get_target_property(front_sources mealkit SOURCES)
            list(APPEND all_sources ${front_sources})
        endif()
        set(core_has OFF)
        foreach(src ${core_sources})
            if(src MATCHES "/modules/${m}/")
                set(core_has ON)
            endif()
        endforeach()
        set(takes_new OFF)
        if((base STREQUAL "mealkit_core" AND core_has) OR (NOT base STREQUAL "mealkit_core" AND NOT core_has))
            set(takes_new ON)
        endif()
        file(GLOB top "${dir}/src/mealkit/${m}/*.cpp")
        foreach(f ${top})
            get_filename_component(fname "${f}" NAME)
            set(listed OFF)
            foreach(src ${all_sources})
                if(src MATCHES "/modules/${m}/src/mealkit/${m}/${fname}$")
                    set(listed ON)
                endif()
            endforeach()
            # Not new when the engine's copy has it too: left unlisted by this build's options (debug UI off)
            if(NOT listed AND takes_new AND NOT EXISTS "${MEALKIT_ENGINE_DIR}/modules/${m}/src/mealkit/${m}/${fname}")
                list(APPEND mapped "${f}")
            endif()
        endforeach()
        set(kept ${mapped})
    endforeach()
    add_library(${variant} STATIC ${kept})
    foreach(prop INCLUDE_DIRECTORIES COMPILE_DEFINITIONS COMPILE_OPTIONS COMPILE_FEATURES LINK_LIBRARIES PRECOMPILE_HEADERS
                 INTERFACE_INCLUDE_DIRECTORIES INTERFACE_SYSTEM_INCLUDE_DIRECTORIES INTERFACE_COMPILE_DEFINITIONS
                 INTERFACE_COMPILE_OPTIONS INTERFACE_LINK_LIBRARIES INTERFACE_LINK_OPTIONS MSVC_RUNTIME_LIBRARY CXX_STANDARD)
        get_target_property(value ${base} ${prop})
        if(value)
            foreach(m ${without})
                string(TOUPPER ${m} upper)
                string(REPLACE "-" "_" upper ${upper})
                string(REPLACE "MEALKIT_HAS_${upper}=1" "MEALKIT_HAS_${upper}=0" value "${value}")
            endforeach()
            foreach(o ${overrides})
                string(REPLACE "=" ";" parts "${o}")
                list(GET parts 0 m)
                list(GET parts 1 dir)
                string(REPLACE "${MEALKIT_ENGINE_DIR}/modules/${m}/" "${dir}/" value "${value}")
            endforeach()
            list(TRANSFORM value REPLACE "^mealkit_core$" "mealkit_core_${key}")
            list(TRANSFORM value REPLACE "^[$]<LINK_ONLY:mealkit_core>$" "$<LINK_ONLY:mealkit_core_${key}>")
            set_property(TARGET ${variant} PROPERTY ${prop} "${value}")
        endif()
    endforeach()
endfunction()
if(NOT MEALKIT_BUILD_KIND STREQUAL "Editor")
    foreach(key ${MEALKIT_VARIANTS_USED})
        mealkit_engine_variant(mealkit_core ${key})
    endforeach()
endif()
# A game project with a module selection of its own links its variant. The complete engine beside it, and what links that, is compiled only
# when the game asks for it (mealkit_voice, mealkit_script) or by name (--target mealkit_verify_server)
if(MEALKIT_VARIANTS_USED AND NOT MEALKIT_IS_ENGINE AND NOT MEALKIT_BUILD_KIND STREQUAL "Editor")
    foreach(t mealkit_core mealkit mealkit_voice mealkit_script mealkit_wamr mealkit_verify_server)
        if(TARGET ${t})
            set_target_properties(${t} PROPERTIES EXCLUDE_FROM_ALL ON)
        endif()
    endforeach()
endif()

if(MEALKIT_HEADLESS_ONLY)
    return() # Linux/macOS: headless only (online services/editor in stage 5)
endif()

# --- Online services (mealkit/online/): one backend per build. Headless doesn't use it ---
# Backend choice: MEALKIT_ONLINE = Auto | Steam | EOS | None. Auto picks EOS if the project has its own third_party/eos/credentials.txt, then Steam if the Steam SDK is present, then EOS.
# Crossplay build: -DMEALKIT_ONLINE=EOS (build.bat EOS). If the Steam SDK is also present, it logs into EOS with the Steam account
set(MEALKIT_ONLINE "Auto" CACHE STRING "Online backend: Auto, Steam, EOS, None")
set_property(CACHE MEALKIT_ONLINE PROPERTY STRINGS Auto Steam EOS None)
# third_party/ here is the game project's, then the engine's (cmake/MealKitLibs.cmake mealkit_sdk_path)
# Steamworks (optional): usable when the SDK is extracted to third_party/steamworks/sdk
mealkit_sdk_path(MEALKIT_STEAMWORKS_SDK steamworks/sdk)
# EOS (optional): the SDK's SDK folder contents in third_party/eos/sdk, and the five Epic Developer Portal values in third_party/eos/credentials.txt
mealkit_sdk_path(MEALKIT_EOS_SDK eos/sdk)
mealkit_sdk_path(MEALKIT_EOS_CREDENTIALS eos/credentials.txt)
# Steam's import library (link) and runtime library (copied beside the game executable) per OS
if(WIN32)
    set(MEALKIT_STEAM_LIB ${MEALKIT_STEAMWORKS_SDK}/redistributable_bin/win64/steam_api64.lib)
    set(MEALKIT_STEAM_RUNTIME ${MEALKIT_STEAMWORKS_SDK}/redistributable_bin/win64/steam_api64.dll)
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    set(MEALKIT_STEAM_LIB ${MEALKIT_STEAMWORKS_SDK}/redistributable_bin/linux64/libsteam_api.so)
    set(MEALKIT_STEAM_RUNTIME ${MEALKIT_STEAM_LIB})
else()
    set(MEALKIT_STEAM_LIB "")
    set(MEALKIT_STEAM_RUNTIME "")
endif()
set(mealkit_has_steam OFF)
set(mealkit_has_eos OFF)
if(MEALKIT_STEAM_LIB AND EXISTS "${MEALKIT_STEAMWORKS_SDK}/public/steam/steam_api.h" AND EXISTS "${MEALKIT_STEAM_LIB}")
    set(mealkit_has_steam ON)
endif()
# The same for EOS: on Linux the shared library is both. Quoted paths: an empty one (macOS, web, Android) would leave if() without an argument
if(WIN32)
    set(MEALKIT_EOS_LIB ${MEALKIT_EOS_SDK}/Lib/EOSSDK-Win64-Shipping.lib)
    set(MEALKIT_EOS_RUNTIME ${MEALKIT_EOS_SDK}/Bin/EOSSDK-Win64-Shipping.dll)
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|AMD64")
    set(MEALKIT_EOS_LIB ${MEALKIT_EOS_SDK}/Bin/libEOSSDK-Linux-Shipping.so)
    set(MEALKIT_EOS_RUNTIME ${MEALKIT_EOS_LIB})
else()
    set(MEALKIT_EOS_LIB "")
    set(MEALKIT_EOS_RUNTIME "")
endif()
if(MEALKIT_EOS_LIB AND EXISTS "${MEALKIT_EOS_SDK}/Include/eos_sdk.h" AND EXISTS "${MEALKIT_EOS_LIB}" AND EXISTS "${MEALKIT_EOS_CREDENTIALS}")
    set(mealkit_has_eos ON)
elseif(MEALKIT_EOS_LIB AND "online-eos" IN_LIST MEALKIT_SELECTED_MODULES AND (EXISTS "${MEALKIT_EOS_SDK}" OR EXISTS "${MEALKIT_EOS_CREDENTIALS}"))
    foreach(file "${MEALKIT_EOS_SDK}/Include/eos_sdk.h" "${MEALKIT_EOS_LIB}" "${MEALKIT_EOS_CREDENTIALS}")
        if(NOT EXISTS "${file}")
            message(WARNING "Epic Online Services is set up only in part and stays off: ${file} is missing")
        endif()
    endforeach()
endif()
# A backend only when a project in this build has its module (online-steam, online-eos): a game without them gets no SDK, DLL or steam_appid.txt
if(NOT "online-steam" IN_LIST MEALKIT_SELECTED_MODULES)
    set(mealkit_has_steam OFF)
endif()
if(NOT "online-eos" IN_LIST MEALKIT_SELECTED_MODULES)
    set(mealkit_has_eos OFF)
endif()
set(mealkit_online None)
# The editor build doesn't use an online backend (multiplayer testing is done with the shipping exe)
if(NOT MEALKIT_BUILD_KIND STREQUAL "Editor")
    if(MEALKIT_ONLINE STREQUAL "Auto")
        # A project with its own Epic credentials wants Epic, also where a Steamworks SDK is found
        if(mealkit_has_eos AND NOT MEALKIT_IS_ENGINE AND MEALKIT_EOS_CREDENTIALS STREQUAL "${CMAKE_SOURCE_DIR}/third_party/eos/credentials.txt")
            set(mealkit_online EOS)
        elseif(mealkit_has_steam)
            set(mealkit_online Steam)
        elseif(mealkit_has_eos)
            set(mealkit_online EOS)
        endif()
    elseif(MEALKIT_ONLINE STREQUAL "Steam" OR MEALKIT_ONLINE STREQUAL "EOS")
        string(TOLOWER ${MEALKIT_ONLINE} mealkit_online_lower)
        if(NOT mealkit_has_${mealkit_online_lower})
            message(FATAL_ERROR "MEALKIT_ONLINE=${MEALKIT_ONLINE} but its SDK (or third_party/eos/credentials.txt) is missing")
        endif()
        set(mealkit_online ${MEALKIT_ONLINE})
    endif()
endif()
set(MEALKIT_STEAM_DLL "" CACHE INTERNAL "")
set(MEALKIT_EOS_DLL "" CACHE INTERNAL "")
# Achievements, stats and leaderboards: the local progress file and rules every backend shares
target_sources(mealkit PRIVATE ../modules/online/src/mealkit/online/OnlineProgress.cpp)
if(mealkit_online STREQUAL "Steam")
    message(STATUS "MealKit: online backend Steam - Steam lobbies and relay networking enabled")
    target_sources(mealkit PRIVATE ../modules/online-steam/src/mealkit/online/OnlineSteam.cpp)
    target_include_directories(mealkit SYSTEM PRIVATE ${MEALKIT_STEAMWORKS_SDK}/public)
    target_link_libraries(mealkit PUBLIC ${MEALKIT_STEAM_LIB})
    target_compile_definitions(mealkit PUBLIC MEALKIT_STEAM=1)
    if(WIN32)
        # Loaded at the first call, not at process start: without the DLL the game runs without Steam (OnlineSteam.cpp steamLibraryPresent)
        target_link_libraries(mealkit PUBLIC delayimp)
        target_link_options(mealkit PUBLIC /DELAYLOAD:steam_api64.dll)
        target_compile_definitions(mealkit PRIVATE MEALKIT_STEAM_DELAY_DLL="steam_api64.dll")
    else()
        target_link_options(mealkit PUBLIC "LINKER:-rpath,$ORIGIN") # libsteam_api.so sits beside the executable
    endif()
    # Copied next to the game executable (mealkit_add_game). steam_appid.txt is also made there.
    set(MEALKIT_STEAM_DLL ${MEALKIT_STEAM_RUNTIME} CACHE INTERNAL "")
elseif(mealkit_online STREQUAL "EOS")
    message(STATUS "MealKit: online backend EOS - EOS lobbies and P2P relay enabled")
    # credentials.txt ("name: value" lines) ??EosCredentials.h in the build folder. Never goes into the repo
    file(STRINGS ${MEALKIT_EOS_CREDENTIALS} mealkit_eos_lines)
    foreach(key ProductId SandboxId DeploymentId ClientId ClientSecret)
        set(EOS_${key} "")
        foreach(line ${mealkit_eos_lines})
            if(line MATCHES "^[ 	]*${key}[ 	]*[:=][ 	]*([^, 	]+)")
                set(EOS_${key} ${CMAKE_MATCH_1})
            endif()
        endforeach()
        if(EOS_${key} STREQUAL "")
            message(FATAL_ERROR "${MEALKIT_EOS_CREDENTIALS} has no '${key}: <value>' line")
        endif()
    endforeach()
    configure_file(../modules/online-eos/src/mealkit/online/EosCredentials.h.in ${CMAKE_CURRENT_BINARY_DIR}/generated/EosCredentials.h @ONLY)
    target_sources(mealkit PRIVATE ../modules/online-eos/src/mealkit/online/OnlineEOS.cpp)
    target_include_directories(mealkit SYSTEM PRIVATE ${MEALKIT_EOS_SDK}/Include ${CMAKE_CURRENT_BINARY_DIR}/generated)
    target_link_libraries(mealkit PUBLIC ${MEALKIT_EOS_LIB})
    if(NOT WIN32)
        target_link_options(mealkit PUBLIC "LINKER:-rpath,$ORIGIN") # the SDK's library sits beside the executable
    endif()
    target_compile_definitions(mealkit PUBLIC MEALKIT_EOS=1)
    set(MEALKIT_EOS_DLL ${MEALKIT_EOS_RUNTIME} CACHE INTERNAL "")
    # If the Steam SDK is also present: EOS login with the Steam account + Steam friend invites (carrying the lobby code). Match transport is EOS only
    if(mealkit_has_steam)
        message(STATUS "MealKit: Steamworks SDK found - EOS logs in with the Steam account, invites go through Steam")
        target_include_directories(mealkit SYSTEM PRIVATE ${MEALKIT_STEAMWORKS_SDK}/public)
        target_link_libraries(mealkit PUBLIC ${MEALKIT_STEAM_LIB})
        target_compile_definitions(mealkit PUBLIC MEALKIT_EOS_STEAM=1)
        set(MEALKIT_STEAM_DLL ${MEALKIT_STEAM_RUNTIME} CACHE INTERNAL "")
    endif()
else()
    if(NOT MEALKIT_BUILD_KIND STREQUAL "Editor")
        message(STATUS "MealKit: no online backend (no online-steam/online-eos module selected, or no SDK in third_party/steamworks/sdk, third_party/eos/sdk)")
    endif()
    target_sources(mealkit PRIVATE ../modules/online/src/mealkit/online/OnlineNone.cpp)
endif()

# Workshop (online/Workshop.h): the Steam backend has its own; every other build answers "nothing subscribed"
if(NOT mealkit_online STREQUAL "Steam")
    target_sources(mealkit PRIVATE ../modules/online/src/mealkit/online/OnlineWorkshopNone.cpp)
endif()

# --- Dear ImGui (MEALKIT_DEBUG_UI): built into the engine library ---
# In the Editor build it's inside mealkit.dll (also in the export def), so the editor and game DLL share one ImGui and one context.
# In the Game build it goes into static mealkit and is used by the dev exe's debug overlay. ImGuizmo is editor only.
if(MEALKIT_DEBUG_UI)
    set(mealkit_imgui_sources
        ${MEALKIT_THIRD_PARTY}/imgui/imgui.cpp
        ${MEALKIT_THIRD_PARTY}/imgui/imgui_draw.cpp
        ${MEALKIT_THIRD_PARTY}/imgui/imgui_tables.cpp
        ${MEALKIT_THIRD_PARTY}/imgui/imgui_widgets.cpp)
    if(WIN32)
        list(APPEND mealkit_imgui_sources ${MEALKIT_THIRD_PARTY}/imgui/backends/imgui_impl_win32.cpp) # Linux: platform/linux/ImGuiPlatform.cpp
    endif()
    set(mealkit_imgui_includes ${MEALKIT_THIRD_PARTY}/imgui ${MEALKIT_THIRD_PARTY}/imgui/backends)
    if(MEALKIT_RHI STREQUAL "Vulkan")
        list(APPEND mealkit_imgui_sources ${MEALKIT_THIRD_PARTY}/imgui/backends/imgui_impl_vulkan.cpp)
    elseif(MEALKIT_RHI STREQUAL "DX12")
        list(APPEND mealkit_imgui_sources ${MEALKIT_THIRD_PARTY}/imgui/backends/imgui_impl_dx12.cpp)
    endif() # WebGPU: mkrhi draws ImGui itself (MkRender WgpuImGui.cpp)
    if(MEALKIT_BUILD_KIND STREQUAL "Editor")
        list(APPEND mealkit_imgui_sources ${MEALKIT_THIRD_PARTY}/imguizmo/ImGuizmo.cpp)
        list(APPEND mealkit_imgui_includes ${MEALKIT_THIRD_PARTY}/imguizmo)
    endif()
    # External code is compiled separately from engine warnings/options (/W4, UNICODE) (OBJECT library ??only object files into the engine target)
    add_library(mealkit_imgui OBJECT ${mealkit_imgui_sources})
    target_include_directories(mealkit_imgui PUBLIC ${mealkit_imgui_includes})
    target_compile_definitions(mealkit_imgui PRIVATE IMGUI_IMPL_WIN32_DISABLE_GAMEPAD NOMINMAX WIN32_LEAN_AND_MEAN)
    if(MEALKIT_RHI STREQUAL "Vulkan")
        target_include_directories(mealkit_imgui SYSTEM PRIVATE ${MEALKIT_VULKAN_INCLUDES})
        target_compile_definitions(mealkit_imgui PRIVATE IMGUI_IMPL_VULKAN_USE_VOLK VK_NO_PROTOTYPES $<$<BOOL:${WIN32}>:VK_USE_PLATFORM_WIN32_KHR>)
    endif()
    if(MSVC)
        target_compile_options(mealkit_imgui PRIVATE /W0 /utf-8)
    else()
        target_compile_options(mealkit_imgui PRIVATE -w)
    endif()
    target_sources(mealkit PRIVATE $<TARGET_OBJECTS:mealkit_imgui>)
    add_dependencies(mealkit mealkit_imgui)
    # MkKit's object files go into the engine library like Dear ImGui's, so the editor, the debug overlay and the kit share
    # one context and one language. mkkit_strings and mkkit_core only: nothing of the kit that needs SDL
    add_library(mealkit_imgui_headers INTERFACE)
    target_include_directories(mealkit_imgui_headers INTERFACE ${mealkit_imgui_includes})
    set(MKKIT_IMGUI_TARGET mealkit_imgui_headers)
    set(MKKIT_LIBRARY_TYPE OBJECT)
    set(MKKIT_BUILD_TESTS OFF)
    add_subdirectory(${mealkit_mkkit_dir} ${CMAKE_CURRENT_BINARY_DIR}/mkkit EXCLUDE_FROM_ALL)
    target_sources(mealkit PRIVATE $<TARGET_OBJECTS:mkkit_strings> $<TARGET_OBJECTS:mkkit_core>)
    add_dependencies(mealkit mkkit_strings mkkit_core)
    target_include_directories(mealkit SYSTEM PUBLIC ${mealkit_imgui_includes})
    target_compile_definitions(mealkit PUBLIC MEALKIT_DEBUG_UI=1 IMGUI_IMPL_WIN32_DISABLE_GAMEPAD)
    if(MEALKIT_RHI STREQUAL "DX12")
        target_link_libraries(mealkit PUBLIC d3dcompiler) # shaders for the ImGui DX12 backend
    endif()
endif()

if(NOT MEALKIT_BUILD_KIND STREQUAL "Editor")
    foreach(key ${MEALKIT_VARIANTS_USED})
        mealkit_engine_variant(mealkit ${key})
    endforeach()
endif()

# --- MkEditor (Editor build): ../editor/CMakeLists.txt. Not in the shipping exe ---
if(MEALKIT_BUILD_KIND STREQUAL "Editor")
    add_subdirectory(${MEALKIT_ENGINE_DIR}/editor ${CMAKE_BINARY_DIR}/editor)

    # Included by a game project's editor build: mealkit.dll import library, header paths, compile options, SimCheck
    export(TARGETS mealkit mealkit_tracy mealkit_simcheck mealkit_stringcheck mealkit_soundnames mealkit_layoutcheck FILE ${CMAKE_BINARY_DIR}/MealKitTargets.cmake)
endif()
