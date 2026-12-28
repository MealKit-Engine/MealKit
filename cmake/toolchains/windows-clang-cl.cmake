# Windows x64 from a Linux host (build.ps1 WindowsExport): clang-cl + lld-link with the MSVC CRT and Windows SDK that xwin unpacks.
#   xwin --accept-license splat --output ~/.local/share/MealKit/tools/xwin/sdk     (or set MEALKIT_XWIN to another folder)
# Build tools that run during the build (SimCheck, StringCheck, SoundNames, LayoutCheck) come from the Linux Release build of the same project:
# MEALKIT_HOST_TOOLS=<project>/build/linux/Release/tools in the environment at configure time (windows-host-tool.sh).
set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR AMD64)

if(DEFINED ENV{MEALKIT_XWIN})
    set(mealkit_xwin "$ENV{MEALKIT_XWIN}")
else()
    set(mealkit_xwin "$ENV{HOME}/.local/share/MealKit/tools/xwin/sdk")
endif()
if(NOT EXISTS "${mealkit_xwin}/crt/include")
    message(FATAL_ERROR "No Windows SDK in ${mealkit_xwin} (xwin splat, see ${CMAKE_CURRENT_LIST_FILE})")
endif()

# llvm-rc, llvm-lib and llvm-mt aren't on Ubuntu's PATH
file(GLOB mealkit_llvm_bins /usr/lib/llvm-*/bin)
list(SORT mealkit_llvm_bins COMPARE NATURAL ORDER DESCENDING)
foreach(tool clang-cl lld-link llvm-lib llvm-rc llvm-mt llvm-ml)
    string(MAKE_C_IDENTIFIER "mealkit_${tool}" var)
    find_program(${var} NAMES ${tool} HINTS ${mealkit_llvm_bins} REQUIRED)
endforeach()
set(CMAKE_C_COMPILER "${mealkit_clang_cl}")
set(CMAKE_CXX_COMPILER "${mealkit_clang_cl}")
set(CMAKE_LINKER "${mealkit_lld_link}")
set(CMAKE_AR "${mealkit_llvm_lib}")
set(CMAKE_RC_COMPILER "${mealkit_llvm_rc}")
set(CMAKE_MT "${mealkit_llvm_mt}")
set(CMAKE_ASM_MASM_COMPILER "${mealkit_llvm_ml}") # ml64 (the WebAssembly runtime's call stub)
set(CMAKE_ASM_MASM_FLAGS_INIT "-m64")
set(CMAKE_C_COMPILER_TARGET x86_64-pc-windows-msvc)
set(CMAKE_CXX_COMPILER_TARGET x86_64-pc-windows-msvc)

set(mealkit_includes "")
set(mealkit_rc_includes "")
foreach(dir crt/include sdk/include/ucrt sdk/include/um sdk/include/shared sdk/include/winrt)
    string(APPEND mealkit_includes " /imsvc \"${mealkit_xwin}/${dir}\"")
    string(APPEND mealkit_rc_includes " /I \"${mealkit_xwin}/${dir}\"")
endforeach()
# /Gy /Gw: one section per function and per datum, so lld-link drops what isn't used (cl.exe's LTCG does this for the MSVC build).
# Code layout only: floating-point results don't change
set(CMAKE_C_FLAGS_INIT "/Gy /Gw ${mealkit_includes}")
set(CMAKE_CXX_FLAGS_INIT "/Gy /Gw ${mealkit_includes}")
set(CMAKE_RC_FLAGS_INIT "${mealkit_rc_includes}")
set(mealkit_libpaths "")
foreach(dir crt/lib/x86_64 sdk/lib/um/x86_64 sdk/lib/ucrt/x86_64)
    string(APPEND mealkit_libpaths " /libpath:\"${mealkit_xwin}/${dir}\"")
endforeach()
set(CMAKE_EXE_LINKER_FLAGS_INIT "${mealkit_libpaths}")
set(CMAKE_SHARED_LINKER_FLAGS_INIT "${mealkit_libpaths}")
set(CMAKE_MODULE_LINKER_FLAGS_INIT "${mealkit_libpaths}")
# xwin ships no debug CRT: CMake's compiler checks must link the release one
set(CMAKE_TRY_COMPILE_CONFIGURATION Release)

if(DEFINED ENV{MEALKIT_HOST_TOOLS})
    set(CMAKE_CROSSCOMPILING_EMULATOR "${CMAKE_CURRENT_LIST_DIR}/windows-host-tool.sh;$ENV{MEALKIT_HOST_TOOLS}")
endif()
