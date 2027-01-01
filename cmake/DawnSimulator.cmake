# Dawn (WebGPU on Metal) for the iOS Simulator: Google's release with a pinned version, downloaded once and hash-verified like DXC (cmake/Dxc.cmake).
# The Simulator's Metal says its argument buffers are tier 1 (texture ids are 0; on GitHub's Macs nothing of them works), too little for the
# texture arrays of Vulkan through MoltenVK. The WebGPU backend, the one of browsers, needs none.
# Two packages, the library and its headers. Tint (shaders to WGSL, a build-time tool) is built here once, some minutes: cmake/BuildTint.cmake.
#   Cache: ~/.local/share/MealKit/tools/dawn-ios-simulator-<version>
set(mealkit_dawn_version v20261229.211901)
set(mealkit_dawn_commit c8e9e5be8f83d4d84939fc132ccd653ec06acb74)
set(mealkit_dawn_dir "$ENV{HOME}/.local/share/MealKit/tools/dawn-ios-simulator-${mealkit_dawn_version}")
if(NOT EXISTS "${mealkit_dawn_dir}/tint")
    message(STATUS "Downloading Dawn ${mealkit_dawn_version} (once) to ${mealkit_dawn_dir}")
    file(REMOVE_RECURSE "${mealkit_dawn_dir}.part")
    foreach(package "dawn-apple-${mealkit_dawn_commit}.xcframework=5a5a6afdf90b2473bf98806483d65ed62e7288904f3c06f13a8d447991bfec91"
            "dawn-headers-${mealkit_dawn_commit}=0f9c0518963fbd373128af5d025c2c20bc4c03eaf273b709bac26ce2caee9ba2")
        string(REPLACE "=" ";" package "${package}")
        list(GET package 0 name)
        list(GET package 1 hash)
        set(url "https://github.com/google/dawn/releases/download/${mealkit_dawn_version}/${name}.tar.gz")
        file(DOWNLOAD "${url}" "${mealkit_dawn_dir}.part/${name}.tar.gz" EXPECTED_HASH SHA256=${hash} STATUS status TLS_VERIFY ON)
        list(GET status 0 code)
        if(NOT code EQUAL 0)
            file(REMOVE_RECURSE "${mealkit_dawn_dir}.part")
            message(FATAL_ERROR "Dawn download failed (${status}): ${url}")
        endif()
        file(ARCHIVE_EXTRACT INPUT "${mealkit_dawn_dir}.part/${name}.tar.gz" DESTINATION "${mealkit_dawn_dir}.part")
    endforeach()
    message(STATUS "Building Dawn's shader converter (once, some minutes)")
    execute_process(COMMAND "${CMAKE_COMMAND}" "-DOUT=${mealkit_dawn_dir}.part/made/tint" "-DWORK=${mealkit_dawn_dir}.part/tint"
        -DCOMMIT=${mealkit_dawn_commit} "-DNINJA=${CMAKE_MAKE_PROGRAM}" -P "${CMAKE_CURRENT_LIST_DIR}/BuildTint.cmake" COMMAND_ERROR_IS_FATAL ANY)
    file(COPY "${mealkit_dawn_dir}.part/dawn-apple-${mealkit_dawn_commit}.xcframework/ios-arm64_x86_64-simulator/libwebgpu_dawn.a"
        "${mealkit_dawn_dir}.part/dawn-headers/include" DESTINATION "${mealkit_dawn_dir}")
    file(COPY "${mealkit_dawn_dir}.part/made/tint" DESTINATION "${mealkit_dawn_dir}") # last: it says that the folder is complete
    file(REMOVE_RECURSE "${mealkit_dawn_dir}.part")
endif()
if(NOT TARGET dawn::webgpu_dawn)
    add_library(dawn::webgpu_dawn STATIC IMPORTED GLOBAL)
    set_target_properties(dawn::webgpu_dawn PROPERTIES
        IMPORTED_LOCATION "${mealkit_dawn_dir}/libwebgpu_dawn.a"
        INTERFACE_INCLUDE_DIRECTORIES "${mealkit_dawn_dir}/include"
        INTERFACE_LINK_LIBRARIES "-framework Foundation;-framework IOSurface;-framework Metal;-framework QuartzCore;-framework UIKit")
endif()
set(MKRENDER_TINT "${mealkit_dawn_dir}/tint" CACHE FILEPATH "Tint (SPIR-V to WGSL)" FORCE)
