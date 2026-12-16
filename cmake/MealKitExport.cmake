# Build the shipping folder (run by the game_export target via cmake -P).
# Input: WEB_WORKLET (browser build with the AudioWorklet: more scripts and a _headers file), WEB (browser: GAME_EXE is <name>.html with .js and .wasm beside it), ANDROID (GAME_EXE is lib<name>.so; the folder is then
# packed into export/android/<name>.apk by AndroidApk.cmake with GAME_NAME, ANDROID_SDK, ANDROID_JDK, ANDROID_MIN_SDK, ENGINE_DIR), GAME_EXE, PACK (cooked by <game>.exe --cook, game/Cook.h), PROJECT_FILE, ENGINE_VERSION, OUT_DIR, STEAM_DLL/EOS_DLL (empty if absent), STEAM_APP_ID, NOTICES (merged notices)
foreach(var GAME_EXE PACK PROJECT_FILE OUT_DIR NOTICES)
    if(NOT ${var})
        message(FATAL_ERROR "MealKitExport: ${var} is not set")
    endif()
endforeach()

# Report the executable size (no limit; tools/size_report.ps1 shows what takes the space)
get_filename_component(game_dir "${GAME_EXE}" DIRECTORY)
get_filename_component(game_stem "${GAME_EXE}" NAME_WE)
set(code_file "${GAME_EXE}")
if(WEB)
    set(code_file "${game_dir}/${game_stem}.wasm") # the code; the page and its loader script are small
endif()
file(SIZE "${code_file}" exe_bytes)
math(EXPR exe_kb "${exe_bytes} / 1024")
message(STATUS "Game executable: ${exe_kb} KB")

# Delete the previous release and build fresh (so deleted assets don't linger)
file(REMOVE_RECURSE "${OUT_DIR}")
file(MAKE_DIRECTORY "${OUT_DIR}")

file(COPY "${GAME_EXE}" DESTINATION "${OUT_DIR}")
if(WEB)
    file(COPY "${game_dir}/${game_stem}.js" "${game_dir}/${game_stem}.wasm" DESTINATION "${OUT_DIR}")
    if(WEB_WORKLET) # MEALKIT_WEB_AUDIO_WORKLET: the Wasm Worker and AudioWorklet scripts, and the headers the page needs
        foreach(extra ww aw)
            if(EXISTS "${game_dir}/${game_stem}.${extra}.js")
                file(COPY "${game_dir}/${game_stem}.${extra}.js" DESTINATION "${OUT_DIR}")
            endif()
        endforeach()
        # SharedArrayBuffer needs a cross-origin isolated page. Netlify and Cloudflare Pages read this file; other hosts need the
        # same two headers on every response (tools/serve_web.py does it for a local try)
        file(WRITE "${OUT_DIR}/_headers" "/*\n  Cross-Origin-Opener-Policy: same-origin\n  Cross-Origin-Embedder-Policy: require-corp\n")
    endif()
    # Served by any static web server (WebGPU needs a secure context: https, or http://localhost)
    file(COPY_FILE "${GAME_EXE}" "${OUT_DIR}/index.html")
endif()
# Game data: one pack (platform/Pack.h) holding the cooked assets the game reaches and mealkit.project. No assets folder or caches
if(NOT EXISTS "${PACK}")
    message(FATAL_ERROR "MealKitExport: no pack at ${PACK} (the cook step failed, see above)")
endif()
get_filename_component(exe_stem "${GAME_EXE}" NAME_WE)
if(ANDROID)
    set(exe_stem "${GAME_NAME}") # not lib<name>
endif()
file(COPY_FILE "${PACK}" "${OUT_DIR}/${exe_stem}.pak")
# Chunk files of the pack (platform/Pack.h "Chunks", the browser cook's webChunks): <stem>.<n>.chunk beside it
get_filename_component(pack_dir "${PACK}" DIRECTORY)
get_filename_component(pack_stem "${PACK}" NAME_WE)
file(GLOB pack_chunks "${pack_dir}/${pack_stem}.*.chunk")
foreach(chunk IN LISTS pack_chunks)
    get_filename_component(chunk_name "${chunk}" NAME)
    string(REPLACE "${pack_stem}." "${exe_stem}." chunk_name "${chunk_name}")
    file(COPY_FILE "${chunk}" "${OUT_DIR}/${chunk_name}")
endforeach()
file(COPY "${NOTICES}" DESTINATION "${OUT_DIR}")

# Build stamp: engine version, git commit of the project, content hash of the pack. --help and bug reports show it
get_filename_component(project_dir "${PROJECT_FILE}" DIRECTORY)
set(content "unknown")
if(EXISTS "${PACK}.txt")
    file(STRINGS "${PACK}.txt" content_line REGEX "^content " ENCODING UTF-8)
    string(REGEX REPLACE "^content " "" content "${content_line}")
endif()
execute_process(COMMAND git -C "${project_dir}" rev-parse --short HEAD OUTPUT_VARIABLE commit OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET RESULT_VARIABLE git_result)
if(NOT git_result EQUAL 0 OR NOT commit)
    set(commit "unknown")
else()
    execute_process(COMMAND git -C "${project_dir}" status --porcelain OUTPUT_VARIABLE dirty ERROR_QUIET)
    if(dirty)
        string(APPEND commit "+")
    endif()
endif()
string(TIMESTAMP built "%Y-%m-%d %H:%M")
file(WRITE "${OUT_DIR}/build.txt" "engine ${ENGINE_VERSION}
commit ${commit}
content ${content}
built ${built}
")

if(EOS_DLL)
    file(COPY "${EOS_DLL}" DESTINATION "${OUT_DIR}")
endif()
if(STEAM_DLL)
    file(COPY "${STEAM_DLL}" DESTINATION "${OUT_DIR}")
    # For 480 (test app), included so SteamAPI_Init works without launching via Steam. For your own app ID, Steam launches it, so it's not included.
    if(STEAM_APP_ID STREQUAL "480")
        file(WRITE "${OUT_DIR}/steam_appid.txt" "480")
    endif()
endif()

get_filename_component(exe_name "${GAME_EXE}" NAME)
message(STATUS "Exported ${exe_name} to ${OUT_DIR}")
if(ANDROID)
    include("${CMAKE_CURRENT_LIST_DIR}/AndroidApk.cmake")
endif()
