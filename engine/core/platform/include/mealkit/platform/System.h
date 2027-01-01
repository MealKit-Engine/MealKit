#pragma once

#include "mealkit/core/Types.h"

#include <string>
#include <vector>

namespace mealkit {

// CPU name (e.g. "Intel(R) Core(TM) i5-1135G7 @ 2.40GHz"). For recording determinism on other PCs. Empty string if unknown.
std::string cpuName();

// One line to the debugger output window (Windows OutputDebugString). Does nothing on platforms without one.
void debugOutput(const char* text);
bool debuggerAttached();
void debugBreak();

// Fatal error dialog (does nothing on windowless platforms/headless. The log was already written).
void showErrorDialog(const char* title, const char* message);
// Yes/no question dialog. false on platforms without dialogs.
bool askDialog(const char* title, const char* message);

// Crash handler (game/CrashReport.h): on an unhandled exception (Windows) or a fatal signal (POSIX), writes into folder
// crash.txt (exception code or signal, address, the program's name and build id) and, on Windows, crash.dmp (minidump), calls hook (folder
// exists, files only), adds the call stack to crash.txt ("stack:", then "<module>+0x<offset>" lines, innermost first), then exits. MkQA
// turns the offsets into functions and lines with the symbols of that build (cmake/MealKitExport.cmake). No stack in the browser.
// One handler per process; calling again replaces it. Not installed while a debugger is attached (it should stop there instead).
using CrashHook = void (*)();
void installCrashHandler(const std::string& folder, CrashHook hook);

// If an exe built without a console window (Windows GUI program) was run from a command prompt, attaches stdout/stderr to that window (--help etc.).
// If output was redirected to a file/pipe, leaves it as is. Does nothing on other platforms.
void attachParentConsole();

// Exits immediately without cleanup (fatal error). Standard output is flushed first.
[[noreturn]] void exitProcess(int code);

u32 processId();
// Whether the process with that id is still alive (cleaning up live connection info files, mealkit/live/Server.h). true if unknown
bool processRunning(u32 pid);

// Real memory used by this process (bytes resident in RAM, Windows working set). peak is the largest since start. 0 if unknown.
// For benchmark reports/performance numbers (game::FrameStats).
struct ProcessMemory {
    u64 resident = 0;
    u64 peakResident = 0;
};
ProcessMemory processMemory();

// Environment variable (UTF-8). Empty string if missing
std::string environmentVariable(const char* name);

// This computer's user name (default player name). Empty string if unknown.
std::string userName();

// Languages the person set in their system, the wanted one first: "ko-KR", "en-US". Empty when unknown (a "C" locale, a server)
std::vector<std::string> systemLanguages();

// Microphone permission. Android (RECORD_AUDIO, through MealKitActivity) and iOS ask the person once when request is true and the answer is
// not known yet; Pending until they answer, then Granted or Denied for the rest of the run. Everywhere else Granted: Windows and
// Linux need no permission, and the browser asks inside the device open itself (getUserMedia).
enum class MicrophonePermission : u8 { Granted, Pending, Denied };
MicrophonePermission microphonePermission(bool request);

} // namespace mealkit
