// Windows part of system features: debugger, error dialogs, processes.
#include "mealkit/platform/System.h"

#include <windows.h>
#include <psapi.h>
#include <dbghelp.h>

#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwchar>

#pragma comment(lib, "advapi32.lib") // GetUserNameW

namespace mealkit {

void debugOutput(const char* text) { OutputDebugStringA(text); }
bool debuggerAttached() { return IsDebuggerPresent() != FALSE; }
void debugBreak() { __debugbreak(); }

void showErrorDialog(const char* title, const char* message) {
    MessageBoxA(nullptr, message, title, MB_ICONERROR | MB_OK);
}

namespace {

std::wstring widen(const char* s) {
    const int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, nullptr, 0);
    if (n <= 1) return {};
    std::wstring out(static_cast<size_t>(n - 1), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s, -1, out.data(), n);
    return out;
}

// MiniDumpWriteDump, loaded at install time (no dbghelp.lib): dbghelp.dll ships with Windows, and loading it inside the handler can fail
using MiniDumpWriteDumpFn = decltype(&MiniDumpWriteDump);

std::wstring g_crashFolder;
CrashHook g_crashHook = nullptr;
MiniDumpWriteDumpFn g_writeDump = nullptr;
constexpr DWORD kAbortException = 0xE0000AB0; // abort()/std::terminate/pure call → raised so the filter below sees it

char g_crashModule[512]; // "module = ..." and "build = ..." lines, made ready by installCrashHandler

// Name and build id of the program: the id of its PDB (GUID and age, as symbol servers write it), read from its debug directory. The
// symbols of a build are found by it (cmake/MealKitExport.cmake "symbols")
void describeProgram() {
    HMODULE module = nullptr; // the one this code is in
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            reinterpret_cast<const wchar_t*>(&describeProgram), &module))
        return;
    wchar_t path[1024] = {};
    GetModuleFileNameW(module, path, 1023);
    const wchar_t* name = std::wcsrchr(path, L'\\');
    char utf8[256] = {};
    WideCharToMultiByte(CP_UTF8, 0, name ? name + 1 : path, -1, utf8, sizeof(utf8) - 1, nullptr, nullptr);
    char id[48] = {};
    const BYTE* base = reinterpret_cast<const BYTE*>(module);
    const IMAGE_NT_HEADERS* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + reinterpret_cast<const IMAGE_DOS_HEADER*>(base)->e_lfanew);
    const IMAGE_DATA_DIRECTORY& debug = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_DEBUG];
    const IMAGE_DEBUG_DIRECTORY* entries = reinterpret_cast<const IMAGE_DEBUG_DIRECTORY*>(base + debug.VirtualAddress);
    for (DWORD i = 0; debug.VirtualAddress && i < debug.Size / sizeof(*entries); ++i) {
        if (entries[i].Type != IMAGE_DEBUG_TYPE_CODEVIEW || !entries[i].AddressOfRawData) continue;
        const BYTE* cv = base + entries[i].AddressOfRawData; // "RSDS", GUID, age, path of the PDB
        if (std::memcmp(cv, "RSDS", 4) != 0) continue;
        GUID g;
        DWORD age = 0;
        std::memcpy(&g, cv + 4, sizeof(g));
        std::memcpy(&age, cv + 20, sizeof(age));
        std::snprintf(id, sizeof(id), "%08lx%04x%04x%02x%02x%02x%02x%02x%02x%02x%02x%lx", g.Data1, g.Data2, g.Data3, g.Data4[0], g.Data4[1], g.Data4[2],
                      g.Data4[3], g.Data4[4], g.Data4[5], g.Data4[6], g.Data4[7], age);
        break;
    }
    std::snprintf(g_crashModule, sizeof(g_crashModule), "module = %s\nbuild = %s\n", utf8, id);
}

HANDLE openCrashText(DWORD access, DWORD how) { return CreateFileW((g_crashFolder + L"\\crash.txt").c_str(), access, 0, nullptr, how, 0, nullptr); }

void writeTo(HANDLE f, const char* text) {
    DWORD written = 0;
    WriteFile(f, text, static_cast<DWORD>(std::strlen(text)), &written, nullptr);
}

// "<module>+0x<offset>" per frame, innermost first, unwound from where the exception was. An offset lies inside the instruction that
// ran, also for the callers, so a symbolizer takes it as it is
void writeStack(HANDLE f, const CONTEXT& start) {
    writeTo(f, "stack:\n");
#if defined(_M_X64) || defined(_M_ARM64) || defined(__x86_64__) || defined(__aarch64__)
    static CONTEXT c;
    c = start;
    for (int i = 0; i < 64; ++i) {
#if defined(_M_ARM64) || defined(__aarch64__)
        const DWORD64 pc = c.Pc;
#else
        const DWORD64 pc = c.Rip;
#endif
        if (!pc && i > 0) break;
        const DWORD64 at = i == 0 ? pc : pc - 1;
        HMODULE module = nullptr;
        char line[320];
        if (at && GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, // 0 would mean the program
                                     reinterpret_cast<const wchar_t*>(at), &module)) {
            wchar_t path[512] = {};
            GetModuleFileNameW(module, path, 511);
            const wchar_t* name = std::wcsrchr(path, L'\\');
            char utf8[256] = {};
            WideCharToMultiByte(CP_UTF8, 0, name ? name + 1 : path, -1, utf8, sizeof(utf8) - 1, nullptr, nullptr);
            std::snprintf(line, sizeof(line), "%s+0x%llx\n", utf8, static_cast<unsigned long long>(at - reinterpret_cast<DWORD64>(module)));
        } else {
            std::snprintf(line, sizeof(line), "?+0x%llx\n", static_cast<unsigned long long>(at));
        }
        writeTo(f, line);
        DWORD64 base = 0;
        RUNTIME_FUNCTION* function = RtlLookupFunctionEntry(pc, &base, nullptr);
        if (function) {
            void* handler = nullptr;
            DWORD64 frame = 0;
            RtlVirtualUnwind(UNW_FLAG_NHANDLER, base, pc, function, &c, &handler, &frame, nullptr);
        } else { // a function that calls nothing keeps no unwind data: the return address is where the call left it
#if defined(_M_ARM64) || defined(__aarch64__)
            if (c.Pc == c.Lr) break;
            c.Pc = c.Lr;
#else
            c.Rip = *reinterpret_cast<const DWORD64*>(c.Rsp);
            c.Rsp += 8;
#endif
        }
    }
#endif
}

// thread: the one that crashed
LONG writeCrash(EXCEPTION_POINTERS* info, DWORD thread) {
    static volatile LONG entered = 0;
    if (InterlockedExchange(&entered, 1)) return EXCEPTION_EXECUTE_HANDLER; // a second thread crashing at the same time
    const EXCEPTION_RECORD* r = info ? info->ExceptionRecord : nullptr;
    char text[256];
    std::snprintf(text, sizeof(text), "exception = %08lx%s\naddress = %p\nthread = %lu\n", r ? r->ExceptionCode : 0ul,
                  r && r->ExceptionCode == kAbortException ? " (abort)" : "", r ? r->ExceptionAddress : nullptr,
                  thread);
    HANDLE f = openCrashText(GENERIC_WRITE, CREATE_ALWAYS);
    if (f != INVALID_HANDLE_VALUE) {
        writeTo(f, text);
        writeTo(f, g_crashModule);
        CloseHandle(f);
    }
    if (g_writeDump) {
        HANDLE dump = CreateFileW((g_crashFolder + L"\\crash.dmp").c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
        if (dump != INVALID_HANDLE_VALUE) {
            MINIDUMP_EXCEPTION_INFORMATION e{thread, info, FALSE};
            // Small dump: stacks + the memory they point at
            g_writeDump(GetCurrentProcess(), GetCurrentProcessId(), dump, MiniDumpWithIndirectlyReferencedMemory,
                        info ? &e : nullptr, nullptr, nullptr);
            CloseHandle(dump);
        }
    }
    if (g_crashHook) g_crashHook();
    if (info && info->ContextRecord) { // last: reading a broken stack can crash again
        f = openCrashText(FILE_APPEND_DATA, OPEN_EXISTING);
        if (f != INVALID_HANDLE_VALUE) {
            writeStack(f, *info->ContextRecord);
            CloseHandle(f);
        }
    }
    TerminateProcess(GetCurrentProcess(), r ? r->ExceptionCode : 1);
    return EXCEPTION_EXECUTE_HANDLER;
}

struct Crash {
    EXCEPTION_POINTERS* info;
    DWORD thread;
};
DWORD WINAPI writeCrashThread(void* data) {
    const Crash* crash = static_cast<Crash*>(data);
    return static_cast<DWORD>(writeCrash(crash->info, crash->thread));
}

LONG WINAPI onUnhandledException(EXCEPTION_POINTERS* info) {
    const DWORD thread = GetCurrentThreadId();
    if (info && info->ExceptionRecord->ExceptionCode == EXCEPTION_STACK_OVERFLOW) { // nothing left of this stack: on one of its own
        Crash crash{info, thread};
        if (HANDLE other = CreateThread(nullptr, 0, writeCrashThread, &crash, 0, nullptr)) {
            WaitForSingleObject(other, 30000);
            TerminateProcess(GetCurrentProcess(), EXCEPTION_STACK_OVERFLOW);
        }
    }
    return writeCrash(info, thread);
}

void raiseAbort() { RaiseException(kAbortException, EXCEPTION_NONCONTINUABLE, 0, nullptr); }
void onAbortSignal(int) { raiseAbort(); }
void onInvalidParameter(const wchar_t*, const wchar_t*, const wchar_t*, unsigned, uintptr_t) { raiseAbort(); }

} // namespace

bool askDialog(const char* title, const char* message) {
    return MessageBoxW(nullptr, widen(message).c_str(), widen(title).c_str(), MB_ICONWARNING | MB_YESNO) == IDYES;
}

void installCrashHandler(const std::string& folder, CrashHook hook) {
    if (IsDebuggerPresent()) return;
    g_crashFolder = widen(folder.c_str());
    g_crashHook = hook;
    describeProgram();
    if (!g_writeDump)
        if (HMODULE dbghelp = LoadLibraryW(L"dbghelp.dll"))
            g_writeDump = reinterpret_cast<MiniDumpWriteDumpFn>(GetProcAddress(dbghelp, "MiniDumpWriteDump"));
    ULONG spare = 64 * 1024; // left for the handler after a stack overflow, of this thread
    SetThreadStackGuarantee(&spare);
    SetUnhandledExceptionFilter(onUnhandledException);
    std::signal(SIGABRT, onAbortSignal);
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT); // no CRT dialog before our handler
    _set_purecall_handler(raiseAbort);
    _set_invalid_parameter_handler(onInvalidParameter);
}

void attachParentConsole() {
    if (GetConsoleWindow()) return; // a console program or already attached
    const bool outRedirected = GetStdHandle(STD_OUTPUT_HANDLE) != nullptr;
    const bool errRedirected = GetStdHandle(STD_ERROR_HANDLE) != nullptr;
    if (outRedirected && errRedirected) return; // being captured by a file/pipe (check scripts)
    if (!AttachConsole(ATTACH_PARENT_PROCESS)) return; // run from Explorer: no console
    FILE* f = nullptr;
    if (!outRedirected) freopen_s(&f, "CONOUT$", "w", stdout);
    if (!errRedirected) freopen_s(&f, "CONOUT$", "w", stderr);
}

void exitProcess(int code) { ExitProcess(static_cast<UINT>(code)); }

u32 processId() { return static_cast<u32>(GetCurrentProcessId()); }

bool processRunning(u32 pid) {
    HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!h) return GetLastError() == ERROR_ACCESS_DENIED; // another user's process: alive
    DWORD code = 0;
    const bool alive = GetExitCodeProcess(h, &code) && code == STILL_ACTIVE;
    CloseHandle(h);
    return alive;
}

ProcessMemory processMemory() {
    PROCESS_MEMORY_COUNTERS c{};
    c.cb = sizeof(c);
    if (!K32GetProcessMemoryInfo(GetCurrentProcess(), &c, sizeof(c))) return {}; // kernel32 (no psapi.lib needed)
    return {static_cast<u64>(c.WorkingSetSize), static_cast<u64>(c.PeakWorkingSetSize)};
}

std::string environmentVariable(const char* name) {
    std::wstring wname(name, name + std::strlen(name)); // the name is ASCII
    const DWORD size = GetEnvironmentVariableW(wname.c_str(), nullptr, 0);
    if (size == 0) return {};
    std::wstring value(size, L'\0');
    const DWORD got = GetEnvironmentVariableW(wname.c_str(), value.data(), size);
    value.resize(got);
    const int bytes = WideCharToMultiByte(CP_UTF8, 0, value.c_str(), -1, nullptr, 0, nullptr, nullptr);
    if (bytes <= 1) return {};
    std::string out(static_cast<size_t>(bytes - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, value.c_str(), -1, out.data(), bytes, nullptr, nullptr);
    return out;
}

std::string userName() {
    wchar_t name[256];
    DWORD size = 256;
    if (!GetUserNameW(name, &size) || size == 0) return {};
    const int bytes = WideCharToMultiByte(CP_UTF8, 0, name, -1, nullptr, 0, nullptr, nullptr);
    if (bytes <= 1) return {};
    std::string out(static_cast<size_t>(bytes - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, name, -1, out.data(), bytes, nullptr, nullptr);
    return out;
}

std::vector<std::string> systemLanguages() {
    std::vector<std::string> out;
    ULONG count = 0, size = 0;
    if (!GetUserPreferredUILanguages(MUI_LANGUAGE_NAME, &count, nullptr, &size) || size == 0) return out;
    std::wstring names(size, L'\0'); // each ends with a zero, an empty one ends the list
    if (!GetUserPreferredUILanguages(MUI_LANGUAGE_NAME, &count, names.data(), &size)) return out;
    std::string name;
    for (const wchar_t c : names) {
        if (c) name += static_cast<char>(c); // language names are ASCII
        else if (!name.empty()) {
            out.push_back(name);
            name.clear();
        }
    }
    return out;
}

} // namespace mealkit
