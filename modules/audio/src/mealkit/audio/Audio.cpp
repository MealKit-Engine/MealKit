#include "mealkit/audio/Audio.h"

#include <mkaudio/Capture.h>

#include "mealkit/core/Clock.h"
#include "mealkit/core/Log.h"
#include "mealkit/core/Profile.h"
#include "mealkit/live/Server.h"
#include "mealkit/physics/PhysicsWorld.h"
#include "mealkit/platform/Pack.h"
#include "mealkit/platform/Paths.h"
#include "mealkit/platform/System.h"
#include "mealkit/scene/Scene.h"

#include <mkaudio/Events.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <optional>
#include <utility>

// Glue layer: mixing, voice management, and the event file format are the mkaudio runtime (third_party/mkaudio). Here we find and pass files, and wire up asset paths, logging, profiling, and the live connection.
namespace mealkit::audio {
namespace {

constexpr f64 kFileCheckSeconds = 0.25;
constexpr f64 kPreviewStep = 0.25; // one update counts at most this much of a preview's time, so a loading screen doesn't end it
constexpr f32 kSurfaceAbove = 0.25f, kSurfaceDown = 3.0f; // surfaceAt starts this far above the position and looks this far down
constexpr const char* kSurfaceField = "surface"; // scene::kSurfaceField from scene 0.3.22 on; an older one keeps the field's text too
constexpr f32 kOcclusionNear = 1.5f; // the ray stops this far before the sound: the body making it (a character, a crate) doesn't hide it

// The material of a scene object, empty if it has none
std::string surfaceField(const scene::Entity& e) {
    for (const auto& [key, value] : e.fields)
        if (key == kSurfaceField) return value;
    return {};
}

struct Surface {
    std::string name;
    Vec3 center, half; // world box
    Quat inverse;      // of its rotation
    std::unique_ptr<scene::Entity> terrain; // in world coordinates. Its heights count, not the box
};

// Distance straight down from `from` to a box, 0 inside it, -1 if it isn't under there
f32 dropToBox(const Surface& s, Vec3 from) {
    const Vec3 at = rotate(s.inverse, from - s.center), way = rotate(s.inverse, Vec3{0.0f, -1.0f, 0.0f});
    const f32 p[3] = {at.x, at.y, at.z}, d[3] = {way.x, way.y, way.z}, half[3] = {s.half.x, s.half.y, s.half.z};
    f32 enter = 0.0f, leave = kSurfaceDown;
    for (int i = 0; i < 3; ++i) {
        if (std::fabs(d[i]) < 1e-6f) {
            if (std::fabs(p[i]) > half[i]) return -1.0f;
            continue;
        }
        const f32 a = (-half[i] - p[i]) / d[i], b = (half[i] - p[i]) / d[i];
        enter = std::max(enter, std::min(a, b));
        leave = std::min(leave, std::max(a, b));
    }
    return enter <= leave ? enter : -1.0f;
}

mkaudio::Vec3 toMk(Vec3 v) { return {v.x, v.y, v.z}; }

// assets/sounds.table up to 0.5.1: key names are the same, so changing only "row <name>" to "event <name>" gives the event format
std::string tableToEvents(const std::string& table) {
    std::string out = std::string("@format ") + mkaudio::kEventsFormatKind + " 1\n";
    size_t pos = 0;
    while (pos < table.size()) {
        size_t end = table.find('\n', pos);
        if (end == std::string::npos) end = table.size();
        std::string line = table.substr(pos, end - pos);
        pos = end + 1;
        if (line.rfind("@format", 0) == 0) continue;
        if (line.rfind("row ", 0) == 0) line = "event " + line.substr(4);
        out += line + "\n";
    }
    return out;
}

} // namespace

struct Engine::Impl {
    mkaudio::Mixer mixer;
    mkaudio::Capture capture;
    bool micPending = false;
    mkaudio::EventFile file; // definitions returned by event() (clip files are resolved paths)
    std::vector<std::string> missingClips; // clips already warned about (not repeated on reload)
    f64 time = 0.0;
    f64 fileCheck = 0.0;
    std::string path; // file that was read
    unsigned long long fileTime = 0;
    bool oldTable = false;
    Vec3 listener;
    const physics::PhysicsWorld* world = nullptr;
    u32 rayCursor = 0;
    std::vector<mkaudio::Emitter> emitters;
    std::vector<ReverbZone> zones;
    i32 zone = -2; // zone the listener is in (-1 none, -2 not decided yet)
    SpatialStats spatial;
    std::vector<std::string> loaded; // banks
    PreviewInfo preview;
    Audition audition; // of the preview
    bool effectsSet = false; // setEffect since the buses were set
    std::shared_ptr<mkaudio::Mixer*> owner = std::make_shared<mkaudio::Mixer*>(&mixer); // what Subscriptions point to
    std::vector<Surface> surfaces;
    SurfaceShapes shapes;
    std::vector<std::string> surfaceEvents; // the ones with a parameter "surface" that has states
    std::deque<NoticeInfo> notices;
    u64 noticeNumber = 0;
    f64 recordUntil = 0.0;
    u32 recorder = 0; // our own listener

    // Nobody hears anything any more, and Subscriptions still around let go of nothing
    void dropListeners() {
        mixer.unlistenAll();
        owner = std::make_shared<mkaudio::Mixer*>(&mixer);
        recorder = 0;
    }

    void startRecorder() {
        recorder = mixer.listen(~0u, {}, [this](const Notice& n) {
            notices.push_back({++noticeNumber, n});
            if (notices.size() > kMaxRecorded) notices.pop_front();
        });
    }

    std::string_view surfaceAt(Vec3 position) const {
        std::string_view best;
        f32 nearest = kSurfaceDown;
        const Vec3 from = position + Vec3{0.0f, kSurfaceAbove, 0.0f};
        for (const Surface& s : surfaces) {
            f32 distance = -1.0f, y = 0.0f;
            if (!s.terrain) distance = dropToBox(s, from);
            else if (shapes.terrainHeight && shapes.terrainHeight(*s.terrain, position.x, position.z, y)) distance = from.y - y;
            if (distance < 0.0f || distance > nearest || (distance == nearest && !best.empty())) continue;
            nearest = distance;
            best = s.name;
        }
        return best;
    }

    void giveSurface(Handle h, std::string_view event, Vec3 position, std::initializer_list<Param> params) {
        if (!h.valid() || std::find(surfaceEvents.begin(), surfaceEvents.end(), event) == surfaceEvents.end()) return;
        for (const Param& p : params)
            if (std::string_view(p.name) == kSurfaceParam) return;
        const std::string_view surface = surfaceAt(position);
        spatial.surface = surface;
        spatial.surfaceEvent = event;
        if (!surface.empty()) mixer.setParam(h, kSurfaceParam, surface); // before it starts. A word the event doesn't have changes nothing
    }

    bool named(std::string_view bank) const { // by an event of the file
        for (const mkaudio::EventDef& e : file.events)
            if (e.bank == bank) return true;
        return false;
    }

    void load(std::string_view bank) {
        if (bank.empty() || std::find(loaded.begin(), loaded.end(), bank) != loaded.end()) return;
        if (!named(bank)) MEALKIT_WARN("Audio: no event is in bank %.*s", static_cast<int>(bank.size()), bank.data());
        mixer.loadBank(bank);
        loaded.emplace_back(bank);
    }

    void unload(std::string_view bank) {
        const auto at = std::find(loaded.begin(), loaded.end(), bank);
        if (at == loaded.end()) return;
        mixer.unloadBank(bank);
        loaded.erase(at);
    }

    // A few mixed 3D voices per frame, in turn: a ray from the listener to the sound, stopping short of it
    void occlusion() {
        spatial.rays = spatial.occluded = 0;
        mixer.emitters(emitters);
        for (const mkaudio::Emitter& e : emitters) spatial.occluded += e.occlusion > 0.5f ? 1u : 0u;
        if (!world || emitters.empty()) return;
        const u32 n = std::min<u32>(kOcclusionRaysPerFrame, static_cast<u32>(emitters.size()));
        for (u32 i = 0; i < n; ++i) {
            const mkaudio::Emitter& e = emitters[(rayCursor + i) % emitters.size()];
            const Vec3 to = Vec3{e.position.x, e.position.y, e.position.z} - listener;
            const f32 distance = length(to);
            f32 amount = 0.0f;
            if (distance > kOcclusionNear * 2.0f) {
                physics::RayHit hit;
                amount = world->castRay(listener, to * ((distance - kOcclusionNear) / distance), hit) ? 1.0f : 0.0f;
                ++spatial.rays;
            }
            mixer.setOcclusion(e.handle, amount);
        }
        rayCursor = (rayCursor + n) % static_cast<u32>(emitters.size());
    }

    // The smallest zone containing the listener sets the reverb (none: back to dry)
    void reverbZone() {
        i32 best = -1;
        f32 bestVolume = 0.0f;
        for (size_t i = 0; i < zones.size(); ++i) {
            const ReverbZone& z = zones[i];
            const Quat inv{-z.rotation.x, -z.rotation.y, -z.rotation.z, z.rotation.w};
            const Vec3 p = rotate(inv, listener - z.center);
            if (std::fabs(p.x) > z.half.x || std::fabs(p.y) > z.half.y || std::fabs(p.z) > z.half.z) continue;
            const f32 volume = z.half.x * z.half.y * z.half.z;
            if (best < 0 || volume < bestVolume) {
                best = static_cast<i32>(i);
                bestVolume = volume;
            }
        }
        if (best == zone) return;
        const f32 fade = best >= 0 ? zones[static_cast<size_t>(best)].fade : zone >= 0 && zone < static_cast<i32>(zones.size()) ? zones[static_cast<size_t>(zone)].fade : 0.8f;
        mixer.setReverb(best >= 0 ? zones[static_cast<size_t>(best)].reverb : ReverbParams{}, fade);
        zone = best;
        spatial.zone = best >= 0 ? std::to_string(best) : std::string();
    }

    std::string findFile(bool& old) const {
        old = false;
        const std::string events = findAsset(std::string("assets/") + kEventsFile);
        if (!events.empty()) return events;
        const std::string table = findAsset(std::string("assets/") + kOldSoundTable);
        old = !table.empty();
        return table;
    }

    void loadEvents() { // the file on disk, also after a preview
        if (!preview.session.empty()) MEALKIT_INFO("Audio: preview ended");
        listenTo({});
        preview = {};
        path = findFile(oldTable);
        fileTime = path.empty() ? 0 : fileWriteTime(path);
        mkaudio::EventFile read;
        std::vector<mkaudio::ParseMessage> messages;
        if (oldTable) {
            std::string text;
            readTextFile(path, text);
            mkaudio::parseEvents(tableToEvents(text), read, &messages);
            MEALKIT_WARN("Audio: %s is the old format - tools\\upgrade_project.ps1 converts it to assets/%s (MkAudio edits that)",
                         path.c_str(), kEventsFile);
        } else if (!path.empty()) {
            std::string text; // through readTextFile so it also comes from a pack (platform/Pack.h)
            readTextFile(path, text);
            mkaudio::parseEvents(text, read, &messages);
        }
        for (const mkaudio::ParseMessage& msg : messages)
            MEALKIT_WARN("%s:%u: %s%s", path.c_str(), msg.line, msg.error ? "" : "(warning) ", msg.text.c_str());
        apply(std::move(read));
        MEALKIT_INFO("Audio: %zu sound event(s), %zu music track(s), %zu snapshot(s) from %s", file.events.size(), file.music.size(),
                     file.snapshots.size(), path.empty() ? "(no sounds.events)" : path.c_str());
    }

    void listenTo(Audition next) {
        if (next.empty() && audition.empty()) return;
        audition = std::move(next);
        mixer.setAudition(audition);
    }

    void apply(mkaudio::EventFile&& read) {
        file = std::move(read);
        mkaudio::resolveClips(file, [this](const std::string& name) {
            std::string found = findAssetFile(name);
            if (found.empty() && std::find(missingClips.begin(), missingClips.end(), name) == missingClips.end()) {
                MEALKIT_WARN("Audio: clip assets/%s not found", name.c_str());
                missingClips.push_back(name);
            }
            return found;
        });
        surfaceEvents.clear();
        for (const mkaudio::EventDef& e : file.events)
            for (const mkaudio::ParamDef& p : e.params)
                if (p.name == kSurfaceParam && !p.states.empty()) surfaceEvents.push_back(e.name);
        mixer.setBuses(file.buses);
        effectsSet = false;
        mixer.setEvents(file.events);
        mixer.setSnapshots(file.snapshots);
        mixer.setMusic(file.music);
    }

    void pollFile() {
        if (time < fileCheck) return;
        fileCheck = time + kFileCheckSeconds;
        bool old = false;
        const std::string p = findFile(old);
        const unsigned long long t = p.empty() ? 0 : fileWriteTime(p);
        if (p != path || t != fileTime) loadEvents();
    }
};

Engine::Engine() : m(new Impl()) {}

Engine::~Engine() {
    shutdown();
    delete m;
}

bool Engine::init(const EngineDesc& desc) {
    shutdown();
    mkaudio::Desc d;
    d.maxVoices = desc.maxVoices;
    d.muted = desc.muted;
    d.noDevice = desc.noDevice;
    d.log = [](mkaudio::LogLevel level, const std::string& text) {
        if (level == mkaudio::LogLevel::Warn) MEALKIT_WARN("Audio: %s", text.c_str());
        else MEALKIT_INFO("Audio: %s", text.c_str());
    };
    // With a pack mounted (shipping, platform/Pack.h) clips are read from it; otherwise miniaudio opens the loose files (and streams music)
    if (packsMounted())
        d.readFile = [](const std::string& file, std::vector<uint8_t>& out) {
            std::string bytes;
            if (!readTextFile(file, bytes)) return false;
            out.assign(bytes.begin(), bytes.end());
            return true;
        };
    else d.streamFromMemory = true; // loose files are the ones an audio editor writes over while they play
    if (!m->mixer.init(d)) return false;
    m->loadEvents();
    MEALKIT_INFO("Audio: %u Hz, %u channel(s), up to %u voices", m->mixer.sampleRate(), m->mixer.channels(), m->mixer.maxVoices());
    return true;
}

void Engine::shutdown() {
    m->dropListeners();
    m->mixer.shutdown();
    m->notices.clear();
    m->surfaceEvents.clear();
    m->file = {};
    m->preview = {};
    m->audition = {};
    m->effectsSet = false;
    m->loaded.clear();
}

bool Engine::ready() const { return m->mixer.ready(); }

Handle Engine::play(std::string_view event, Vec3 position, std::initializer_list<Param> params) {
    const Handle h = m->mixer.play(event, toMk(position), params);
    if (!m->surfaces.empty()) m->giveSurface(h, event, position, params);
    return h;
}

Handle Engine::play2D(std::string_view event, std::initializer_list<Param> params) { return m->mixer.play2D(event, params); }

void Engine::setParam(Handle h, std::string_view name, f32 value) { m->mixer.setParam(h, name, value); }

void Engine::setParam(Handle h, std::string_view name, std::string_view state) { m->mixer.setParam(h, name, state); }

void Engine::values(Handle h, std::vector<ValueInfo>& out) const { m->mixer.values(h, out); }

void Engine::parts(Handle h, std::vector<PartInfo>& out) const { m->mixer.parts(h, out); }

Playhead Engine::playhead(Handle h) const { return m->mixer.playhead(h); }

void Engine::setPosition(Handle h, Vec3 position) { m->mixer.setPosition(h, toMk(position)); }

void Engine::stop(Handle h, f32 fadeSeconds) { m->mixer.stop(h, fadeSeconds); }

void Engine::stopAll() { m->mixer.stopAll(); }

bool Engine::playing(Handle h) const { return m->mixer.playing(h); }

void Engine::say(std::string_view event, Vec3 position, std::initializer_list<Param> params) { m->mixer.say(event, toMk(position), params); }

void Engine::say2D(std::string_view event, std::initializer_list<Param> params) { m->mixer.say2D(event, params); }

void Engine::stopLines(f32 fadeSeconds) {
    if (m->mixer.ready()) m->mixer.stopLines(fadeSeconds);
}

void Engine::lines(std::vector<LineInfo>& out) const { m->mixer.lines(out); }

void Engine::setBanks(const std::vector<std::string>& banks) {
    if (!m->mixer.ready()) return;
    std::vector<std::string> old;
    for (const std::string& bank : m->loaded)
        if (std::find(banks.begin(), banks.end(), bank) == banks.end()) old.push_back(bank);
    const size_t kept = m->loaded.size() - old.size();
    if (old.empty() && std::all_of(banks.begin(), banks.end(), [&](const std::string& b) { return b.empty() || m->mixer.bankLoaded(b); })) return;
    MEALKIT_ZONE("Audio banks");
    const f64 start = nowSeconds();
    for (const std::string& bank : banks) m->load(bank); // before the others go: a clip both use stays in memory
    const size_t added = m->loaded.size() - old.size() - kept;
    for (const std::string& bank : old) m->unload(bank);
    MEALKIT_INFO("Audio: %zu bank(s) loaded, %zu kept, %zu unloaded in %.1f ms", added, kept, old.size(), (nowSeconds() - start) * 1000.0);
}

void Engine::loadBank(std::string_view bank) {
    if (!m->mixer.ready()) return;
    MEALKIT_ZONE("Audio banks");
    m->load(bank);
}

void Engine::unloadBank(std::string_view bank) { m->unload(bank); }

bool Engine::bankLoaded(std::string_view bank) const { return m->mixer.ready() && m->mixer.bankLoaded(bank); }

void Engine::banks(std::vector<BankInfo>& out) const { m->mixer.banks(out); }

void Engine::setGlobalParam(std::string_view name, f32 value) { m->mixer.setGlobalParam(name, value); }

void Engine::setGlobalParam(std::string_view name, std::string_view state) { m->mixer.setGlobalParam(name, state); }

void Engine::playMusic(std::string_view track) { m->mixer.playMusic(track); }

void Engine::playMusic(std::string_view track, Quantize at) { m->mixer.playMusic(track, at); }

void Engine::stopMusic(f32 fadeSeconds) { m->mixer.stopMusic(fadeSeconds); }

Handle Engine::stinger(std::string_view event, Quantize at, std::initializer_list<Param> params) { return m->mixer.stinger(event, at, params); }

MusicInfo Engine::music() const { return m->mixer.music(); }

bool Engine::musicGoTo(std::string_view section, std::optional<Quantize> at, bool keep) { return m->mixer.musicGoTo(section, at, keep); }

void Engine::musicNext(Quantize at) { m->mixer.musicNext(at); }

const MusicDef* Engine::musicTrack(std::string_view name) const {
    const auto at = std::find_if(m->file.music.begin(), m->file.music.end(), [&](const MusicDef& d) { return d.name == name; });
    return at == m->file.music.end() ? nullptr : &*at;
}

Subscription::Subscription(Subscription&& other) noexcept : m_owner(std::move(other.m_owner)), m_id(std::exchange(other.m_id, 0)) {}

Subscription& Subscription::operator=(Subscription&& other) noexcept {
    if (this == &other) return *this;
    reset();
    m_owner = std::move(other.m_owner);
    m_id = std::exchange(other.m_id, 0);
    return *this;
}

void Subscription::reset() {
    if (const std::shared_ptr<mkaudio::Mixer*> owner = m_owner.lock(); owner && m_id) (*owner)->unlisten(m_id);
    m_owner.reset();
    m_id = 0;
}

Subscription Engine::listen(u32 kinds, std::string_view name, Listener f) {
    Subscription s;
    s.m_id = m->mixer.listen(kinds, name, std::move(f));
    s.m_owner = m->owner;
    return s;
}

Subscription Engine::listen(Handle handle, u32 kinds, Listener f) {
    Subscription s;
    s.m_id = m->mixer.listen(handle, kinds, std::move(f));
    s.m_owner = m->owner;
    return s;
}

u64 Engine::recordNotices() {
    if (!ready()) return m->noticeNumber;
    m->recordUntil = m->time + kRecordSeconds;
    if (!m->recorder) {
        m->notices.clear(); // from before a gap
        m->startRecorder();
    }
    return m->noticeNumber;
}

const std::deque<NoticeInfo>& Engine::notices() const { return m->notices; }

void Engine::setSnapshot(std::string_view name, bool on) { m->mixer.setSnapshot(name, on); }

bool Engine::snapshot(std::string_view name) const { return m->mixer.snapshot(name); }

void Engine::setSnapshotIntensity(std::string_view name, f32 amount) { m->mixer.setSnapshotIntensity(name, amount); }

void Engine::setOutput(std::string_view name) { m->mixer.setOutput(name); }

const std::string& Engine::output() const { return m->mixer.output(); }

std::vector<std::string> Engine::outputs() const {
    std::vector<std::string> out;
    for (const mkaudio::SnapshotDef& s : m->file.snapshots)
        if (s.output) out.push_back(s.name);
    return out;
}

void Engine::setEffect(std::string_view bus, std::string_view effect, std::string_view key, f32 value) {
    m->mixer.setEffect(bus, effect, key, value);
    m->effectsSet = true;
}

void Engine::setOcclusionWorld(const physics::PhysicsWorld* world) { m->world = world; }

void Engine::setReverbZones(const scene::Scene& scene) {
    std::vector<ReverbZone> zones;
    for (const scene::Entity& e : scene.entities) {
        if (!e.is(scene::kTypeReverbZone)) continue;
        const scene::Transform t = scene::worldTransform(scene, e);
        const scene::ReverbZoneFields f = scene::readObject<scene::ReverbZoneFields>(e);
        zones.push_back({t.position, t.rotation, t.scale * 0.5f, {f.roomSize, f.damping, f.wet, f.width}, f.fade});
    }
    setReverbZones(std::move(zones));
}

void Engine::setReverbZones(std::vector<ReverbZone> zones) {
    m->zones = std::move(zones);
    m->zone = -2; // old indices mean nothing now: decided again next update
}

void Engine::setSurfaces(const scene::Scene& scene, const SurfaceShapes& shapes) {
    m->surfaces.clear();
    m->shapes = shapes;
    m->spatial.surface.clear();
    m->spatial.surfaceEvent.clear();
    for (const scene::Entity& e : scene.entities) {
        Surface s;
        s.name = surfaceField(e);
        if (s.name.empty()) continue;
        const scene::Transform t = scene::worldTransform(scene, e);
        const auto half = [](f32 size, f32 scale) { return std::fabs(size * scale) * 0.5f; };
        s.center = t.position;
        s.half = {half(1.0f, t.scale.x), half(1.0f, t.scale.y), half(1.0f, t.scale.z)};
        s.inverse = {-t.rotation.x, -t.rotation.y, -t.rotation.z, t.rotation.w};
        Vec3 min, max;
        if (e.is(scene::kTypeTerrain)) {
            s.terrain = std::make_unique<scene::Entity>(e);
            s.terrain->parent = 0;
            s.terrain->position = t.position;
            s.terrain->rotation = t.rotation;
            s.terrain->scale = t.scale;
        } else if (!e.model.empty() && shapes.modelBounds && shapes.modelBounds(e.model, min, max)) {
            const Vec3 size = max - min, middle = (min + max) * 0.5f;
            s.center = t.position + rotate(t.rotation, Vec3{middle.x * t.scale.x, middle.y * t.scale.y, middle.z * t.scale.z});
            s.half = {half(size.x, t.scale.x), half(size.y, t.scale.y), half(size.z, t.scale.z)};
        }
        m->surfaces.push_back(std::move(s));
    }
}

std::string_view Engine::surfaceAt(Vec3 position) const { return m->surfaceAt(position); }

const SpatialStats& Engine::spatialStats() const { return m->spatial; }

void Engine::resetMatch() {
    const bool recording = m->recorder != 0;
    m->dropListeners(); // first: what ends below is told to nobody, and no code of the game's library is held
    if (recording) m->startRecorder();
    m->world = nullptr;
    setReverbZones(std::vector<ReverbZone>{});
    setSurfaces(scene::Scene{});
    m->mixer.stopMusic(0.0f);
    stopLines(0.0f);
    setBanks({});
    std::vector<SnapshotInfo> snapshots;
    m->mixer.snapshots(snapshots);
    for (const SnapshotInfo& s : snapshots) {
        if (s.output) continue; // the player's
        m->mixer.setSnapshot(s.name, false);
        m->mixer.setSnapshotIntensity(s.name, 1.0f);
    }
    if (m->effectsSet) m->mixer.setBuses(m->file.buses); // the values of the file again
    m->effectsSet = false;
}

void Engine::setListener(Vec3 position, Vec3 forward) {
    m->listener = position;
    m->mixer.setListener(toMk(position), toMk(forward));
}

Vec3 Engine::listener() const { return m->listener; }

void Engine::setBusVolume(std::string_view name, f32 volume) { m->mixer.setBusVolume(name, volume); }

f32 Engine::busVolume(std::string_view name) const { return m->mixer.busVolume(name); }

void Engine::setMuted(bool muted) { m->mixer.setMuted(muted); }

bool Engine::muted() const { return m->mixer.muted(); }

void Engine::update(f64 dt) {
    if (!m->mixer.ready()) return;
    MEALKIT_ZONE("Audio");
    m->time += dt;
    m->pollFile();
    if (!m->preview.session.empty() && (m->preview.secondsLeft -= std::min(dt, kPreviewStep)) <= 0.0) m->loadEvents();
    m->reverbZone();
    m->mixer.update(dt);
    if (m->recorder && m->time > m->recordUntil) {
        m->mixer.unlisten(m->recorder);
        m->recorder = 0;
    }
    m->occlusion();
}

const std::vector<Subtitle>& Engine::subtitles() const { return m->mixer.subtitles(); }

void Engine::reloadEvents() {
    if (m->mixer.ready()) m->loadEvents();
}

const std::string& Engine::eventsPath() const { return m->path; }

bool Engine::previewEvents(std::string_view session, std::string_view text, std::vector<std::string>& messages) {
    messages.clear();
    if (!ready() || session.empty()) return false;
    if (m->preview.session == session) m->preview.secondsLeft = kPreviewSeconds; // a refused text is still a sign of life
    if (text.find_first_not_of(" \t\r\n") == std::string_view::npos) {
        messages.push_back("the text is empty");
        return false;
    }
    mkaudio::EventFile read;
    std::vector<mkaudio::ParseMessage> notes;
    const bool ours = mkaudio::parseEvents(text, read, &notes);
    const bool errors = !ours || std::any_of(notes.begin(), notes.end(), [](const mkaudio::ParseMessage& n) { return n.error; });
    for (const mkaudio::ParseMessage& n : notes)
        if (n.error == errors) messages.push_back("line " + std::to_string(n.line) + ": " + n.text);
    if (errors) return false;
    if (m->preview.session != session) {
        MEALKIT_INFO("Audio: previewing unsaved events (%.*s)", static_cast<int>(session.size()), session.data());
        m->listenTo({}); // not what another tool silenced
    }
    m->preview = {std::string(session), kPreviewSeconds};
    m->apply(std::move(read));
    return true;
}

bool Engine::keepPreview(std::string_view session) {
    if (session.empty() || m->preview.session != session) return false;
    m->preview.secondsLeft = kPreviewSeconds;
    return true;
}

void Engine::endPreview() {
    if (!m->preview.session.empty()) m->loadEvents();
}

const PreviewInfo& Engine::preview() const { return m->preview; }

void Engine::setAudition(const Audition& audition) {
    if (!m->preview.session.empty()) m->listenTo(audition);
}

const Audition& Engine::audition() const { return m->audition; }

bool Engine::reloadClip(std::string_view name) {
    const std::string file = findAssetFile(std::string(name));
    return !file.empty() && m->mixer.reloadClip(file);
}

std::vector<std::string> Engine::eventNames() const { return m->mixer.eventNames(); }

Handle Engine::playFile(const std::string& file, f32 volume) { return m->mixer.playFile(file, volume); }

bool Engine::peaks(const std::string& file, u32 bins, std::vector<f32>& out, f64& seconds) const { return m->mixer.peaks(file, bins, out, seconds); }

const EventDef* Engine::event(std::string_view name) const { return m->mixer.event(name); }

void Engine::voices(std::vector<VoiceInfo>& out) const { m->mixer.voices(out); }
u32 Engine::openStream(std::string_view bus, u32 sampleRate, bool spatial) { return m->mixer.openStream(bus, sampleRate, spatial); }
void Engine::setStreamPosition(u32 stream, Vec3 position, f32 minDistance, f32 maxDistance) {
    m->mixer.setStreamPosition(stream, toMk(position), minDistance, maxDistance);
}
u32 Engine::pushStream(u32 stream, const f32* mono, u32 frames) { return m->mixer.pushStream(stream, mono, frames); }
u32 Engine::streamBuffered(u32 stream) const { return m->mixer.streamBuffered(stream); }
void Engine::closeStream(u32 stream) { m->mixer.closeStream(stream); }

std::vector<std::string> Engine::captureDevices() { return mkaudio::Capture::devices(); }
bool Engine::openCapture(const std::string& device) {
    m->micPending = false;
    const MicrophonePermission permission = microphonePermission(true);
    if (permission != MicrophonePermission::Granted) {
        m->micPending = permission == MicrophonePermission::Pending;
        if (!m->micPending) MEALKIT_WARN("Microphone: not allowed");
        return false;
    }
    mkaudio::CaptureDesc desc;
    desc.device = device;
    desc.log = [](mkaudio::LogLevel, const std::string& text) { MEALKIT_WARN("Microphone: %s", text.c_str()); };
    return m->capture.open(desc);
}
bool Engine::microphonePending() const { return m->micPending; }
u32 Engine::readCapture(f32* out, u32 maxFrames) { return m->capture.read(out, maxFrames); }
void Engine::closeCapture() { m->capture.close(); }

const std::deque<CullInfo>& Engine::culls() const { return m->mixer.culls(); }

f64 Engine::time() const { return m->time; }

void Engine::buses(std::vector<BusInfo>& out) const { m->mixer.buses(out); }

void Engine::snapshots(std::vector<SnapshotInfo>& out) const { m->mixer.snapshots(out); }

bool Engine::hasSnapshot(std::string_view name) const {
    return std::any_of(m->file.snapshots.begin(), m->file.snapshots.end(), [&](const mkaudio::SnapshotDef& s) { return s.name == name; });
}

void Engine::hdr(std::vector<HdrInfo>& out) const { m->mixer.hdr(out); }

const Stats& Engine::stats() const { return m->mixer.stats(); }

// ---------------------------------------------------------------- Live connection audio/

namespace {

// "a=b&c=d" (values decode %XX and +)
std::vector<std::pair<std::string, std::string>> formFields(const std::string& body) {
    auto decode = [](const std::string& s) {
        std::string out;
        for (size_t i = 0; i < s.size(); ++i) {
            if (s[i] == '+') out += ' ';
            else if (s[i] == '%' && i + 2 < s.size()) { // a whole events file comes this way, so no string per letter
                const auto digit = [](char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : 0; };
                out += static_cast<char>(digit(s[i + 1]) * 16 + digit(s[i + 2]));
                i += 2;
            } else out += s[i];
        }
        return out;
    };
    std::vector<std::pair<std::string, std::string>> out;
    size_t pos = 0;
    while (pos < body.size()) {
        size_t end = body.find('&', pos);
        if (end == std::string::npos) end = body.size();
        const std::string part = body.substr(pos, end - pos);
        pos = end + 1;
        const size_t eq = part.find('=');
        if (eq != std::string::npos) out.emplace_back(decode(part.substr(0, eq)), decode(part.substr(eq + 1)));
    }
    return out;
}

// "p.<name>=<text>": the name of a state of that parameter, else a number
struct LiveParam {
    std::string name, text;
    f32 value = 0.0f;
    bool state = false;

    bool read(const EventDef& def) { // false: the parameter has states, and this is neither one of them nor a number
        char* end = nullptr;
        value = static_cast<f32>(std::strtod(text.c_str(), &end));
        const bool number = !text.empty() && !*end;
        const auto p = std::find_if(def.params.begin(), def.params.end(), [&](const ParamDef& d) { return d.name == name; });
        if (p == def.params.end() || p->states.empty()) return true;
        state = std::any_of(p->states.begin(), p->states.end(), [&](const mkaudio::ParamState& s) { return s.name == text; });
        return state || number;
    }
};

std::string stringArray(const std::vector<std::string>& texts) {
    std::string out = "[";
    for (const std::string& t : texts) out += (out.size() > 1 ? "," : "") + live::jsonString(t);
    return out + "]";
}

live::Response failed(int status, const std::string& error) {
    live::Response r;
    r.status = status;
    r.body = "{\"ok\":false,\"error\":" + live::jsonString(error) + "}";
    return r;
}

std::vector<std::string> nameLines(const std::string& text) { // one per line
    std::vector<std::string> out;
    for (size_t pos = 0; pos < text.size();) {
        const size_t end = std::min(text.find('\n', pos), text.size());
        std::string name = text.substr(pos, end - pos);
        if (!name.empty() && name.back() == '\r') name.pop_back();
        if (!name.empty()) out.push_back(std::move(name));
        pos = end + 1;
    }
    return out;
}

live::Response livePreview(Engine& engine, const std::string& body) {
    std::string session, text;
    std::vector<std::pair<std::vector<std::string> Audition::*, std::vector<std::string>>> silenced; // only what was sent
    bool hasText = false, end = false;
    for (auto& [key, value] : formFields(body)) {
        if (key == "session") session = std::move(value);
        else if (key == "text") text = std::move(value), hasText = true;
        else if (key == "end") end = value == "1";
        else if (key == "muteEvents") silenced.emplace_back(&Audition::muteEvents, nameLines(value));
        else if (key == "soloEvents") silenced.emplace_back(&Audition::soloEvents, nameLines(value));
        else if (key == "muteBuses") silenced.emplace_back(&Audition::muteBuses, nameLines(value));
        else if (key == "soloBuses") silenced.emplace_back(&Audition::soloBuses, nameLines(value));
    }
    if (session.empty()) return failed(400, "session is missing");
    std::vector<std::string> messages;
    if (end) {
        if (engine.preview().session == session) engine.endPreview(); // not another tool's
    } else if (hasText) {
        if (text.size() > kPreviewMaxText) return failed(413, "the events file is over " + std::to_string(kPreviewMaxText >> 20) + " MiB");
        if (!engine.previewEvents(session, text, messages)) {
            constexpr size_t kShown = 5;
            std::string error;
            for (size_t i = 0; i < messages.size() && i < kShown; ++i) error += (i ? "\n" : "") + messages[i];
            if (messages.size() > kShown) error += "\n+" + std::to_string(messages.size() - kShown);
            return failed(400, error);
        }
        if (messages.size() > 20) messages.resize(20);
    } else if (!engine.keepPreview(session)) {
        return failed(409, engine.preview().session.empty() ? "no preview" : "another tool is previewing");
    }
    if (!end && !silenced.empty()) {
        Audition audition = engine.audition();
        for (auto& [field, names] : silenced) audition.*field = std::move(names);
        engine.setAudition(audition);
    }
    live::Response r;
    r.body = "{\"ok\":true,\"events\":" + std::to_string(engine.eventNames().size()) + ",\"warnings\":" + stringArray(messages) + "}";
    return r;
}

live::Response liveSnapshot(Engine& engine, const std::string& body) {
    std::string name, on, intensity;
    for (const auto& [key, value] : formFields(body)) {
        if (key == "name") name = value;
        else if (key == "on") on = value;
        else if (key == "intensity") intensity = value;
    }
    char* end = nullptr;
    const f32 amount = static_cast<f32>(std::strtod(intensity.c_str(), &end));
    if (!intensity.empty() && (*end || !(amount >= 0.0f && amount <= 1.0f))) return failed(400, "intensity is a number from 0 to 1");
    if (!on.empty() && on != "0" && on != "1") return failed(400, "on is 0 or 1");
    std::vector<SnapshotInfo> all;
    engine.snapshots(all);
    const auto found = std::find_if(all.begin(), all.end(), [&](const SnapshotInfo& s) { return s.name == name; });
    if (found == all.end() || !engine.hasSnapshot(name)) return failed(404, "no snapshot '" + name + "' (saved?)");
    if (found->output) return failed(400, "'" + name + "' is an output preset: use audio/output");
    if (on.empty() && intensity.empty()) return failed(400, "give on or intensity");
    if (!intensity.empty()) engine.setSnapshotIntensity(name, amount); // first, so it doesn't start at the old one
    if (!on.empty()) engine.setSnapshot(name, on == "1");
    live::Response r;
    r.body = "{\"ok\":true}";
    return r;
}

live::Response liveOutput(Engine& engine, const std::string& body) {
    std::string name;
    bool given = false;
    for (const auto& [key, value] : formFields(body))
        if (key == "name") name = value, given = true;
    if (!given) return failed(400, "name is missing (empty: no output preset)");
    const std::vector<std::string> all = engine.outputs();
    if (!name.empty() && std::find(all.begin(), all.end(), name) == all.end()) return failed(404, "no output preset '" + name + "' (saved?)");
    engine.setOutput(name);
    live::Response r;
    r.body = "{\"ok\":true}";
    return r;
}

live::Response liveMusic(Engine& engine, const std::string& body) {
    std::string track, section, at;
    bool stop = false, next = false;
    for (const auto& [key, value] : formFields(body)) {
        if (key == "track") track = value;
        else if (key == "section") section = value;
        else if (key == "at") at = value;
        else if (key == "stop") stop = value == "1";
        else if (key == "next") next = value == "1";
    }
    if ((stop ? 1 : 0) + (next ? 1 : 0) + (!track.empty() || !section.empty() ? 1 : 0) != 1) return failed(400, "give track, section, next=1 or stop=1");
    std::optional<Quantize> point;
    if (at == "immediate") point = Quantize::Immediate;
    else if (at == "beat") point = Quantize::Beat;
    else if (at == "bar") point = Quantize::Bar;
    else if (!at.empty()) return failed(400, "at is immediate, beat or bar");
    if (stop && point) return failed(400, "stop has no at");
    const MusicInfo now = engine.music();
    if (stop) engine.stopMusic();
    else if (next) {
        if (now.playlist.empty()) return failed(400, "no playlist is playing");
        engine.musicNext(point.value_or(Quantize::Bar));
    } else {
        const MusicDef* def = track.empty() ? nullptr : engine.musicTrack(track);
        if (!track.empty() && !def) return failed(404, "no music '" + track + "' (saved?)");
        if (!section.empty()) {
            if (!track.empty() && track != now.track) return failed(400, "music '" + track + "' isn't playing: start it first");
            if (!engine.musicGoTo(section, point)) return failed(404, "no section '" + section + "' in the music that plays (saved?)");
        } else if (point) engine.playMusic(track, *point);
        else engine.playMusic(track); // at its own transition
    }
    live::Response r;
    r.body = "{\"ok\":true}";
    return r;
}

std::string number(f64 v) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.4g", v);
    return buf;
}

const char* noticeName(NoticeKind kind) {
    switch (kind) {
    case NoticeKind::MusicEnded: return "musicEnded";
    case NoticeKind::MusicStarted: return "musicStarted";
    case NoticeKind::MusicBar: return "musicBar";
    case NoticeKind::MusicBeat: return "musicBeat";
    case NoticeKind::MusicMarker: return "musicMarker";
    case NoticeKind::MusicSection: return "musicSection";
    case NoticeKind::Started: return "started";
    case NoticeKind::Marker: return "marker";
    case NoticeKind::Ended: return "ended";
    }
    return "";
}

const char* reasonName(EndReason reason) {
    switch (reason) {
    case EndReason::Finished: return "finished";
    case EndReason::Stopped: return "stopped";
    case EndReason::Cut: return "cut";
    case EndReason::Dropped: return "dropped";
    }
    return "";
}

std::string noticeJson(const NoticeInfo& info) {
    const Notice& n = info.notice;
    std::string out = "{\"seq\":" + std::to_string(info.number) + ",\"kind\":\"" + noticeName(n.kind) + "\",\"name\":" + live::jsonString(n.name);
    if (n.kind == NoticeKind::Marker || n.kind == NoticeKind::MusicMarker) out += ",\"marker\":" + live::jsonString(n.marker);
    if (n.kind == NoticeKind::MusicSection) out += ",\"section\":" + live::jsonString(n.marker);
    if (n.kind == NoticeKind::MusicBar || n.kind == NoticeKind::MusicBeat) out += ",\"bar\":" + std::to_string(n.bar) + ",\"beat\":" + std::to_string(n.beat);
    if (n.kind == NoticeKind::Ended || n.kind == NoticeKind::MusicEnded) out += std::string(",\"reason\":\"") + reasonName(n.reason) + "\"";
    return out + ",\"late\":" + number(n.late) + "}";
}

} // namespace

void addLiveService(live::Server& server, std::function<Engine*()> engineOf) {
    live::Service s;
    s.name = "audio";
    s.handle = [engineOf](const live::Request& req) {
        live::Response r;
        Engine* audio = engineOf ? engineOf() : nullptr;
        if (!audio || !audio->ready()) {
            r.status = 503;
            r.body = "{\"ok\":false,\"error\":\"no audio\"}";
            return r;
        }
        Engine& engine = *audio;
        if (req.method == "POST" && (req.path == "play" || req.path == "say")) {
            std::string event;
            std::vector<LiveParam> params;
            for (const auto& [key, value] : formFields(req.body)) {
                if (key == "event") event = value;
                else if (key.rfind("p.", 0) == 0) params.push_back({key.substr(2), value});
            }
            const EventDef* def = engine.event(event);
            if (!def) {
                r.status = 404;
                r.body = "{\"ok\":false,\"error\":" + live::jsonString("no event '" + event + "' (saved?)") + "}";
                return r;
            }
            for (LiveParam& p : params)
                if (!p.read(*def)) {
                    r.status = 404;
                    r.body = "{\"ok\":false,\"error\":" + live::jsonString("no state '" + p.text + "' of " + p.name + " in event '" + event + "' (saved?)") + "}";
                    return r;
                }
            if (req.path == "say") { // a line has no handle, and a list in code has a fixed length: an empty name is no parameter
                Param p[16];
                std::fill(std::begin(p), std::end(p), Param{"", 0.0f});
                for (size_t i = 0; i < params.size() && i < std::size(p); ++i)
                    p[i] = {params[i].name.c_str(), params[i].value, params[i].state ? params[i].text.c_str() : nullptr};
                engine.say(event, engine.listener(), {p[0], p[1], p[2], p[3], p[4], p[5], p[6], p[7], p[8], p[9], p[10], p[11], p[12], p[13], p[14], p[15]});
                MEALKIT_INFO("Audio: live say %s", event.c_str());
                r.body = "{\"ok\":true}";
                return r;
            }
            const Handle h = engine.play(event, engine.listener()); // at the listener: 3D events are heard up close too
            for (const LiveParam& p : params) {
                if (p.state) engine.setParam(h, p.name, std::string_view(p.text));
                else engine.setParam(h, p.name, p.value);
            }
            MEALKIT_INFO("Audio: live play %s", event.c_str());
            r.body = "{\"ok\":true}";
            return r;
        }
        if (req.method == "POST" && req.path == "preview") return livePreview(engine, req.body);
        if (req.method == "POST" && req.path == "snapshot") return liveSnapshot(engine, req.body);
        if (req.method == "POST" && req.path == "output") return liveOutput(engine, req.body);
        if (req.method == "POST" && req.path == "music") return liveMusic(engine, req.body);
        if (req.method == "POST" && req.path == "reload") {
            std::string clips;
            for (const auto& [key, value] : formFields(req.body))
                if (key == "clips") clips = value;
            if (!clips.empty()) { // only these files changed: the events, and a preview of them, stay
                u32 count = 0;
                for (const std::string& name : nameLines(clips)) count += engine.reloadClip(name) ? 1u : 0u;
                r.body = "{\"ok\":true,\"clips\":" + std::to_string(count) + "}";
                return r;
            }
            engine.reloadEvents();
            r.body = "{\"ok\":true}";
            return r;
        }
        if (req.method == "GET" && req.path == "state") {
            const Stats& st = engine.stats();
            std::string out = "{\"file\":" + live::jsonString(engine.eventsPath()) + ",\"events\":" + std::to_string(engine.eventNames().size());
            out += ",\"stats\":{\"realVoices\":" + std::to_string(st.realVoices) + ",\"virtualVoices\":" + std::to_string(st.virtualVoices) +
                   ",\"updateMs\":" + number(st.updateMs) + ",\"clipBytes\":" + std::to_string(st.clipBytes) + "},\"voices\":[";
            std::vector<VoiceInfo> voices;
            engine.voices(voices);
            std::vector<ValueInfo> values;
            for (size_t i = 0; i < voices.size(); ++i) {
                out += std::string(i ? "," : "") + "{\"event\":" + live::jsonString(voices[i].event) + ",\"virtual\":" +
                       (voices[i].virtualVoice ? "true" : "false") + ",\"loop\":" + (voices[i].loop ? "true" : "false") +
                       ",\"audibility\":" + number(voices[i].audibility) + ",\"distance\":" + number(voices[i].distance) +
                       ",\"occlusion\":" + number(voices[i].occlusion);
                if (voices[i].hdr != 0.0f) out += ",\"hdr\":" + number(voices[i].hdr);
                engine.values(voices[i].handle, values);
                std::string params;
                for (const ValueInfo& v : values)
                    if (v.kind == mkaudio::ValueKind::Parameter) params += (params.empty() ? "" : ",") + live::jsonString(v.name) + ":" + number(v.value);
                out += params.empty() ? "}" : ",\"params\":{" + params + "}}";
            }
            out += "],\"buses\":[";
            std::vector<BusInfo> buses;
            engine.buses(buses);
            for (size_t i = 0; i < buses.size(); ++i) {
                out += std::string(i ? "," : "") + "{\"name\":" + live::jsonString(buses[i].name) + ",\"volume\":" + number(buses[i].volume) +
                       ",\"mix\":" + number(buses[i].mix) + ",\"peak\":" + number(buses[i].peak) + ",\"duck\":" + number(buses[i].duck) +
                       ",\"snapshot\":" + number(buses[i].snapshot) + ",\"sends\":[";
                for (const mkaudio::SendDef& s : buses[i].sends)
                    out += std::string(&s != buses[i].sends.data() ? "," : "") + "{\"bus\":" + live::jsonString(s.bus) + ",\"amount\":" + number(s.amount) + "}";
                out += "],\"effects\":[";
                for (const EffectInfo& e : buses[i].effects)
                    out += std::string(&e != buses[i].effects.data() ? "," : "") + "{\"id\":" + live::jsonString(e.id) + ",\"kind\":\"" + mkaudio::effectName(e.kind) +
                           "\",\"on\":" + (e.on ? "true" : "false") + ",\"gain\":" + number(e.gain) + "}";
                out += "]}";
            }
            const MusicInfo music = engine.music();
            out += "],\"music\":{\"track\":" + live::jsonString(music.track) + ",\"next\":" + live::jsonString(music.next) +
                   ",\"bar\":" + std::to_string(music.bar) + ",\"beat\":" + number(music.beat) + ",\"section\":" + live::jsonString(music.section) +
                   ",\"nextSection\":" + live::jsonString(music.nextSection) + ",\"nextIn\":" + number(music.nextIn) + ",\"playlist\":" + live::jsonString(music.playlist) +
                   ",\"bpm\":" + number(music.bpm) + ",\"beats\":" + std::to_string(music.beatsPerBar) + "},\"output\":" + live::jsonString(engine.output()) + ",\"snapshots\":[";
            std::vector<SnapshotInfo> snapshots;
            engine.snapshots(snapshots);
            for (size_t i = 0; i < snapshots.size(); ++i)
                out += std::string(i ? "," : "") + "{\"name\":" + live::jsonString(snapshots[i].name) + ",\"on\":" + (snapshots[i].on ? "true" : "false") +
                       ",\"weight\":" + number(snapshots[i].weight) + ",\"intensity\":" + number(snapshots[i].intensity) + ",\"priority\":" +
                       std::to_string(snapshots[i].priority) + ",\"output\":" + (snapshots[i].output ? "true" : "false") + "}";
            out += "],\"hdr\":[";
            std::vector<HdrInfo> hdr;
            engine.hdr(hdr);
            for (size_t i = 0; i < hdr.size(); ++i)
                out += std::string(i ? "," : "") + "{\"bus\":" + live::jsonString(hdr[i].bus) + ",\"top\":" + number(hdr[i].top) + ",\"window\":" + number(hdr[i].window) + "}";
            const SpatialStats& sp = engine.spatialStats();
            out += "],\"spatial\":{\"rays\":" + std::to_string(sp.rays) + ",\"occluded\":" + std::to_string(sp.occluded) +
                   ",\"zone\":" + live::jsonString(sp.zone) + ",\"surface\":" + live::jsonString(sp.surface) + ",\"surfaceEvent\":" + live::jsonString(sp.surfaceEvent) + "}";
            // Dropped sounds: a poller asks for those after the last number it saw
            const std::deque<CullInfo>& drops = engine.culls();
            u64 since = 0, heard = 0;
            bool listens = false;
            for (const auto& [key, value] : formFields(req.query)) {
                if (key == "since") since = std::strtoull(value.c_str(), nullptr, 10);
                if (key == "notices") heard = std::strtoull(value.c_str(), nullptr, 10), listens = true;
            }
            out += ",\"dropSeq\":" + std::to_string(drops.empty() ? 0 : drops.back().number) + ",\"drops\":[";
            bool first = true;
            for (const CullInfo& d : drops) {
                if (d.number <= since) continue;
                char age[32];
                std::snprintf(age, sizeof(age), "%.3f", engine.time() - d.time);
                out += std::string(first ? "" : ",") + "{\"seq\":" + std::to_string(d.number) + ",\"event\":" + live::jsonString(d.event) +
                       ",\"reason\":" + live::jsonString(d.reason) + ",\"age\":" + age + "}";
                first = false;
            }
            out += "],\"lines\":[";
            std::vector<LineInfo> lines;
            engine.lines(lines);
            for (size_t i = 0; i < lines.size(); ++i)
                out += std::string(i ? "," : "") + "{\"event\":" + live::jsonString(lines[i].event) + ",\"playing\":" +
                       (lines[i].playing ? "true" : "false") + ",\"priority\":" + std::to_string(lines[i].priority) +
                       ",\"waited\":" + number(lines[i].waited) + "}";
            out += "],\"banks\":[";
            std::vector<BankInfo> banks;
            engine.banks(banks);
            for (size_t i = 0; i < banks.size(); ++i)
                out += std::string(i ? "," : "") + "{\"name\":" + live::jsonString(banks[i].name) + ",\"loaded\":" +
                       (banks[i].loaded ? "true" : "false") + ",\"events\":" + std::to_string(banks[i].events) +
                       ",\"bytes\":" + std::to_string(banks[i].bytes) + "}";
            out += "]";
            if (listens) {
                out += ",\"noticeSeq\":" + std::to_string(engine.recordNotices()) + ",\"notices\":[";
                bool none = true;
                for (const NoticeInfo& n : engine.notices()) {
                    if (n.number <= heard) continue;
                    out += (none ? "" : ",") + noticeJson(n);
                    none = false;
                }
                out += "]";
            }
            if (const PreviewInfo& p = engine.preview(); !p.session.empty())
                out += ",\"preview\":{\"session\":" + live::jsonString(p.session) + ",\"seconds\":" + number(p.secondsLeft) + "}";
            r.body = out + "}";
            return r;
        }
        r.status = 404;
        r.body = "{\"error\":\"not found\"}";
        return r;
    };
    server.addService(std::move(s));
}

} // namespace mealkit::audio
