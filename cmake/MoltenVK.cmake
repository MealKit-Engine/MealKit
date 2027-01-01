# MoltenVK (Vulkan on Metal) for iOS: the official release with a pinned version, downloaded once and hash-verified like DXC (cmake/Dxc.cmake).
# A game's .app carries its framework (cmake/IosApp.cmake); nothing links to it (MkRender opens it at start). Apache 2.0: its license goes into the .app.
#   Cache: ~/.local/share/MealKit/tools/moltenvk-<version>
# Another build of it: -DMEALKIT_MOLTENVK_FRAMEWORK=<path to MoltenVK.framework> (its LICENSE is then looked for beside it).
set(MEALKIT_MOLTENVK_VERSION v1.4.2)
set(mealkit_moltenvk_archive MoltenVK-ios.tar) # devices only: the Simulator draws with Dawn (cmake/DawnSimulator.cmake)
set(mealkit_moltenvk_sha256 b5d947b1660e6e9fed40b9cd2387e160aaab9e80b775c0cef7e14059405178c1)
if(NOT MEALKIT_MOLTENVK_FRAMEWORK)
    set(mealkit_moltenvk_dir "$ENV{HOME}/.local/share/MealKit/tools/moltenvk-${MEALKIT_MOLTENVK_VERSION}")
    if(NOT EXISTS "${mealkit_moltenvk_dir}/MoltenVK.framework/MoltenVK")
        set(url "https://github.com/KhronosGroup/MoltenVK/releases/download/${MEALKIT_MOLTENVK_VERSION}/${mealkit_moltenvk_archive}")
        set(archive "${mealkit_moltenvk_dir}.tar")
        message(STATUS "Downloading MoltenVK ${MEALKIT_MOLTENVK_VERSION} (once) to ${mealkit_moltenvk_dir}")
        file(DOWNLOAD "${url}" "${archive}" EXPECTED_HASH SHA256=${mealkit_moltenvk_sha256} STATUS status TLS_VERIFY ON)
        list(GET status 0 code)
        if(NOT code EQUAL 0)
            file(REMOVE "${archive}")
            message(FATAL_ERROR "MoltenVK download failed (${status}): ${url}")
        endif()
        file(REMOVE_RECURSE "${mealkit_moltenvk_dir}.part")
        file(ARCHIVE_EXTRACT INPUT "${archive}" DESTINATION "${mealkit_moltenvk_dir}.part")
        file(MAKE_DIRECTORY "${mealkit_moltenvk_dir}")
        file(COPY "${mealkit_moltenvk_dir}.part/MoltenVK/LICENSE"
            "${mealkit_moltenvk_dir}.part/MoltenVK/MoltenVK/dynamic/MoltenVK.xcframework/ios-arm64/MoltenVK.framework"
            DESTINATION "${mealkit_moltenvk_dir}")
        file(REMOVE_RECURSE "${mealkit_moltenvk_dir}.part")
        file(REMOVE "${archive}")
    endif()
    set(MEALKIT_MOLTENVK_FRAMEWORK "${mealkit_moltenvk_dir}/MoltenVK.framework" CACHE PATH "MoltenVK.framework that goes into the .app")
endif()
