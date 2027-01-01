# Builds Tint's command line tool with its SPIR-V reader, which Google's Dawn packages for the Mac leave out (the Linux ones have it).
# A build-time tool, made once per Dawn version: cmake -DOUT=<file> -DWORK=<empty folder> -DCOMMIT=<Dawn commit> [-DNINJA=<path>] -P BuildTint.cmake
# The sources come from GitHub, pinned and hash-verified: Dawn and the two SPIR-V libraries at the commits Dawn names itself (its DEPS),
# Abseil, Jinja2 and MarkupSafe (Dawn's code generator; needs the system's Python 3) at their own releases.
foreach(var OUT WORK COMMIT)
    if(NOT ${var})
        message(FATAL_ERROR "BuildTint: ${var} is not set")
    endif()
endforeach()
set(github https://codeload.github.com)
function(fetch name hash url)
    file(DOWNLOAD "${url}" "${WORK}/${name}.tar.gz" EXPECTED_HASH SHA256=${hash} STATUS status TLS_VERIFY ON)
    list(GET status 0 code)
    if(NOT code EQUAL 0)
        message(FATAL_ERROR "BuildTint: download failed (${status}): ${url}")
    endif()
    file(MAKE_DIRECTORY "${WORK}/${name}")
    file(ARCHIVE_EXTRACT INPUT "${WORK}/${name}.tar.gz" DESTINATION "${WORK}/${name}")
    file(GLOB folder "${WORK}/${name}/*") # one folder, named after the version
    set(${name} "${folder}" PARENT_SCOPE)
endfunction()
fetch(dawn 491c0de641af4eccbfdd7a8878e4eceb671ae2cfd1d4dd128407e8ac48a5baa8 ${github}/google/dawn/tar.gz/${COMMIT})
fetch(headers afe2249c7e7245a5081d7f44f35abbbba72b3fb81d4fae12ed66fa620e5f50de
    ${github}/KhronosGroup/SPIRV-Headers/tar.gz/ce4f29cd5a7b810166292fcf2bb0f7fb9918c60e)
fetch(tools 6f7c414718e8a3c7d1e17be6e4bcaa163ea1de95f4a4be8e4a214eaa8192ef3b
    ${github}/KhronosGroup/SPIRV-Tools/tar.gz/4276f839c27e956aa71fe0e509b149070c3bfcfa)
fetch(abseil 6e1aee535473414164bf83e4ebc40240dec71a4701f8a642d906e95bea1aea0c
    https://github.com/abseil/abseil-cpp/releases/download/20260526.0/abseil-cpp-20260526.0.tar.gz)
fetch(jinja 2074b22a72caa65474902234b320d73463d6d4c223ee49f4b433495758356337 ${github}/pallets/jinja/tar.gz/refs/tags/3.1.6)
fetch(markupsafe f1d9d06c34515dd3ad210ec769da613057b536d11d6c039183b87757a883a254
    ${github}/pallets/markupsafe/tar.gz/refs/tags/3.0.3)

set(off "")
foreach(option TINT_BUILD_TESTS TINT_BUILD_MSL_WRITER TINT_BUILD_HLSL_WRITER TINT_BUILD_GLSL_WRITER TINT_BUILD_GLSL_VALIDATOR
        TINT_BUILD_SPV_WRITER DAWN_BUILD_TESTS DAWN_BUILD_SAMPLES DAWN_BUILD_PROTOBUF DAWN_ENABLE_VULKAN DAWN_ENABLE_METAL DAWN_ENABLE_DESKTOP_GL
        DAWN_ENABLE_OPENGLES DAWN_USE_GLFW DAWN_USE_X11 DAWN_USE_WAYLAND DAWN_SUPPORTS_CXX_MODULES)
    list(APPEND off -D${option}=OFF)
endforeach()
set(ninja "")
if(NINJA)
    set(ninja "-DCMAKE_MAKE_PROGRAM=${NINJA}")
endif()
foreach(variable SDKROOT CC CXX IPHONEOS_DEPLOYMENT_TARGET) # the game's target, not this tool's
    unset(ENV{${variable}})
endforeach()
function(run what)
    execute_process(COMMAND ${ARGN} RESULT_VARIABLE result OUTPUT_FILE "${WORK}/${what}.log" ERROR_FILE "${WORK}/${what}.log")
    if(NOT result EQUAL 0)
        file(READ "${WORK}/${what}.log" log)
        string(LENGTH "${log}" length)
        math(EXPR start "${length} - 4000")
        if(start LESS 0)
            set(start 0)
        endif()
        string(SUBSTRING "${log}" ${start} -1 log)
        message(FATAL_ERROR "BuildTint: ${what} failed (${WORK}/${what}.log)\n${log}")
    endif()
endfunction()
run(configure "${CMAKE_COMMAND}" -S "${dawn}" -B "${WORK}/build" -G Ninja ${ninja} -DCMAKE_BUILD_TYPE=Release ${off} -DTINT_BUILD_SPV_READER=ON
    "-DDAWN_SPIRV_HEADERS_DIR=${headers}" "-DDAWN_SPIRV_TOOLS_DIR=${tools}" "-DDAWN_ABSEIL_DIR=${abseil}"
    "-DDAWN_JINJA2_DIR=${jinja}/src/jinja2" "-DDAWN_MARKUPSAFE_DIR=${markupsafe}/src/markupsafe")
run(build "${CMAKE_COMMAND}" --build "${WORK}/build" --target tint_cmd_tint_cmd)
file(GLOB_RECURSE tint LIST_DIRECTORIES false "${WORK}/build/tint")
if(NOT tint)
    message(FATAL_ERROR "BuildTint: the build made no tint")
endif()
get_filename_component(out_dir "${OUT}" DIRECTORY)
file(MAKE_DIRECTORY "${out_dir}")
file(COPY_FILE "${tint}" "${OUT}")
