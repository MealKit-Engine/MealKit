// Vendored copy of module-script v0.1.0; change it in that repo (tools\module.ps1 update), not here.
#include "mealkit/script/Script.h"

#include "mealkit/core/Log.h"
#include "mealkit/platform/Paths.h"

#include "wasm_export.h"

#include <algorithm>
#include <cstring>

namespace mealkit::script {

namespace {

constexpr u32 kMaxText = 1024;      // longest string a script may pass to the host (bytes)
constexpr u32 kScratchBytes = 256;  // wasm memory the host writes a hook's text into
constexpr size_t kMaxValues = 256;  // distinct names in Runtime::values

int g_runtimeUsers = 0;

} // namespace

struct Runtime::Impl {
    struct Script {
        Impl* owner = nullptr;
        ScriptInfo info;
        std::vector<u8> bytes; // the loader may point into it for as long as the module lives
        wasm_module_t module = nullptr;
        wasm_module_inst_t inst = nullptr;
        wasm_exec_env_t env = nullptr;
        uint64_t scratchApp = 0;
        char* scratchNative = nullptr;
        wasm_function_inst_t onFrame = nullptr, onFeedback = nullptr;
        ~Script() {
            if (env) wasm_runtime_destroy_exec_env(env);
            if (inst) wasm_runtime_deinstantiate(inst);
            if (module) wasm_runtime_unload(module);
        }
    };

    Api api;
    Limits limits;
    std::vector<std::unique_ptr<Script>> scripts;
    std::map<std::string, std::string> values;

    void say(const std::string& line) {
        if (api.log) api.log(line);
        else MEALKIT_INFO("%s", line.c_str());
    }

    // Runs one export under the instruction budget. A failure stops the script for the session
    bool call(Script& s, wasm_function_inst_t fn, u32* argv, u32 argc) {
        wasm_runtime_clear_exception(s.inst);
        wasm_runtime_set_instruction_count_limit(s.env, static_cast<int>(limits.instructions));
        if (wasm_runtime_call_wasm(s.env, fn, argc, argv)) return true;
        const char* what = wasm_runtime_get_exception(s.inst);
        s.info.running = false;
        s.info.error = what ? what : "unknown error";
        say("script " + s.info.name + " stopped: " + s.info.error);
        return false;
    }
};

namespace {

Runtime::Impl::Script* scriptOf(wasm_exec_env_t env) { return static_cast<Runtime::Impl::Script*>(wasm_runtime_get_user_data(env)); }

// A string a script handed over: checked against its memory and the length limit
bool text(wasm_exec_env_t env, int32_t ptr, int32_t len, std::string_view& out) {
    if (len < 0 || static_cast<u32>(len) > kMaxText || ptr < 0) return false;
    wasm_module_inst_t inst = wasm_runtime_get_module_inst(env);
    if (!wasm_runtime_validate_app_addr(inst, static_cast<uint64_t>(ptr), static_cast<uint64_t>(len))) return false;
    out = std::string_view(static_cast<const char*>(wasm_runtime_addr_app_to_native(inst, static_cast<uint64_t>(ptr))), static_cast<size_t>(len));
    return true;
}

void nativeLog(wasm_exec_env_t env, int32_t ptr, int32_t len) {
    std::string_view t;
    if (Runtime::Impl::Script* s = scriptOf(env); s && text(env, ptr, len, t)) s->owner->say("[" + s->info.name + "] " + std::string(t));
}

void nativeSetValue(wasm_exec_env_t env, int32_t np, int32_t nl, int32_t vp, int32_t vl) {
    Runtime::Impl::Script* s = scriptOf(env);
    std::string_view name, value;
    if (!s || !text(env, np, nl, name) || !text(env, vp, vl, value) || name.empty()) return;
    auto& values = s->owner->values;
    const std::string key(name);
    if (values.size() >= kMaxValues && !values.contains(key)) return;
    values[key] = std::string(value);
}

void nativePlayFeedback(wasm_exec_env_t env, int32_t kp, int32_t kl) {
    Runtime::Impl::Script* s = scriptOf(env);
    std::string_view kind;
    if (s && s->owner->api.playFeedback && text(env, kp, kl, kind) && !kind.empty()) s->owner->api.playFeedback(kind);
}

void nativePlayEffect(wasm_exec_env_t env, int32_t np, int32_t nl, int32_t x, int32_t y, int32_t z, int32_t strength) {
    Runtime::Impl::Script* s = scriptOf(env);
    std::string_view name;
    if (!s || !s->owner->api.playEffect || !text(env, np, nl, name) || name.empty()) return;
    const Vec3 at{static_cast<f32>(x) / 1000.0f, static_cast<f32>(y) / 1000.0f, static_cast<f32>(z) / 1000.0f};
    s->owner->api.playEffect(name, at, std::clamp(static_cast<f32>(strength) / 1000.0f, 0.0f, 4.0f));
}

NativeSymbol g_natives[] = {
    {"log", reinterpret_cast<void*>(nativeLog), "(ii)", nullptr},
    {"set_value", reinterpret_cast<void*>(nativeSetValue), "(iiii)", nullptr},
    {"play_feedback", reinterpret_cast<void*>(nativePlayFeedback), "(ii)", nullptr},
    {"play_effect", reinterpret_cast<void*>(nativePlayEffect), "(iiiiii)", nullptr},
};

} // namespace

Runtime::Runtime(Api api, Limits limits) : m(std::make_unique<Impl>()) {
    m->api = std::move(api);
    m->limits = limits;
    if (g_runtimeUsers++ == 0) {
        wasm_runtime_set_log_level(WASM_LOG_LEVEL_ERROR); // "memory override" warnings fire for every module that declares a smaller maximum
        wasm_runtime_init();
        wasm_runtime_register_natives("mk", g_natives, static_cast<uint32_t>(sizeof g_natives / sizeof g_natives[0]));
    }
}

Runtime::~Runtime() {
    m->scripts.clear(); // modules and instances go before the runtime does
    if (--g_runtimeUsers == 0) wasm_runtime_destroy();
}

bool Runtime::load(const std::string& name, const void* bytes, size_t size, std::string& error) {
    auto s = std::make_unique<Impl::Script>();
    s->owner = m.get();
    s->info.name = name;
    s->bytes.assign(static_cast<const u8*>(bytes), static_cast<const u8*>(bytes) + size);
    char buffer[160] = {};
    s->module = wasm_runtime_load(s->bytes.data(), static_cast<uint32_t>(s->bytes.size()), buffer, sizeof buffer);
    if (!s->module) {
        error = buffer;
        return false;
    }
    InstantiationArgs2* args = nullptr;
    if (!wasm_runtime_instantiation_args_create(&args)) {
        error = "out of memory";
        return false;
    }
    wasm_runtime_instantiation_args_set_default_stack_size(args, m->limits.stackBytes);
    wasm_runtime_instantiation_args_set_host_managed_heap_size(args, m->limits.heapBytes);
    wasm_runtime_instantiation_args_set_max_memory_pages(args, m->limits.memoryPages);
    s->inst = wasm_runtime_instantiate_ex2(s->module, args, buffer, sizeof buffer);
    wasm_runtime_instantiation_args_destroy(args);
    if (!s->inst) {
        error = buffer;
        return false;
    }
    s->env = wasm_runtime_create_exec_env(s->inst, m->limits.stackBytes);
    if (!s->env) {
        error = "out of memory";
        return false;
    }
    wasm_runtime_set_user_data(s->env, s.get());
    s->onFrame = wasm_runtime_lookup_function(s->inst, "mk_on_frame");
    s->onFeedback = wasm_runtime_lookup_function(s->inst, "mk_on_feedback");
    void* native = nullptr;
    s->scratchApp = wasm_runtime_module_malloc(s->inst, kScratchBytes, &native);
    s->scratchNative = static_cast<char*>(native);
    s->info.running = true;
    Impl::Script& ref = *s;
    m->scripts.push_back(std::move(s));
    if (wasm_function_inst_t init = wasm_runtime_lookup_function(ref.inst, "mk_init"); init && !m->call(ref, init, nullptr, 0)) {
        error = ref.info.error;
        m->scripts.pop_back();
        return false;
    }
    return true;
}

void Runtime::frame(f64 dt) {
    const u32 micros = static_cast<u32>(std::clamp(dt, 0.0, 1.0) * 1.0e6);
    for (auto& s : m->scripts)
        if (s->info.running && s->onFrame) {
            u32 argv[1] = {micros};
            m->call(*s, s->onFrame, argv, 1);
        }
}

void Runtime::feedback(std::string_view kind, int player) {
    for (auto& s : m->scripts) {
        if (!s->info.running || !s->onFeedback || !s->scratchNative) continue;
        const size_t n = std::min<size_t>(kind.size(), kScratchBytes - 1);
        std::memcpy(s->scratchNative, kind.data(), n);
        u32 argv[3] = {static_cast<u32>(s->scratchApp), static_cast<u32>(n), static_cast<u32>(player)};
        m->call(*s, s->onFeedback, argv, 3);
    }
}

const std::map<std::string, std::string>& Runtime::values() const { return m->values; }

std::vector<ScriptInfo> Runtime::scripts() const {
    std::vector<ScriptInfo> out;
    for (const auto& s : m->scripts) out.push_back(s->info);
    return out;
}

u32 loadAssetScripts(Runtime& runtime) {
    u32 loaded = 0;
    const std::string folder = findAssetFile("scripts"); // a pack's folder, or the project's assets/scripts on disk
    if (folder.empty()) return 0;
    for (const std::string& file : listFiles(folder, ".wasm")) {
        std::string bytes, error;
        if (!readTextFile(folder + "/" + file, bytes) || !runtime.load(file, bytes.data(), bytes.size(), error))
            MEALKIT_WARN("script %s didn't load: %s", file.c_str(), error.empty() ? "can't read it" : error.c_str());
        else
            ++loaded;
    }
    return loaded;
}

} // namespace mealkit::script
