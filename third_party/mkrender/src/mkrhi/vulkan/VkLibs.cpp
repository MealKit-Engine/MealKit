// External library implementations (warnings off, engine/CMakeLists.txt): volk (loader), VMA (memory allocation)
#include "Vk.h"

#include "volk.c"

#define VMA_IMPLEMENTATION
#include <vk_mem_alloc.h>

#if defined(__APPLE__) && TARGET_OS_IPHONE
#include <dlfcn.h>
#if TARGET_OS_SIMULATOR
#include "../Log.h"

#include <objc/message.h>
#include <objc/runtime.h>
extern "C" id MTLCreateSystemDefaultDevice(void);
#endif
#endif

namespace mkrhi {

#if defined(__APPLE__) && TARGET_OS_SIMULATOR
// The iOS Simulator calls its GPU "Apple 2" (2014), so MoltenVK leaves out descriptor indexing, which the Mac's GPU underneath can do.
// The Simulator's Metal device answers MoltenVK like an A13 here. Never on a device
namespace {
BOOL simulatorFamily(id, SEL, long family) { return (family >= 1001 && family <= 1006) || family == 5001; } // Apple1..Apple6, Metal3
unsigned long simulatorArgumentBuffers(id, SEL) { return 1; }                                              // MTLArgumentBuffersTier2
void raiseSimulatorGpu() {
    const id device = MTLCreateSystemDefaultDevice();
    if (!device) return;
    const auto replace = [&](const char* name, IMP to) {
        const SEL sel = sel_registerName(name);
        if (Method m = class_getInstanceMethod(object_getClass(device), sel)) class_replaceMethod(object_getClass(device), sel, to, method_getTypeEncoding(m));
    };
    const auto ask = [&](const char* name) { return reinterpret_cast<unsigned long (*)(id, SEL)>(objc_msgSend)(device, sel_registerName(name)); };
    const auto family = [&](long f) { return reinterpret_cast<BOOL (*)(id, SEL, long)>(objc_msgSend)(device, sel_registerName("supportsFamily:"), f) ? 1 : 0; };
    MKRHI_INFO("Simulator GPU: argument buffers tier %lu, families Apple3 %d, Apple6 %d, Metal3 %d", ask("argumentBuffersSupport") + 1, family(1003), family(1006), family(5001));
    replace("supportsFamily:", reinterpret_cast<IMP>(simulatorFamily));
    replace("argumentBuffersSupport", reinterpret_cast<IMP>(simulatorArgumentBuffers));
}
} // namespace
#endif

// iOS has no Vulkan loader and no folder to install one: MoltenVK is a framework inside the app (volk only tries paths of macOS)
VkResult loadVulkan() {
#if defined(__APPLE__) && TARGET_OS_IPHONE
#if TARGET_OS_SIMULATOR
    raiseSimulatorGpu();
#endif
    void* library = dlopen("@executable_path/Frameworks/MoltenVK.framework/MoltenVK", RTLD_NOW | RTLD_LOCAL);
    const auto entry = library ? reinterpret_cast<PFN_vkGetInstanceProcAddr>(dlsym(library, "vkGetInstanceProcAddr")) : nullptr;
    if (!entry) return VK_ERROR_INITIALIZATION_FAILED;
    volkInitializeCustom(entry);
    return VK_SUCCESS;
#else
    return volkInitialize();
#endif
}

} // namespace mkrhi
