// Vendored copy of module-script v0.1.1; change it in that repo (tools\module.ps1 update), not here.
#pragma once

#include "mealkit/core/Math.h"
#include "mealkit/core/Types.h"

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

// View-side scripts (docs/DECISIONS.md 2026-12-16 "Scripting"): a script is a WebAssembly module (wasm32) run by the WAMR interpreter.
// It never touches the simulation: the game calls the hooks below from view code, and a script can only call the functions in Api.
//
// What a script sees (import module "mk"; every argument is an i32, floats are milli-units, so the same call convention works on every ABI):
//   log(text, len)                              a line in the game's log
//   set_value(name, nameLen, text, textLen)     a named text the game's view code can read (Runtime::values), e.g. for a UI label
//   play_feedback(kind, kindLen)                a reaction of assets/game.feedback by name (feedback::Player::play)
//   play_effect(name, nameLen, x, y, z, strength)   an effect of assets/effects (position and strength in thousandths)
// What a script may export (all optional):
//   mk_init()                                   once, after loading
//   mk_on_frame(dtMicros)                       every frame
//   mk_on_feedback(kind, kindLen, player)       a tick event reached the feedback table: its kind name, and the event's player (-1: none)
// Sandbox: no other imports link (a module asking for one fails to load); each call gets Limits::instructions, then the script is stopped and stays
// off for the session; memory is the module's own (at most Limits::memoryPages) plus a small heap.
namespace mealkit::script {

struct Limits {
    u32 instructions = 200000; // per call
    u32 stackBytes = 32768;
    u32 heapBytes = 65536;
    u32 memoryPages = 16; // 64 KB each
};

// What a script may do. A blank function does nothing
struct Api {
    using LogFn = std::function<void(std::string_view)>;
    LogFn log;
    std::function<void(std::string_view kind)> playFeedback;
    std::function<void(std::string_view name, Vec3 position, f32 strength)> playEffect;
};

struct ScriptInfo {
    std::string name;
    bool running = false; // false: stopped after an error (see `error`)
    std::string error;
};

class Runtime {
public:
    explicit Runtime(Api api, Limits limits = {});
    ~Runtime();
    Runtime(const Runtime&) = delete;
    Runtime& operator=(const Runtime&) = delete;

    // Loads one script (any name, shown in logs and info) and runs its mk_init. False with the reason in `error` if it isn't a valid module, asks for
    // an import outside "mk", or mk_init fails
    bool load(const std::string& name, const void* bytes, size_t size, std::string& error);
    void frame(f64 dt);                                       // mk_on_frame of every running script
    void feedback(std::string_view kind, int player = -1);    // mk_on_feedback of every running script
    const std::map<std::string, std::string>& values() const; // set_value, by name
    std::vector<ScriptInfo> scripts() const;

    struct Impl; // (the implementation; public only so the wasm callbacks in Script.cpp can name it)

private:
    std::unique_ptr<Impl> m;
};

// Loads every assets/scripts/*.wasm (the game's own and those of the mounted mods, by file name) into the runtime. Returns how many loaded; a script
// that doesn't load is logged and skipped
u32 loadAssetScripts(Runtime& runtime);

} // namespace mealkit::script
