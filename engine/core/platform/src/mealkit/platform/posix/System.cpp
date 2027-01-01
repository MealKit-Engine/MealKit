// POSIX part of system features (Linux/macOS headless, Android). No dialogs (log only; on Android the log is logcat).
#include "mealkit/platform/System.h"

#include <algorithm>
#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <sys/resource.h>
#include <unistd.h>
#if !defined(__EMSCRIPTEN__) // the browser has no signals and no call stack to read
#define MEALKIT_CRASH_STACK 1
#include <atomic>
#include <dlfcn.h>
#include <pthread.h>
#include <sys/ucontext.h> // <ucontext.h> is an error on macOS
#include <unwind.h>
#endif
#if defined(__APPLE__)
#include <TargetConditionals.h>
#if TARGET_OS_IPHONE
#include <os/log.h>
#endif
#include <mach-o/loader.h>
#include <mach/mach.h>
#elif defined(MEALKIT_CRASH_STACK)
#include <elf.h>
#include <link.h>
#endif
#if defined(__ANDROID__)
#include <android/log.h>
#include <sys/system_properties.h>
#elif defined(__EMSCRIPTEN__)
#include <emscripten.h>
#elif defined(__APPLE__)
#include <CoreFoundation/CoreFoundation.h>
#endif

namespace mealkit {

#if defined(__ANDROID__)
void debugOutput(const char* line) { __android_log_write(ANDROID_LOG_INFO, "MealKit", line); } // stdout goes nowhere in an app
#elif defined(__APPLE__) && TARGET_OS_IPHONE
void debugOutput(const char* line) { os_log(OS_LOG_DEFAULT, "%{public}s", line); } // the Console app, `simctl spawn booted log stream`
#else
void debugOutput(const char*) {}
#endif
bool debuggerAttached() { return false; } // TracerPid from /proc/self/status if ever needed (stage 5)
void debugBreak() { std::raise(SIGTRAP); }
void showErrorDialog(const char*, const char*) {}
bool askDialog(const char*, const char*) { return false; }
void attachParentConsole() {}

namespace {

std::string g_crashFolder;
CrashHook g_crashHook = nullptr;

#if defined(MEALKIT_CRASH_STACK)

char g_crashModule[512]; // "module = ..." and "build = ..." lines, made ready by installCrashHandler

// The id the linker gives every build (GNU build id, LC_UUID on macOS) of the program or library at base, as hex. The symbols of a
// build are found by it (cmake/MealKitExport.cmake "symbols"). "" when it has none
std::string buildId(const void* base) {
    std::string out;
    const auto add = [&](const unsigned char* p, size_t n) {
        for (size_t i = 0; i < n; ++i) {
            char hex[3];
            std::snprintf(hex, sizeof(hex), "%02x", p[i]);
            out += hex;
        }
    };
#if defined(__APPLE__)
    const mach_header_64* header = static_cast<const mach_header_64*>(base);
    if (!header || header->magic != MH_MAGIC_64) return {};
    const unsigned char* p = reinterpret_cast<const unsigned char*>(header + 1);
    for (u32 i = 0; i < header->ncmds; ++i) {
        const load_command* c = reinterpret_cast<const load_command*>(p);
        if (c->cmd == LC_UUID) {
            add(reinterpret_cast<const uuid_command*>(c)->uuid, 16);
            break;
        }
        p += c->cmdsize;
    }
#else
    const ElfW(Ehdr)* header = static_cast<const ElfW(Ehdr)*>(base);
    if (!header || std::memcmp(header->e_ident, ELFMAG, SELFMAG) != 0) return {};
    const char* start = static_cast<const char*>(base);
    const ElfW(Phdr)* parts = reinterpret_cast<const ElfW(Phdr)*>(start + header->e_phoff);
    ElfW(Addr) first = ~ElfW(Addr)(0); // the address the file was linked for: 0 in a position independent one
    for (u32 i = 0; i < header->e_phnum; ++i)
        if (parts[i].p_type == PT_LOAD && parts[i].p_vaddr - parts[i].p_offset < first) first = parts[i].p_vaddr - parts[i].p_offset;
    for (u32 i = 0; i < header->e_phnum && out.empty(); ++i) {
        if (parts[i].p_type != PT_NOTE) continue;
        const char* p = start + (parts[i].p_vaddr - first);
        for (const char* end = p + parts[i].p_memsz; p + sizeof(ElfW(Nhdr)) <= end;) {
            const ElfW(Nhdr)* note = reinterpret_cast<const ElfW(Nhdr)*>(p);
            const char* name = p + sizeof(*note);
            const char* data = name + ((note->n_namesz + 3u) & ~3u);
            if (note->n_type == NT_GNU_BUILD_ID && note->n_namesz == 4 && std::memcmp(name, "GNU", 4) == 0) {
                add(reinterpret_cast<const unsigned char*>(data), note->n_descsz);
                break;
            }
            p = data + ((note->n_descsz + 3u) & ~3u);
        }
    }
#endif
    return out;
}

const char* fileNameOf(const char* path) {
    const char* slash = path ? std::strrchr(path, '/') : nullptr;
    return slash ? slash + 1 : path ? path : "?";
}

// Where the crash was, and for a call to a bad address where that call came from: the return address, which is still where the call left it.
// Reading that is only safe then: after a stack overflow the stack's end can't be read
struct CrashPlace {
    uintptr_t pc = 0;
    uintptr_t link = 0;                 // return address in a register (arm64)
    const uintptr_t* onStack = nullptr; // or on the stack (x64)
};
CrashPlace crashPlace(const void* context) {
    const ucontext_t* c = static_cast<const ucontext_t*>(context);
    if (!c) return {};
#if defined(__APPLE__) && defined(__aarch64__)
    return {static_cast<uintptr_t>(__darwin_arm_thread_state64_get_pc(c->uc_mcontext->__ss)), static_cast<uintptr_t>(__darwin_arm_thread_state64_get_lr(c->uc_mcontext->__ss)), nullptr};
#elif defined(__APPLE__) && defined(__x86_64__)
    return {static_cast<uintptr_t>(c->uc_mcontext->__ss.__rip), 0, reinterpret_cast<const uintptr_t*>(c->uc_mcontext->__ss.__rsp)};
#elif defined(__linux__) && defined(__x86_64__)
    return {static_cast<uintptr_t>(c->uc_mcontext.gregs[16]), 0, reinterpret_cast<const uintptr_t*>(c->uc_mcontext.gregs[15])}; // REG_RIP, REG_RSP: names only with _GNU_SOURCE
#elif defined(__linux__) && defined(__aarch64__)
    return {static_cast<uintptr_t>(c->uc_mcontext.pc), static_cast<uintptr_t>(c->uc_mcontext.regs[30]), nullptr};
#else
    return {};
#endif
}

constexpr int kMaxFrames = 64;
struct Frames {
    uintptr_t at[kMaxFrames];
    int count = 0;
};
_Unwind_Reason_Code addFrame(_Unwind_Context* context, void* user) {
    Frames& f = *static_cast<Frames*>(user);
    int exact = 0; // the instruction itself, not the one after a call
    uintptr_t ip = static_cast<uintptr_t>(_Unwind_GetIPInfo(context, &exact));
    if (!ip) return _URC_END_OF_STACK;
    f.at[f.count++] = exact ? ip : ip - 1;
    return f.count < kMaxFrames ? _URC_NO_REASON : _URC_END_OF_STACK;
}

void writeFrame(FILE* f, uintptr_t address) {
    Dl_info at{};
    const bool known = dladdr(reinterpret_cast<void*>(address), &at) != 0;
    std::fprintf(f, "%s+0x%zx\n", known ? fileNameOf(at.dli_fname) : "?", static_cast<size_t>(address - (known ? reinterpret_cast<uintptr_t>(at.dli_fbase) : 0)));
    std::fflush(f); // the next one may crash
}

// "<module>+0x<offset>" per frame, innermost first. An offset lies inside the instruction that ran, also for the callers, so a
// symbolizer takes it as it is
void writeStack(FILE* f, const void* context) {
    static Frames frames; // not on the stack: it may be what ran out
    std::fprintf(f, "stack:\n");
    Dl_info known{};
    const CrashPlace place = crashPlace(context);
    if (context && !dladdr(reinterpret_cast<void*>(place.pc), &known)) { // a call to a bad address: nothing to unwind from there
        writeFrame(f, place.pc);
        const uintptr_t caller = place.onStack ? *place.onStack : place.link;
        if (caller) writeFrame(f, caller - 1);
        return;
    }
    _Unwind_Backtrace(addFrame, &frames);
    int first = 0; // this handler's own frames come before the place of the crash
    while (first < frames.count && frames.at[first] != place.pc && frames.at[first] + 1 != place.pc) ++first;
    if (first == frames.count) first = 0; // not found: all of them
    for (int i = first; i < frames.count; ++i) writeFrame(f, frames.at[i]);
}

void onFatalSignal(int sig, siginfo_t* info, void* context) {
    static std::atomic<bool> entered{false};
    static pthread_t first;
    if (entered.exchange(true)) {
        if (!pthread_equal(first, pthread_self()))
            for (;;) ::pause(); // a second thread crashing at the same time: the first one ends the program
        std::signal(sig, SIG_DFL); // the handler itself crashed: what it wrote until here has to do
        std::raise(sig);
        return;
    }
    first = pthread_self();
    std::signal(SIGALRM, SIG_DFL);
    ::alarm(10); // a handler that hangs (the crash held a lock it needs) is ended
    // No minidump on POSIX (core dumps are the OS's job)
    const std::string path = g_crashFolder + "/crash.txt";
    if (FILE* f = std::fopen(path.c_str(), "w")) {
        std::fprintf(f, "signal = %d\n", sig);
        if (info && (sig == SIGSEGV || sig == SIGBUS)) std::fprintf(f, "address = %p\n", info->si_addr);
        std::fputs(g_crashModule, f);
        std::fclose(f);
    }
    if (g_crashHook) g_crashHook();
    if (FILE* f = std::fopen(path.c_str(), "a")) { // last: reading a broken stack can crash again
        writeStack(f, context);
        std::fclose(f);
    }
    std::signal(sig, SIG_DFL); // ends as it would have without this handler: exit code, core dump
    std::raise(sig);
}

#endif

} // namespace

void installCrashHandler(const std::string& folder, CrashHook hook) {
    g_crashFolder = folder;
    g_crashHook = hook;
#if defined(MEALKIT_CRASH_STACK)
    Dl_info own{};
    if (dladdr(reinterpret_cast<void*>(&onFatalSignal), &own))
        std::snprintf(g_crashModule, sizeof(g_crashModule), "module = %s\nbuild = %s\n", fileNameOf(own.dli_fname), buildId(own.dli_fbase).c_str());
    Frames warm; // the first unwind loads and allocates what it needs: now, not inside the handler
    _Unwind_Backtrace(addFrame, &warm);
    static char stack[128 * 1024]; // a stack overflow leaves no room on the thread's own (this thread only)
    stack_t other{};
    other.ss_sp = stack;
    other.ss_size = sizeof(stack);
    sigaltstack(&other, nullptr);
    struct sigaction action{};
    action.sa_sigaction = onFatalSignal;
    action.sa_flags = SA_SIGINFO | SA_ONSTACK;
    sigemptyset(&action.sa_mask);
    for (int sig : {SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT}) sigaction(sig, &action, nullptr);
#endif
}
void exitProcess(int code) { std::_Exit(code); }
u32 processId() { return static_cast<u32>(getpid()); }

bool processRunning(u32 pid) { return kill(static_cast<pid_t>(pid), 0) == 0 || errno == EPERM; }

ProcessMemory processMemory() {
    ProcessMemory out;
    rusage usage{};
#if defined(__APPLE__)
    mach_task_basic_info info{};
    mach_msg_type_number_t count = MACH_TASK_BASIC_INFO_COUNT;
    if (task_info(mach_task_self(), MACH_TASK_BASIC_INFO, reinterpret_cast<task_info_t>(&info), &count) == KERN_SUCCESS)
        out.resident = info.resident_size;
    if (getrusage(RUSAGE_SELF, &usage) == 0) out.peakResident = static_cast<u64>(usage.ru_maxrss); // macOS: bytes
#else
    if (FILE* f = std::fopen("/proc/self/statm", "r")) { // in pages: total size, resident
        unsigned long long size = 0, resident = 0;
        if (std::fscanf(f, "%llu %llu", &size, &resident) == 2)
            out.resident = resident * static_cast<u64>(sysconf(_SC_PAGESIZE));
        std::fclose(f);
    }
    if (getrusage(RUSAGE_SELF, &usage) == 0) out.peakResident = static_cast<u64>(usage.ru_maxrss) * 1024; // Linux: KB
#endif
    return out;
}

std::string environmentVariable(const char* name) {
    const char* value = std::getenv(name);
    return value ? std::string(value) : std::string();
}

std::string userName() {
    const char* name = std::getenv("USER");
    return name ? std::string(name) : std::string();
}

std::vector<std::string> systemLanguages() {
    std::vector<std::string> out;
    const auto add = [&out](std::string name) { // "ko_KR.UTF-8", "sr_RS@latin"
        name.resize(std::min(name.find_first_of(".@"), name.size()));
        for (char& c : name)
            if (c == '_') c = '-';
        if (!name.empty() && name != "C" && name != "POSIX") out.push_back(std::move(name));
    };
    const auto addList = [&add](const std::string& list, char separator) {
        for (size_t at = 0; at < list.size();) {
            const size_t end = std::min(list.find(separator, at), list.size());
            add(list.substr(at, end - at));
            at = end + 1;
        }
    };
#if defined(__ANDROID__)
    char value[PROP_VALUE_MAX] = {};
    if (__system_property_get("persist.sys.locale", value) <= 0) __system_property_get("ro.product.locale", value);
    add(value);
#elif defined(__EMSCRIPTEN__)
    char* list = static_cast<char*>(EM_ASM_PTR({
        const all = typeof navigator !== "undefined" && typeof document !== "undefined" && navigator.languages || [];
        return stringToNewUTF8(Array.from(all).join(":"));
    }));
    addList(list, ':');
    std::free(list);
#elif defined(__APPLE__)
    if (const CFArrayRef list = CFLocaleCopyPreferredLanguages()) {
        for (CFIndex i = 0; i < CFArrayGetCount(list); ++i) {
            char name[64];
            if (CFStringGetCString(static_cast<CFStringRef>(CFArrayGetValueAtIndex(list, i)), name, sizeof(name), kCFStringEncodingUTF8)) add(name);
        }
        CFRelease(list);
    }
#else
    std::string locale;
    for (const char* name : {"LC_ALL", "LC_MESSAGES", "LANG"})
        if (locale.empty()) locale = environmentVariable(name);
    add(locale);
    if (out.empty()) return out; // gettext's rule: LANGUAGE doesn't count in a "C" locale
    const std::string own = out[0];
    out.clear();
    addList(environmentVariable("LANGUAGE"), ':'); // comes before the locale's own
    out.push_back(own);
#endif
    return out;
}

} // namespace mealkit
