# Steam Audio, only for its HRTF (directions on headphones): one static library, mkaudio_phonon. MkAudio's mkaudio_steam and through it mealkit_hrtf use it;
# a game that doesn't link mealkit_hrtf neither compiles nor ships any of it. README.md says what was left out.
#   target_link_libraries(x PRIVATE mkaudio_phonon)   then #include <phonon.h>
cmake_minimum_required(VERSION 3.25)
enable_language(C)

# --- The C libraries it needs. Z_PREFIX: zlib's functions become z_..., so a game with a zlib of its own has no name twice ---
file(GLOB phonon_c_sources CONFIGURE_DEPENDS deps/libmysofa/hdf/*.c deps/libmysofa/hrtf/*.c deps/libmysofa/resampler/*.c deps/zlib/*.c)
add_library(mkaudio_phonon_deps STATIC EXCLUDE_FROM_ALL ${phonon_c_sources} deps/pffft/pffft.c deps/pffft/pffft_common.c)
target_include_directories(mkaudio_phonon_deps SYSTEM PUBLIC deps/pffft deps/libmysofa/hrtf ours/libmysofa deps/zlib)
target_compile_definitions(mkaudio_phonon_deps PRIVATE Z_PREFIX _USE_MATH_DEFINES PFFFT_SCALVEC_ENABLED=1 PFFFT_ENABLE_NEON=1) # NEON: nothing on x86
set_target_properties(mkaudio_phonon_deps PROPERTIES C_STANDARD 11 C_EXTENSIONS ON)

# --- Steam Audio: plain C++ with SSE2 or NEON. No IPP, Embree, OpenCL, AVX ---
file(GLOB phonon_sources CONFIGURE_DEPENDS core/*.cpp)
add_library(mkaudio_phonon STATIC EXCLUDE_FROM_ALL ${phonon_sources} core/sh/spherical_harmonics.cc ours/Table.cpp)
target_include_directories(mkaudio_phonon SYSTEM PUBLIC ours/include generated PRIVATE deps/flatbuffers)
target_link_libraries(mkaudio_phonon PRIVATE mkaudio_phonon_deps)
# Valve's sources don't include what they use; they count on this. CMAKE_DISABLE_PRECOMPILE_HEADERS (sccache on CI) would drop it without a word
if(CMAKE_DISABLE_PRECOMPILE_HEADERS)
    if(MSVC)
        set(phonon_pch "/FI${CMAKE_CURRENT_SOURCE_DIR}/ours/Pch.h")
    else()
        set(phonon_pch "SHELL:-include \"${CMAKE_CURRENT_SOURCE_DIR}/ours/Pch.h\"")
    endif()
    target_compile_options(mkaudio_phonon PRIVATE "${phonon_pch}")
else()
    target_precompile_headers(mkaudio_phonon PRIVATE ours/Pch.h)
endif()
set_target_properties(mkaudio_phonon PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS ON) # 17: with 14 flatbuffers takes absl::string_view where absl is installed, and that needs 17
set_source_files_properties(ours/Table.cpp PROPERTIES SKIP_PRECOMPILE_HEADERS ON)
if(WIN32)
    target_compile_definitions(mkaudio_phonon PRIVATE WIN32 WINDOWS UNICODE _UNICODE _CRT_SECURE_NO_WARNINGS WIN32_LEAN_AND_MEAN NOMINMAX _DISABLE_EXTENDED_ALIGNED_STORAGE)
    target_compile_definitions(mkaudio_phonon_deps PRIVATE _CRT_SECURE_NO_WARNINGS)
elseif(ANDROID)
    target_link_libraries(mkaudio_phonon PRIVATE log)
elseif(UNIX AND NOT APPLE AND NOT EMSCRIPTEN)
    target_link_libraries(mkaudio_phonon PRIVATE m dl pthread)
endif()

if(EMSCRIPTEN) # as in Valve's build: the byte order header knows Emscripten only as Linux, and PFFFT takes its NEON code (which becomes SIMD128) only on ARM
    set_source_files_properties(deps/libmysofa/hrtf/reader.c PROPERTIES COMPILE_DEFINITIONS __linux__=1)
    set_source_files_properties(deps/pffft/pffft.c PROPERTIES COMPILE_DEFINITIONS __arm__=1)
endif()

foreach(lib mkaudio_phonon mkaudio_phonon_deps)
    set_target_properties(${lib} PROPERTIES POSITION_INDEPENDENT_CODE ON C_VISIBILITY_PRESET hidden CXX_VISIBILITY_PRESET hidden)
    if(MSVC)
        target_compile_options(${lib} PRIVATE /W0)
        if(lib STREQUAL "mkaudio_phonon")
            target_compile_options(${lib} PRIVATE /EHsc) # errors inside are C++ exceptions; none crosses the C functions
        endif()
    else()
        target_compile_options(${lib} PRIVATE -w -ffunction-sections -fdata-sections) # the linker drops what the HRTF doesn't reach
    endif()
    if(EMSCRIPTEN)
        target_compile_options(${lib} PRIVATE -msimd128 -mfpu=neon) # as in Valve's build for the web
    endif()
endforeach()
