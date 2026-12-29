# Generate the build info (mealkit_add_game calls this every build): cmake -DOUT=<header> -DOUT_SOURCE=<.cpp> -DLIST=... -DPROJECT_FILE=... -DPROJECT_DIR=... -DENGINE_DIR=... -P BuildInfo.cmake
#   MEALKIT_BUILD_GAME_VERSION  version from mealkit.project
#   MEALKIT_BUILD_COMMIT        git commit of the project folder (short hash, + at the end if files are modified)
#   MEALKIT_BUILD_PROJECT_DIR   project folder for dev builds (DEV_PROJECT_DIR), empty for shipping builds
#   MEALKIT_BUILD_SIM_VERSION   simulation version: game version + hash of the sources that touch the simulation (files in LIST).
#                               Line endings are normalized to LF and paths hashed relative, so the same source gives the same value across OSes/compilers (crossplay).
# The values go into OUT_SOURCE; OUT only declares them. A file whose content is the same is not rewritten (to avoid recompiling).
file(STRINGS "${LIST}" files ENCODING UTF-8)

set(version "0.1.0")
if(EXISTS "${PROJECT_FILE}")
    file(STRINGS "${PROJECT_FILE}" version_lines REGEX "^[ \t]*version([ \t=]|$)" ENCODING UTF-8)
    foreach(line IN LISTS version_lines)
        string(REGEX REPLACE "^[ \t]*version[ \t]*=?[ \t]*" "" line "${line}")
        string(STRIP "${line}" line)
        if(line)
            set(version "${line}")
        endif()
    endforeach()
endif()

set(digest "version ${version}\n")
foreach(f IN LISTS files)
    if(NOT EXISTS "${f}")
        continue()
    endif()
    file(READ "${f}" content)
    string(REPLACE "\r" "" content "${content}")
    string(SHA1 h "${content}")
    set(rel "${f}")
    string(REPLACE "${PROJECT_DIR}/" "project/" rel "${rel}")
    string(REPLACE "${ENGINE_DIR}/" "engine/" rel "${rel}")
    string(APPEND digest "${rel} ${h}\n")
endforeach()
string(SHA1 sim "${digest}")
string(SUBSTRING "${sim}" 0 16 sim)

set(commit "local") # no git, or nothing committed yet: menus show it as "v0.1.0 (local)"
find_package(Git QUIET)
if(GIT_FOUND)
    execute_process(COMMAND "${GIT_EXECUTABLE}" rev-parse --short HEAD WORKING_DIRECTORY "${PROJECT_DIR}"
        OUTPUT_VARIABLE git_out RESULT_VARIABLE git_result OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
    if(git_result EQUAL 0 AND git_out)
        set(commit "${git_out}")
        execute_process(COMMAND "${GIT_EXECUTABLE}" status --porcelain --untracked-files=no WORKING_DIRECTORY "${PROJECT_DIR}"
            OUTPUT_VARIABLE git_dirty ERROR_QUIET)
        if(git_dirty)
            string(APPEND commit "+")
        endif()
    endif()
endif()

# The header never changes: it names constants that OUT_SOURCE defines. The header reaches every game file through the game PCH
# (GameInstance.h -> BuildInfo.h), so values written into it rebuilt the whole game after every commit or sim/ edit; now only OUT_SOURCE recompiles.
# Hidden visibility: several game libraries are loaded into the editor at once, and each must see its own values, not the first one loaded.
set(header "// Generated file (cmake/BuildInfo.cmake). Don't edit. The values are in mealkit_build_info.cpp.\n#pragma once\n#if defined(_WIN32)\n#define MEALKIT_BUILD_INFO_LOCAL\n#else\n#define MEALKIT_BUILD_INFO_LOCAL __attribute__((visibility(\"hidden\")))\n#endif\nnamespace mealkit_build_info {\nMEALKIT_BUILD_INFO_LOCAL extern const unsigned long long simVersion;\nMEALKIT_BUILD_INFO_LOCAL extern const char gameVersion[];\nMEALKIT_BUILD_INFO_LOCAL extern const char commit[];\nMEALKIT_BUILD_INFO_LOCAL extern const char projectDir[];\n} // namespace mealkit_build_info\n#define MEALKIT_BUILD_GAME_VERSION ::mealkit_build_info::gameVersion\n#define MEALKIT_BUILD_COMMIT ::mealkit_build_info::commit\n#define MEALKIT_BUILD_SIM_VERSION ::mealkit_build_info::simVersion\n#define MEALKIT_BUILD_PROJECT_DIR ::mealkit_build_info::projectDir\n")
# The SIM_VERSION comment line is what tools/check.ps1 reads for the determinism key.
set(source "// Generated file (cmake/BuildInfo.cmake, every build). Don't edit.\n// MEALKIT_BUILD_SIM_VERSION 0x${sim}ull\n#include \"mealkit_build_info.h\"\nnamespace mealkit_build_info {\nextern const unsigned long long simVersion = 0x${sim}ull;\nextern const char gameVersion[] = \"${version}\";\nextern const char commit[] = \"${commit}\";\nextern const char projectDir[] = \"${DEV_PROJECT_DIR}\";\n} // namespace mealkit_build_info\n")
foreach(pair "OUT;header" "OUT_SOURCE;source")
    list(GET pair 0 path_var)
    list(GET pair 1 text_var)
    set(old "")
    if(EXISTS "${${path_var}}")
        file(READ "${${path_var}}" old)
    endif()
    if(NOT old STREQUAL "${${text_var}}")
        file(WRITE "${${path_var}}" "${${text_var}}")
    endif()
endforeach()
