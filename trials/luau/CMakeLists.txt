cmake_minimum_required(VERSION 3.25)
project(LuauTrial LANGUAGES CXX)

# MealKit engine folder: build.bat passes the engine= value from mealkit.project as -DMEALKIT_ROOT.
# IDEs configuring through CMakePresets.json don't, so read the same line here.
if(NOT MEALKIT_ROOT)
    file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/mealkit.project" _mk_engine REGEX "^[ \t]*engine[ \t=]")
    if(_mk_engine)
        string(REGEX REPLACE "^[ \t]*engine[ \t=]+[ \t]*" "" _mk_engine "${_mk_engine}")
        string(STRIP "${_mk_engine}" _mk_engine)
        get_filename_component(_mk_engine "${_mk_engine}" ABSOLUTE BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}") # relative = to this folder
        set(MEALKIT_ROOT "${_mk_engine}" CACHE PATH "MealKit engine folder")
    endif()
endif()
file(TO_CMAKE_PATH "${MEALKIT_ROOT}" MEALKIT_ROOT)
# The engine line may be a stale absolute path (drive mounted somewhere else): fall back to a MealKit folder beside the project or two levels up (games/<name>), like build.ps1.
if(NOT MEALKIT_ROOT OR NOT EXISTS "${MEALKIT_ROOT}/cmake/MealKit.cmake")
    foreach(_mk_candidate "$ENV{MEALKIT_ROOT}" "${CMAKE_CURRENT_SOURCE_DIR}/../MealKit" "${CMAKE_CURRENT_SOURCE_DIR}/../../MealKit")
        if(_mk_candidate AND EXISTS "${_mk_candidate}/cmake/MealKit.cmake")
            get_filename_component(MEALKIT_ROOT "${_mk_candidate}" ABSOLUTE)
            break()
        endif()
    endforeach()
endif()
if(NOT MEALKIT_ROOT OR NOT EXISTS "${MEALKIT_ROOT}/cmake/MealKit.cmake")
    message(FATAL_ERROR "MealKit engine not found (MEALKIT_ROOT='${MEALKIT_ROOT}'). Build with build.bat.")
endif()
include(${MEALKIT_ROOT}/cmake/MealKit.cmake)

# build.bat (Release)  → LuauTrial.exe        shipping game (engine statically linked)
# build.bat Editor     → LuauTrial_game.dll   game code loaded by the editor (hot reload)
# Game code goes in three folders under source/. Adding files doesn't require editing this file.
#   sim/  deterministic simulation. SimCheck checks the rules at build time (no trig, time, rand, renderer headers, global state, etc.)
#   view/ camera, local input, drawing (sim/ state is read only)
#   app/  main.cpp (shipping exe, one MEALKIT_GAME_MAIN line), GameModule.cpp (editor entry point), GameSession (runs one match)
mealkit_add_game(LuauTrial
    STEAM_APP_ID 480) # 480 = Valve test app (Spacewar). Replace with the app ID you got from Steam.

# Trial: the rules run inside the simulation, so the headless exe needs the library too (the engine links project libraries only to the game itself)
if(TARGET ${PROJECT_NAME}_headless)
    target_link_libraries(${PROJECT_NAME}_headless PRIVATE luau_rules)
endif()
