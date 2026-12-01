// POSIX part of system features (Linux/macOS headless, Android). No dialogs (log only; on Android the log is logcat).
#include "mealkit/platform/System.h"

#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <sys/resource.h>
#include <unistd.h>
#if defined(__APPLE__)
#include <mach/mach.h>
#endif
#if defined(__ANDROID__)
#include <android/log.h>
#endif

namespace mealkit {

#if defined(__ANDROID__)
void debugOutput(const char* line) { __android_log_write(ANDROID_LOG_INFO, "MealKit", line); } // stdout goes nowhere in an app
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

void onFatalSignal(int sig) {
    // No minidump on POSIX (core dumps are the OS's job); crash.txt names the signal
    if (FILE* f = std::fopen((g_crashFolder + "/crash.txt").c_str(), "w")) {
        std::fprintf(f, "signal = %d\n", sig);
        std::fclose(f);
    }
    if (g_crashHook) g_crashHook();
    std::signal(sig, SIG_DFL);
    std::raise(sig);
}

} // namespace

void installCrashHandler(const std::string& folder, CrashHook hook) {
    g_crashFolder = folder;
    g_crashHook = hook;
    for (int sig : {SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT}) std::signal(sig, onFatalSignal);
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

} // namespace mealkit
