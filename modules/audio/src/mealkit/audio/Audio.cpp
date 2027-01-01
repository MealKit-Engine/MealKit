#include "mealkit/audio/Audio.h"

#include <mkaudio/Capture.h>

#include "mealkit/core/Clock.h"
#include "mealkit/core/Log.h"
#include "mealkit/core/Profile.h"
#include "mealkit/jobs/Jobs.h"
#include "mealkit/live/Server.h"
#include "mealkit/physics/PhysicsWorld.h"
#include "mealkit/platform/Pack.h"
#include "mealkit/platform/Paths.h"
#include "mealkit/platform/System.h"
#include "mealkit/scene/Scene.h"

#include <mkaudio/Events.h>
#include <mkaudio/Session.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <memory>
#include <optional>
#include <thread>
#include <utility>

// Glue layer: mixing, voice management, and the event file format are the mkaudio runtime (third_party/mkaudio). Here we find and pass files, and wire up asset paths, logging, profiling, and the live connection.
namespace mealkit::audio {
namespace {

constexpr f64 kFileCheckSeconds = 0.25;
constexpr f64 kPreviewStep = 0.25; // one update counts at most this much of a preview's time, so a loading screen doesn't end it
constexpr f32 kSurfaceAbove = 0.25f, kSurfaceDown = 3.0f; // surfaceAt starts this far above the position and looks this far down
constexpr const char* kSurfaceField = "surface"; // scene::kSurfaceField from scene 0.3.22 on; an older one keeps the field's text too
constexpr f32 kOcclusionNear = 1.5f; // the ray stops this far before the sound: the body making it (a character, a crate) doesn't hide it

struct Surface {
    std::string name;
    Vec3 center, half; // world box
    Quat inverse;      // of its rotation
    std::unique_ptr<scene::Entity> terrain; // in world coordinates. Its heights count, not the box
    bool model = false; // the box is only the bounds of a model: a point inside may well stand on something else
};

constexpr const char* kRoomField = "room";             // of a reverb_zone, and
constexpr const char* kTypeSoundPortal = "sound_portal"; // the kind: scene 0.3.23. By name: the sound works with an older module too (which draws the object as a box and hashes it)
constexpr const char* kOpenField = "open";
constexpr const char* kVoices = "voices/"; // clips below it are looked up per language
constexpr const char* kDefaultMaterial = "default"; // material line for walls without one of their own
constexpr f32 kPortalSide = 0.3f;    // the rooms of a portal are looked up this far in front and behind it
constexpr f32 kMaterialMargin = 0.1f; // a ray's hit counts for a marked object this near

// A clip name as the cook step reads it: '/' between folders, relative to assets
std::string clipPath(std::string name) {
    std::replace(name.begin(), name.end(), '\\', '/');
    if (name.compare(0, 7, "assets/") == 0) name.erase(0, 7);
    return name;
}
bool voiceClip(const std::string& path) { return path.compare(0, std::string_view(kVoices).size(), kVoices) == 0; }

// "en", "kor", "pt-BR": two or three small letters, then parts of letters and digits
bool languageName(std::string_view s) {
    size_t small = 0;
    while (small < s.size() && s[small] >= 'a' && s[small] <= 'z') ++small;
    if (small < 2 || small > 3 || (small < s.size() && s[small] != '-') || s.back() == '-') return false;
    return std::all_of(s.begin(), s.end(), [](unsigned char c) { return std::isalnum(c) || c == '-'; });
}

std::string textField(const scene::Entity& e, const char* name) {
    for (const auto& [key, value] : e.fields)
        if (key == name) return value;
    return {};
}

bool inBox(Vec3 p, Vec3 center, Quat rotation, Vec3 half) {
    const Vec3 at = rotate(Quat{-rotation.x, -rotation.y, -rotation.z, rotation.w}, p - center);
    return std::fabs(at.x) <= half.x && std::fabs(at.y) <= half.y && std::fabs(at.z) <= half.z;
}

// The box is as thin as the wall: its thinnest side is the way through
Portal portalOf(const scene::Entity& e, const scene::Transform& t) {
    const f32 size[3] = {std::fabs(t.scale.x), std::fabs(t.scale.y), std::fabs(t.scale.z)};
    const Vec3 axis[3] = {{1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}};
    int through = 2;
    for (int i = 1; i >= 0; --i)
        if (size[i] < size[through]) through = i;
    const int up = through == 1 ? 2 : 1, right = 3 - through - up;
    Portal p;
    p.name = e.name;
    p.center = t.position;
    p.right = rotate(t.rotation, axis[right]);
    p.up = rotate(t.rotation, axis[up]);
    p.halfWidth = size[right] * 0.5f;
    p.halfHeight = size[up] * 0.5f;
    if (const std::string open = textField(e, kOpenField); !open.empty()) p.open = std::clamp(static_cast<f32>(std::atof(open.c_str())), 0.0f, 1.0f);
    return p;
}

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

namespace {
const Decoders* g_decoders = nullptr; // set while the program starts (mealkit_audio_opus), so before any engine
ClipEncoder& encoderSlot() {
    static ClipEncoder encoder;
    return encoder;
}
} // namespace

// What Subscriptions point to. The ids are ours: when the device is opened again the runtime gives new ones
struct Listeners {
    struct Entry {
        u32 id = 0, mixerId = 0;
        bool ofSound = false; // of one handle: over when the device is opened again
        u32 kinds = 0;
        std::string name;
        Listener f;
        Handle handle; // ofSound
        std::shared_ptr<bool> ended; // ofSound: it was told Ended, and isn't told again when the device is opened again
        std::shared_ptr<std::vector<std::string>> musicOver; // the same for MusicEnded: tracks and playlists it was told about, until they start again
    };
    mkaudio::Mixer* mixer = nullptr;
    std::vector<Entry> entries;
    u32 next = 1;

    void remove(u32 id) {
        const auto at = std::find_if(entries.begin(), entries.end(), [&](const Entry& e) { return e.id == id; });
        if (at == entries.end()) return;
        const Entry gone = std::move(*at); // dies last: what the function holds may let go of a Subscription and come back here
        entries.erase(at);
        if (gone.mixerId) mixer->unlisten(gone.mixerId);
    }
};

struct Engine::Impl {
    mkaudio::Mixer mixer;
    EngineDesc desc;
    std::string language, fallback; // of the voices
    std::map<std::string, std::string> clipLanguages; // clip file → language, for languageOf
    std::shared_ptr<HeadphoneSpatializer> spatializer, inMixer; // the game's, and the one the device was opened with: only once headphones are wanted
    bool headphones = false, headphonesOn = false; // the choice, and whether the mixer does it
    bool headphonesRefused = false; // it couldn't: not asked again every frame
    std::string wantedMusic; // the last playMusic, until stopMusic: music() still tells about a track that fades out
    u32 initRays = 1;
    std::vector<std::pair<std::string, f32>> doors; // setPortalOpen, also of portals that come later
    // What the mixer knows and a restart puts back. Kept while the device doesn't open, for the next try
    struct Kept {
        std::vector<BusInfo> buses;
        std::vector<SnapshotInfo> snapshots;
        MusicInfo music;
        std::string output;
        std::vector<std::pair<std::string, f32>> params; // setGlobalParam (numbers)
        std::vector<std::pair<std::string, bool>> banks; // whether it was loaded: one that still loaded in the background does so again
    };
    std::optional<Kept> kept;
    std::map<std::string, f32> vcas; // setVcaVolume
    std::unique_ptr<mkaudio::SessionRecorder> recording; // startRecording
    bool profiling = false;
    f64 profileUntil = 0.0;
    std::deque<jobs::Task> bankJobs; // clips decoded for loadBankAsync
    bool pool = false;               // jobs::acquire() for them
    struct Stream {
        u32 id = 0, mixerId = 0;
        std::string bus;
        u32 rate = 48000;
        bool spatial = false;
    };
    std::vector<Stream> streams; // ids of ours, for the same reason as Listeners
    u32 nextStream = 1;
    std::vector<Room> rooms;
    std::vector<Portal> portals;
    std::vector<ListenerPose> listeners; // more than one, else empty
    std::function<std::string(u32)> surfaceOf;
    i32 rayDebt = 0; // rays over the budget of the frames before
    struct Checked {
        Handle handle;
        u32 frame = 0;
    };
    std::vector<Checked> checked; // when a sound had its rays last
    u32 rayFrame = 0;
    std::vector<VoiceInfo> voiceList;
    mkaudio::Capture capture;
    bool micPending = false;
    mkaudio::EventFile file; // definitions returned by event() (clip files are resolved paths)
    std::vector<std::string> missingClips; // clips already warned about (not repeated on reload)
    f64 time = 0.0;
    f64 fileCheck = 0.0;
    std::string path; // file that was read
    unsigned long long fileTime = 0;
    bool oldTable = false;
    Vec3 listener, forward{0.0f, 0.0f, 1.0f};
    const physics::PhysicsWorld* world = nullptr;
    u32 rayCursor = 0;
    std::vector<mkaudio::Emitter> emitters;
    std::vector<ReverbZone> zones;
    i32 zone = -2; // zone the listener is in (-1 none, -2 not decided yet)
    SpatialStats spatial;
    std::vector<std::string> loaded; // banks
    PreviewInfo preview;
    Audition audition; // of the preview
    struct EffectValue {
        std::string bus, effect, key;
        f32 value = 0.0f;
    };
    std::vector<EffectValue> effects; // setEffect since the buses were set
    std::shared_ptr<Listeners> listening = newListeners();
    std::vector<Surface> surfaces;
    SurfaceShapes shapes;
    std::vector<std::string> surfaceEvents; // the ones with a parameter "surface" that has states
    std::deque<NoticeInfo> notices;
    u64 noticeNumber = 0;
    f64 recordUntil = 0.0;
    u32 recorder = 0; // our own listener

    std::shared_ptr<Listeners> newListeners() {
        auto out = std::make_shared<Listeners>();
        out->mixer = &mixer;
        return out;
    }

    // Nobody hears anything any more, and Subscriptions still around let go of nothing
    void dropListeners() {
        mixer.unlistenAll();
        listening = newListeners();
        recorder = 0;
    }

    // The music that goes on after a restart begins anew for the mixer, not for who listens: its first MusicStarted isn't told
    static Listener without(std::string resumed, Listener f) {
        if (resumed.empty()) return f;
        return [resumed = std::move(resumed), f = std::move(f)](const Notice& n) mutable {
            if (!resumed.empty() && n.kind == NoticeKind::MusicStarted && n.name == resumed) return resumed.clear();
            f(n);
        };
    }

    // MusicEnded comes when a fade out begins: a restart during the fade must not tell it again
    static u32 withStarts(u32 kinds) {
        return kinds & mkaudio::noticeBit(NoticeKind::MusicEnded) ? kinds | mkaudio::noticeBit(NoticeKind::MusicStarted) : kinds;
    }
    static Listener noting(u32 kinds, std::shared_ptr<std::vector<std::string>> over, Listener f) {
        if (!(kinds & mkaudio::noticeBit(NoticeKind::MusicEnded))) return f;
        return [kinds, over = std::move(over), f = std::move(f)](const Notice& n) {
            if (n.kind == NoticeKind::MusicStarted || n.kind == NoticeKind::MusicEnded) std::erase(*over, n.name);
            if (n.kind == NoticeKind::MusicEnded) over->push_back(n.name);
            if (kinds & mkaudio::noticeBit(n.kind)) f(n);
        };
    }

    void startRecorder(const std::string& resumed = {}) {
        recorder = mixer.listen(~0u, {}, without(resumed, [this](const Notice& n) {
            notices.push_back({++noticeNumber, n});
            if (notices.size() > kMaxRecorded) notices.pop_front();
        }));
    }

    std::string_view surfaceAt(Vec3 position) const {
        std::string_view best, around; // around: a model whose bounds hold the point, when there is nothing below
        f32 nearest = kSurfaceDown;
        const Vec3 from = position + Vec3{0.0f, kSurfaceAbove, 0.0f};
        for (const Surface& s : surfaces) {
            f32 distance = -1.0f, y = 0.0f;
            if (!s.terrain) distance = dropToBox(s, from);
            else if (shapes.terrainHeight && shapes.terrainHeight(*s.terrain, position.x, position.z, y)) distance = from.y - y;
            if (s.model && distance == 0.0f) {
                if (around.empty()) around = s.name;
                continue;
            }
            if (distance < 0.0f || distance > nearest || (distance == nearest && !best.empty())) continue;
            nearest = distance;
            best = s.name;
        }
        return best.empty() ? around : best;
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

    // now: also finishes a bank that loads in the background
    void load(std::string_view bank, bool now = true) {
        if (bank.empty()) return;
        const bool known = std::find(loaded.begin(), loaded.end(), bank) != loaded.end();
        if (known && (!now || mixer.bankLoaded(bank))) return;
        if (!known && !named(bank)) MEALKIT_WARN("Audio: no event is in bank %.*s", static_cast<int>(bank.size()), bank.data());
        if (now) mixer.loadBank(bank);
        else mixer.loadBankAsync(bank);
        if (!known) loaded.emplace_back(bank);
    }

    // The runtime takes what the jobs made in its own update()
    void reapJobs(bool all) {
        if (all) bankJobs.clear(); // waits for them
        else std::erase_if(bankJobs, [](const jobs::Task& t) { return t.isReady(); });
        if (!pool || !bankJobs.empty()) return;
        pool = false;
        jobs::release();
    }

    void unload(std::string_view bank) {
        const auto at = std::find(loaded.begin(), loaded.end(), bank);
        if (at == loaded.end()) return;
        mixer.unloadBank(bank);
        loaded.erase(at);
    }

    bool openMixer() {
        mkaudio::Desc d;
        d.maxVoices = desc.maxVoices;
        d.muted = desc.muted;
        d.noDevice = desc.noDevice;
        d.speakers = desc.speakers;
        d.maxListeners = desc.maxListeners;
        d.spatializer = inMixer;
        d.languageOf = [this](const std::string& clip) { return languageOf(clip); };
        d.log = [](mkaudio::LogLevel level, const std::string& text) {
            if (level == mkaudio::LogLevel::Warn) MEALKIT_WARN("Audio: %s", text.c_str());
            else MEALKIT_INFO("Audio: %s", text.c_str());
        };
        // With a pack mounted (shipping, platform/Pack.h) clips are read from it; otherwise miniaudio opens the loose files (and streams music)
        if (packsMounted()) {
            d.readFile = [](const std::string& path, std::vector<uint8_t>& out) {
                std::string bytes;
                if (!readTextFile(path, bytes)) return false;
                out.assign(bytes.begin(), bytes.end());
                return true;
            };
            d.readFileThreadSafe = true; // the packs have a lock of their own
            d.readFileFixed = true;
        } else d.streamFromMemory = true; // loose files are the ones an audio editor writes over while they play
        d.decoders = g_decoders;
        d.loadInBackground = desc.background;
#ifndef __EMSCRIPTEN__ // jobs run inline there, so the mixer decodes a slice per update() instead
        if (std::thread::hardware_concurrency() > 1)
            d.runJob = [this](std::function<void()> job) {
                if (!pool) jobs::acquire();
                pool = true;
                bankJobs.push_back(jobs::run(std::move(job)));
            };
#endif
        headphonesOn = headphonesRefused = false;
        if (mixer.init(d)) return true;
        if (desc.speakers == Speakers::Stereo) return false;
        MEALKIT_WARN("Audio: the device doesn't open with its own speakers - stereo");
        d.speakers = desc.speakers = Speakers::Stereo;
        return mixer.init(d);
    }

    // The device again, with other speakers or another spatializer. What the game and the player set is put back; sounds that play are lost, and who listens to
    // one of them is told that it was stopped. When the device doesn't open, the next change tries again
    void restart() {
        std::vector<std::pair<Listener, Notice>> over; // told at the end: they may play something
        if (mixer.ready()) {
            Kept k;
            mixer.buses(k.buses);
            mixer.snapshots(k.snapshots);
            k.music = mixer.music();
            k.output = mixer.output();
            mixer.globalParams(k.params);
            for (std::string& bank : std::exchange(loaded, {})) {
                const bool ready = mixer.bankLoaded(bank);
                k.banks.emplace_back(std::move(bank), ready);
            }
            kept = std::move(k);
            desc.muted = mixer.muted();
            mixer.unlistenAll();
            mixer.shutdown();
            reapJobs(true);
            std::vector<Listeners::Entry> stay;
            for (Listeners::Entry& e : listening->entries) {
                if (!e.ofSound) stay.push_back(std::move(e));
                else if ((e.kinds & mkaudio::noticeBit(NoticeKind::Ended)) && !*e.ended) {
                    Notice n;
                    n.kind = NoticeKind::Ended;
                    n.reason = EndReason::Stopped;
                    n.handle = e.handle;
                    n.name = e.name;
                    over.emplace_back(std::move(e.f), std::move(n));
                }
            }
            listening->entries.swap(stay);
        } else if (!kept) return; // init() takes the new values, or there was no device
        if (openMixer()) putBack(over);
        for (const auto& [f, n] : over) f(n);
    }

    void putBack(std::vector<std::pair<Listener, Notice>>& over) {
        const Kept k = std::move(*kept);
        kept.reset();
        const MusicInfo& music = k.music;
        const std::string output = k.output;
        const std::vector<SnapshotInfo>& snapshots = k.snapshots;
        const std::vector<EffectValue> values = effects;
        send();
        for (const auto& [name, value] : k.params) mixer.setGlobalParam(name, value);
        for (const auto& [bank, ready] : k.banks) load(bank, ready);
        for (const BusInfo& b : k.buses) mixer.setBusVolume(b.name, b.volume);
        for (const auto& [name, volume] : vcas) mixer.setVcaVolume(name, volume);
        for (const EffectValue& v : values) mixer.setEffect(v.bus, v.effect, v.key, v.value);
        effects = values;
        for (const SnapshotInfo& s : snapshots) {
            mixer.setSnapshotIntensity(s.name, s.intensity);
            if (!s.output) mixer.setSnapshot(s.name, s.on);
        }
        mixer.setOutput(output);
        if (!audition.empty()) mixer.setAudition(audition);
        if (profiling) mixer.setProfiling(true);
        zone = -2; // the reverb again
        sendRooms();
        sendListeners();
        // The track goes on at its place, a playlist with its first track. One that was over by itself, or was fading out, doesn't come back
        const bool plays = !wantedMusic.empty() && !(music.track.empty() && music.next.empty());
        const bool sameTrack = plays && music.playlist.empty() && music.track == wantedMusic;
        const std::string resumed = sameTrack || (plays && music.playlist == wantedMusic) ? wantedMusic : std::string();
        for (Listeners::Entry& e : listening->entries) {
            e.mixerId = mixer.listen(withStarts(e.kinds), e.name, noting(e.kinds, e.musicOver, without(resumed, e.f)));
            if (!(e.kinds & mkaudio::noticeBit(NoticeKind::MusicEnded))) continue;
            for (const std::string* name : {&music.track, &music.playlist}) {
                if (name->empty() || *name == resumed || (!e.name.empty() && e.name != *name)) continue;
                if (std::find(e.musicOver->begin(), e.musicOver->end(), *name) != e.musicOver->end()) continue;
                e.musicOver->push_back(*name);
                Notice n;
                n.kind = NoticeKind::MusicEnded;
                n.reason = EndReason::Stopped;
                n.name = *name;
                over.emplace_back(e.f, std::move(n));
            }
        }
        if (recorder) startRecorder(resumed);
        for (Stream& s : streams) s.mixerId = mixer.openStream(s.bus, s.rate, s.spatial);
        if (sameTrack) mixer.playMusicFrom(wantedMusic, music.seconds);
        else if (plays) mixer.playMusic(wantedMusic);
    }

    Stream* stream(u32 id) {
        const auto at = std::find_if(streams.begin(), streams.end(), [&](const Stream& s) { return s.id == id; });
        return at == streams.end() ? nullptr : &*at;
    }

    void sendListeners() {
        if (listeners.empty()) return; // setListener comes every frame
        std::vector<mkaudio::ListenerDef> defs;
        for (const ListenerPose& l : listeners) defs.push_back({toMk(l.position), toMk(l.forward), toMk(l.up)});
        mixer.setListeners(defs);
    }

    void sendRooms() {
        std::vector<mkaudio::RoomDef> r;
        for (const Room& room : rooms) r.push_back({room.name, toMk(room.center), toMk(room.half), {room.rotation.x, room.rotation.y, room.rotation.z, room.rotation.w}});
        std::vector<mkaudio::PortalDef> p;
        for (const Portal& portal : portals)
            p.push_back({portal.name, toMk(portal.center), toMk(portal.right), toMk(portal.up), portal.halfWidth, portal.halfHeight, portal.open});
        mixer.setRooms(std::move(r), std::move(p));
    }

    std::string_view roomAt(Vec3 position) const {
        const Room* best = nullptr;
        const auto volume = [](const Room& r) { return r.half.x * r.half.y * r.half.z; };
        for (const Room& r : rooms)
            if (inBox(position, r.center, r.rotation, r.half) && (!best || volume(r) < volume(*best))) best = &r;
        return best ? std::string_view(best->name) : std::string_view();
    }

    // The choice reaches the mixer once the table is read
    void updateHeadphones() {
        const bool usable = headphones && spatializer && mixer.channels() == 2 && listeners.empty();
        if (usable && inMixer != spatializer) {
            inMixer = spatializer;
            restart();
        }
        if (usable && spatializer->state() == HeadphoneSpatializer::State::Unloaded) spatializer->load();
        const bool on = usable && spatializer->state() == HeadphoneSpatializer::State::Ready;
        if (!on) headphonesRefused = false;
        if (on == headphonesOn || headphonesRefused) return;
        const bool done = mixer.setHeadphones(on);
        headphonesOn = on && done;
        headphonesRefused = on && !done;
        if (headphonesRefused) MEALKIT_WARN("Audio: no directions for headphones - panning");
    }

    // ---- Occlusion with several rays or materials

    // What the wall at a hit is made of. Empty: not known. As with floors a box says more than the ground, and the ground more than the bounds of
    // a model; of several the smallest
    std::string materialAt(u32 body, Vec3 point) const {
        if (surfaceOf) return surfaceOf(body);
        const Surface* best = nullptr;
        const auto rank = [](const Surface& s) { return s.model ? 2 : s.terrain ? 1 : 0; };
        const auto volume = [](const Surface& s) { return s.half.x * s.half.y * s.half.z; };
        for (const Surface& s : surfaces) {
            f32 y = 0.0f;
            if (s.terrain ? shapes.terrainHeight && shapes.terrainHeight(*s.terrain, point.x, point.z, y) && std::fabs(point.y - y) <= kMaterialMargin
                          : inBox(point, s.center, Quat{-s.inverse.x, -s.inverse.y, -s.inverse.z, s.inverse.w}, s.half + Vec3{kMaterialMargin, kMaterialMargin, kMaterialMargin}))
                if (!best || rank(s) < rank(*best) || (rank(s) == rank(*best) && volume(s) < volume(*best))) best = &s;
        }
        return best ? best->name : std::string();
    }

    const mkaudio::MaterialDef* material(const std::string& name) const {
        const mkaudio::MaterialDef* other = nullptr;
        for (const mkaudio::MaterialDef& d : file.materials) {
            if (!name.empty() && d.name == name) return &d;
            if (d.name == kDefaultMaterial && !other) other = &d;
        }
        return other;
    }

    // Through the walls between two points, from the first hit on. false: one of them lets nothing through that we know of, so the event's own values count
    bool throughWalls(Vec3 from, Vec3 way, physics::RayHit hit, mkaudio::Occlusion& out, i32& rays) const {
        out.volume = 1.0f;
        out.lowpass = 0.0f;
        u32 seen[kMaxWalls] = {};
        for (u32 wall = 0; wall < kMaxWalls; ++wall) {
            from = from + way * hit.fraction;
            way = way * (1.0f - hit.fraction);
            if (std::find(seen, seen + wall, hit.body) == seen + wall) { // the same body again (a hollow one) is one wall
                const mkaudio::MaterialDef* d = material(materialAt(hit.body, from));
                if (!d) return false;
                out.volume *= d->volume;
                if (d->lowpass > 0.0f) out.lowpass = out.lowpass > 0.0f ? std::min(out.lowpass, d->lowpass) : d->lowpass;
            }
            seen[wall] = hit.body;
            if (wall + 1 == kMaxWalls || out.volume <= 0.0f || length(way) < 0.01f) break;
            const u32 last = hit.body;
            hit = {};
            ++rays;
            if (!world->castRay(from, way, hit, last)) break;
        }
        return true;
    }

    // The sound whose turn it is: loud (so mostly near) ones more often, new ones at once
    size_t nextToCheck(const std::vector<f32>& audibility) const {
        size_t best = 0;
        f32 bestScore = -1.0f;
        for (size_t i = 0; i < emitters.size(); ++i) {
            const f32 waited = checked[i].frame == 0 ? 1.0e6f : static_cast<f32>(rayFrame - checked[i].frame);
            const f32 score = waited * (0.25f + audibility[i]);
            if (score > bestScore) best = i, bestScore = score;
        }
        return best;
    }

    const std::vector<VoiceInfo>& voicesNow() {
        mixer.voices(voiceList);
        return voiceList;
    }

    static bool same(Handle a, Handle b) { return a.index == b.index && a.generation == b.generation; }

    // Voices in turn as long as the budget lasts: how much of a sound is hidden (5 rays), and what comes through the walls
    void partialOcclusion() {
        rayDebt = std::max(rayDebt - static_cast<i32>(kOcclusionRayBudget), 0);
        mixer.voices(voiceList);
        ++rayFrame;
        std::vector<Checked> now;
        std::vector<f32> audibility;
        for (const mkaudio::Emitter& e : emitters) {
            const auto before = std::find_if(checked.begin(), checked.end(), [&](const Checked& c) { return same(c.handle, e.handle); });
            now.push_back({e.handle, before == checked.end() ? 0u : before->frame});
            const auto voice = std::find_if(voiceList.begin(), voiceList.end(), [&](const VoiceInfo& v) { return same(v.handle, e.handle); });
            audibility.push_back(voice == voiceList.end() ? 0.0f : voice->audibility);
        }
        checked = std::move(now);
        for (size_t n = 0; n < emitters.size() && rayDebt < static_cast<i32>(kOcclusionRayBudget); ++n) {
            const size_t at = nextToCheck(audibility);
            if (checked[at].frame == rayFrame) break; // all had theirs
            checked[at].frame = rayFrame;
            const mkaudio::Emitter& e = emitters[at];
            const auto voice = std::find_if(voiceList.begin(), voiceList.end(), [&](const VoiceInfo& v) { return same(v.handle, e.handle); });
            const u32 ear = voice == voiceList.end() ? 0u : static_cast<u32>(voice->listener);
            const Vec3 from = ear < listeners.size() ? listeners[ear].position : listener;
            const Vec3 to = Vec3{e.position.x, e.position.y, e.position.z} - from;
            const f32 distance = length(to);
            mkaudio::Occlusion o;
            o.blocked = 0.0f;
            bool known = false;
            if (distance > kOcclusionNear * 2.0f) {
                const f32 shorter = (distance - kOcclusionNear) / distance;
                const EventDef* def = voice == voiceList.end() ? nullptr : mixer.event(voice->event);
                const f32 radius = std::max(def ? def->size : 0.0f, 0.3f);
                const Vec3 ahead = to * (1.0f / distance);
                const Vec3 right = normalize(cross(std::fabs(ahead.y) > 0.99f ? Vec3{1.0f, 0.0f, 0.0f} : Vec3{0.0f, 1.0f, 0.0f}, ahead)), up = cross(ahead, right);
                const Vec3 around[5] = {{}, right * radius, right * -radius, up * radius, up * -radius};
                const u32 count = desc.occlusionRays > 1 ? 5u : 1u;
                i32 rays = static_cast<i32>(count);
                u32 blocked = 0;
                for (u32 i = 0; i < count; ++i) {
                    physics::RayHit hit;
                    const Vec3 way = (to + around[i]) * shorter;
                    if (!world->castRay(from, way, hit)) continue;
                    ++blocked;
                    if (blocked == 1 && !file.materials.empty()) known = throughWalls(from, way, hit, o, rays);
                }
                o.blocked = static_cast<f32>(blocked) / static_cast<f32>(count);
                rayDebt += rays;
                spatial.rays += static_cast<u32>(rays);
            }
            if (known) mixer.setOcclusion(e.handle, o, ear);
            else if (ear == 0) mixer.setOcclusion(e.handle, o.blocked); // the event's own occlusionVolume and occlusionLowpass
            else {
                const EventDef* def = mixer.event(voice->event);
                mixer.setOcclusion(e.handle, {o.blocked, def ? def->occlusionVolume : 1.0f, def ? def->occlusionLowpass : 0.0f}, ear);
            }
        }
    }

    // A few mixed 3D voices per frame, in turn: a ray from the listener to the sound, stopping short of it
    void occlusion() {
        spatial.rays = spatial.occluded = 0;
        mixer.emitters(emitters);
        for (const mkaudio::Emitter& e : emitters) spatial.occluded += e.occlusion > 0.5f ? 1u : 0u;
        if (!world || emitters.empty()) return;
        if (desc.occlusionRays > 1 || !file.materials.empty() || !listeners.empty()) return partialOcclusion();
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
        const auto zoneAt = [&](Vec3 at) {
            i32 best = -1;
            f32 bestVolume = 0.0f;
            for (size_t i = 0; i < zones.size(); ++i) {
                const ReverbZone& z = zones[i];
                if (!inBox(at, z.center, z.rotation, z.half)) continue;
                const f32 volume = z.half.x * z.half.y * z.half.z;
                if (best < 0 || volume < bestVolume) {
                    best = static_cast<i32>(i);
                    bestVolume = volume;
                }
            }
            return best;
        };
        i32 best = zoneAt(listener);
        for (size_t i = 1; i < listeners.size(); ++i) { // several: the one with the most reverb
            const i32 other = zoneAt(listeners[i].position);
            if (other >= 0 && (best < 0 || zones[static_cast<size_t>(other)].reverb.wet > zones[static_cast<size_t>(best)].reverb.wet)) best = other;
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

    static std::vector<std::string> voiceLanguages() {
        const std::string dir = findAsset(std::string("assets/") + std::string(kVoices, 6)); // without the slash
        std::vector<std::string> out = dir.empty() ? std::vector<std::string>() : listDirectories(dir);
        std::erase_if(out, [](const std::string& name) { return !languageName(name); });
        return out;
    }

    // The language of clips that have none of their own (languageOf): the fallback when there are no recordings in the player's
    const std::string& spoken() const {
        const std::vector<std::string> all = voiceLanguages();
        return fallback.empty() || std::find(all.begin(), all.end(), language) != all.end() ? language : fallback;
    }

    // A clip name of the events file → the file to open, empty if there is none. in: the language whose folder it is from, empty = none
    std::string findClip(const std::string& written, std::string* in = nullptr) const {
        const std::string name = clipPath(written);
        if (!voiceClip(name)) return findAssetFile(name);
        const auto from = [&](const std::string& each) {
            std::string found = each.empty() ? std::string() : findAssetFile(mkaudio::voicePath(name, each));
            if (!found.empty() && in) *in = each;
            return found;
        };
        std::string found = from(language);
        if (found.empty()) found = from(fallback);
        if (found.empty()) found = findAssetFile(name);
        if (found.empty()) // better in another language than not at all
            for (const std::string& each : voiceLanguages())
                if (found = from(each); !found.empty()) break;
        return found;
    }

    // The language a voice clip is spoken in, by its file: which cue lines fit it. Empty: not from a language's folder
    std::string languageOf(const std::string& file) const {
        const auto at = clipLanguages.find(file);
        return at == clipLanguages.end() ? std::string() : at->second;
    }

    void resolve() {
        clipLanguages.clear();
        mkaudio::resolveClips(file, [this](const std::string& name) {
            std::string in, found = findClip(name, &in);
            if (!in.empty()) clipLanguages[found] = in;
            if (found.empty() && std::find(missingClips.begin(), missingClips.end(), name) == missingClips.end()) {
                MEALKIT_WARN("Audio: clip assets/%s not found", name.c_str());
                missingClips.push_back(name);
            }
            return found;
        });
    }

    void apply(mkaudio::EventFile&& read) {
        file = std::move(read);
        resolve();
        surfaceEvents.clear();
        for (const mkaudio::EventDef& e : file.events)
            for (const mkaudio::ParamDef& p : e.params)
                if (p.name == kSurfaceParam && !p.states.empty()) surfaceEvents.push_back(e.name);
        send();
    }

    void send() { // the file as it was read
        mixer.setBuses(file.buses);
        effects.clear();
        mixer.setLanguage(spoken());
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
    m->desc = desc;
    m->desc.maxListeners = std::clamp(desc.maxListeners, 1u, 4u);
    m->initRays = desc.occlusionRays;
    if (!m->openMixer()) return false;
    m->loadEvents();
    MEALKIT_INFO("Audio: %u Hz, %u channel(s), up to %u voices", m->mixer.sampleRate(), m->mixer.channels(), m->mixer.maxVoices());
    return true;
}

void Engine::shutdown() {
    m->dropListeners();
    m->mixer.shutdown();
    m->reapJobs(true);
    m->recording.reset();
    m->profiling = false;
    m->notices.clear();
    m->surfaceEvents.clear();
    m->file = {};
    m->preview = {};
    m->audition = {};
    m->effects.clear();
    m->loaded.clear();
    m->streams.clear();
    m->checked.clear();
    m->headphonesOn = false;
    m->inMixer = nullptr;
    m->wantedMusic.clear();
    m->doors.clear();
    m->kept.reset();
}

bool Engine::ready() const { return m->mixer.ready(); }

u64 Engine::render(f32* out, u64 frames) { return m->mixer.render(out, frames); }

Handle Engine::play(std::string_view event, Vec3 position, std::initializer_list<Param> params) {
    const Handle h = m->mixer.play(event, toMk(position), params);
    if (!m->surfaces.empty()) m->giveSurface(h, event, position, params);
    return h;
}

Handle Engine::play2D(std::string_view event, std::initializer_list<Param> params) { return m->mixer.play2D(event, params); }

Handle Engine::playWith(std::string_view event, const std::string& file, Vec3 position, std::initializer_list<Param> params) {
    const Handle h = m->mixer.playWith(event, file, toMk(position), params);
    if (!m->surfaces.empty()) m->giveSurface(h, event, position, params);
    return h;
}

Handle Engine::play2DWith(std::string_view event, const std::string& file, std::initializer_list<Param> params) { return m->mixer.play2DWith(event, file, params); }

void Engine::setParam(Handle h, std::string_view name, f32 value) { m->mixer.setParam(h, name, value); }

void Engine::setParam(Handle h, std::string_view name, std::string_view state) { m->mixer.setParam(h, name, state); }

void Engine::values(Handle h, std::vector<ValueInfo>& out) const { m->mixer.values(h, out); }

void Engine::parts(Handle h, std::vector<PartInfo>& out) const { m->mixer.parts(h, out); }

Playhead Engine::playhead(Handle h) const { return m->mixer.playhead(h); }

void Engine::setPosition(Handle h, Vec3 position) { m->mixer.setPosition(h, toMk(position)); }

std::vector<const EventDef*> Engine::dialogue(std::string_view name) const {
    std::vector<const EventDef*> out;
    if (name.empty()) return out;
    for (const EventDef& e : m->file.events)
        if (e.dialogue == name) out.push_back(&e);
    return out;
}

void Engine::setLanguage(std::string_view languageIn, std::string_view fallbackIn) {
    std::string language(languageIn), fallback(fallbackIn); // copies: they may be our own language() and fallbackLanguage()
    if (m->language == language && m->fallback == fallback) return;
    m->language = std::move(language);
    m->fallback = std::move(fallback);
    if (!ready()) return;
    m->mixer.setLanguage(m->spoken());
    const auto voice = [](const mkaudio::ClipRef& c) { return voiceClip(clipPath(c.name)); };
    const auto speaks = [&](const EventDef& e) {
        return std::any_of(e.clips.begin(), e.clips.end(), voice) || std::any_of(e.nodes.begin(), e.nodes.end(), [&](const mkaudio::NodeDef& n) {
                   return voice(n.clip) || std::any_of(n.clips.begin(), n.clips.end(), voice);
               });
    };
    if (std::none_of(m->file.events.begin(), m->file.events.end(), speaks)) return;
    m->resolve();
    m->mixer.setEvents(m->file.events);
}

const std::string& Engine::language() const { return m->language; }

const std::string& Engine::fallbackLanguage() const { return m->fallback; }

std::vector<std::string> Engine::voiceLanguages() const { return Impl::voiceLanguages(); }

f32 Engine::mouth(Handle h) const { return m->mixer.mouth(h); }

f32 Engine::mouthOf(std::string_view speaker) const { return m->mixer.mouthOf(speaker); }

MouthShape Engine::mouthShape(Handle h) const { return m->mixer.mouthShape(h); }

MouthShape Engine::mouthShapeOf(std::string_view speaker) const { return m->mixer.mouthShapeOf(speaker); }

void Engine::setDirection(Handle h, Vec3 forward) { m->mixer.setDirection(h, toMk(forward)); }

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
    // The mixer counts a bank without clips as loaded even if nobody loaded it, and it may get some when the file is read again
    const auto there = [&](const std::string& b) { return b.empty() || (std::find(m->loaded.begin(), m->loaded.end(), b) != m->loaded.end() && m->mixer.bankLoaded(b)); };
    if (old.empty() && std::all_of(banks.begin(), banks.end(), there)) return;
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

void Engine::loadBankAsync(std::string_view bank) {
    if (m->mixer.ready()) m->load(bank, false);
}

f32 Engine::bankProgress(std::string_view bank) const { return m->mixer.ready() ? m->mixer.bankProgress(bank) : 0.0f; }

bool Engine::bankLoading(std::string_view bank) const {
    return m->mixer.ready() && std::find(m->loaded.begin(), m->loaded.end(), bank) != m->loaded.end() && !m->mixer.bankLoaded(bank);
}

void Engine::unloadBank(std::string_view bank) { m->unload(bank); }

bool Engine::bankLoaded(std::string_view bank) const { return m->mixer.ready() && m->mixer.bankLoaded(bank); }

void Engine::banks(std::vector<BankInfo>& out) const { m->mixer.banks(out); }

void Engine::setGlobalParam(std::string_view name, f32 value) { m->mixer.setGlobalParam(name, value); }

void Engine::setGlobalParam(std::string_view name, std::string_view state) { m->mixer.setGlobalParam(name, state); }

void Engine::playMusic(std::string_view track) {
    if (musicTrack(track)) m->wantedMusic = track; // an unknown name changes nothing, the runtime warns
    m->mixer.playMusic(track);
}

void Engine::playMusic(std::string_view track, Quantize at) {
    if (musicTrack(track)) m->wantedMusic = track;
    m->mixer.playMusic(track, at);
}

void Engine::stopMusic(f32 fadeSeconds) {
    m->wantedMusic.clear();
    m->mixer.stopMusic(fadeSeconds);
}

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
    if (const std::shared_ptr<Listeners> owner = m_owner.lock(); owner && m_id) owner->remove(m_id);
    m_owner.reset();
    m_id = 0;
}

Subscription Engine::listen(u32 kinds, std::string_view name, Listener f) {
    Subscription s;
    Listeners& all = *m->listening;
    auto over = std::make_shared<std::vector<std::string>>();
    const u32 inMixer = m->mixer.listen(Impl::withStarts(kinds), name, Impl::noting(kinds, over, f));
    if (!inMixer) return s;
    s.m_id = all.next++;
    s.m_owner = m->listening;
    all.entries.push_back({s.m_id, inMixer, false, kinds, std::string(name), std::move(f), {}, {}, std::move(over)});
    return s;
}

Subscription Engine::listen(Handle handle, u32 kinds, Listener f) {
    Subscription s;
    Listeners& all = *m->listening;
    auto ended = std::make_shared<bool>(false);
    const u32 inMixer = m->mixer.listen(handle, kinds, [f, ended](const Notice& n) {
        if (n.kind == NoticeKind::Ended) *ended = true;
        f(n);
    });
    if (!inMixer) return s;
    s.m_id = all.next++;
    s.m_owner = m->listening;
    std::string event;
    for (const VoiceInfo& v : m->voicesNow())
        if (Impl::same(v.handle, handle)) event = v.event;
    all.entries.push_back({s.m_id, inMixer, true, kinds, std::move(event), std::move(f), handle, std::move(ended), {}});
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
    for (Impl::EffectValue& v : m->effects)
        if (v.bus == bus && v.effect == effect && v.key == key) {
            v.value = value;
            return;
        }
    m->effects.push_back({std::string(bus), std::string(effect), std::string(key), value});
}

void Engine::setOcclusionWorld(const physics::PhysicsWorld* world) { m->world = world; }

void Engine::setWallMaterials(std::function<std::string(u32 body)> surfaceOf) { m->surfaceOf = std::move(surfaceOf); }

void Engine::setOcclusionRays(u32 rays) { m->desc.occlusionRays = rays; }

void Engine::setReverbZones(const scene::Scene& scene) {
    std::vector<ReverbZone> zones;
    std::vector<Room> rooms;
    std::vector<Portal> portals;
    for (const scene::Entity& e : scene.entities) {
        if (e.is(kTypeSoundPortal)) portals.push_back(portalOf(e, scene::worldTransform(scene, e)));
        if (!e.is(scene::kTypeReverbZone)) continue;
        const scene::Transform t = scene::worldTransform(scene, e);
        if (std::string room = textField(e, kRoomField); !room.empty()) rooms.push_back({std::move(room), t.position, t.rotation, t.scale * 0.5f});
        const scene::ReverbZoneFields f = scene::readObject<scene::ReverbZoneFields>(e);
        zones.push_back({t.position, t.rotation, t.scale * 0.5f, {f.roomSize, f.damping, f.wet, f.width}, f.fade});
    }
    if (scene.entities.empty()) m->doors.clear(); // the match is over
    setReverbZones(std::move(zones));
    if (!rooms.empty() || !m->rooms.empty() || !portals.empty() || !m->portals.empty()) setRooms(std::move(rooms), std::move(portals));
}

void Engine::setRooms(std::vector<Room> rooms, std::vector<Portal> portals) {
    m->rooms = std::move(rooms);
    m->portals = std::move(portals);
    for (const auto& [name, open] : m->doors)
        for (Portal& p : m->portals)
            if (p.name == name) p.open = open;
    if (ready()) m->sendRooms();
}

void Engine::setPortalOpen(std::string_view name, f32 open) {
    open = std::clamp(open, 0.0f, 1.0f);
    const auto known = std::find_if(m->doors.begin(), m->doors.end(), [&](const auto& d) { return d.first == name; });
    if (known != m->doors.end()) known->second = open;
    else m->doors.emplace_back(name, open);
    for (Portal& p : m->portals)
        if (p.name == name) p.open = open;
    if (ready()) m->mixer.setPortalOpen(name, open);
}

void Engine::portals(std::vector<PortalInfo>& out) const {
    out.clear();
    for (const Portal& p : m->portals) {
        const Vec3 ahead = cross(p.right, p.up) * kPortalSide;
        out.push_back({p.name, p.open, std::string(m->roomAt(p.center + ahead)), std::string(m->roomAt(p.center - ahead)), p.center, p.right, p.halfWidth, p.halfHeight});
    }
}

std::string_view Engine::roomAt(Vec3 position) const { return m->roomAt(position); }

bool Engine::hasRooms() const { return !m->rooms.empty(); }

const std::vector<Room>& Engine::rooms() const { return m->rooms; }

std::vector<std::string> Engine::roomNames() const {
    std::vector<std::string> out;
    for (const Room& r : m->rooms)
        if (std::find(out.begin(), out.end(), r.name) == out.end()) out.push_back(r.name);
    return out;
}

std::string Engine::spatializerName() const { return m->headphonesOn ? m->spatializer->name() : std::string(); }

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
        s.name = textField(e, kSurfaceField);
        if (s.name.empty()) continue;
        const scene::Transform t = scene::worldTransform(scene, e);
        const auto half = [](f32 size, f32 scale) { return std::fabs(size * scale) * 0.5f; };
        s.center = t.position;
        s.half = {half(1.0f, t.scale.x), half(1.0f, t.scale.y), half(1.0f, t.scale.z)};
        s.inverse = {-t.rotation.x, -t.rotation.y, -t.rotation.z, t.rotation.w};
        if (e.is(scene::kTypeTilemap)) { // its position is a corner of the grid, and only solid cells are floor
            scene::Entity map = e;
            map.parent = 0;
            map.position = t.position;
            map.rotation = t.rotation;
            map.scale = t.scale;
            for (const scene::TileBox& box : scene::tilemapBoxes(map)) {
                Surface tile;
                tile.name = s.name;
                tile.center = box.center;
                tile.half = box.size * 0.5f;
                m->surfaces.push_back(std::move(tile));
            }
            continue;
        }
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
            s.model = true;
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
    m->surfaceOf = {};
    m->desc.occlusionRays = m->initRays;
    m->doors.clear();
    m->listeners.clear(); // setListener is one again
    setReverbZones(std::vector<ReverbZone>{});
    if (!m->rooms.empty() || !m->portals.empty()) setRooms({}, {});
    setSurfaces(scene::Scene{});
    stopMusic(0.0f);
    stopLines(0.0f);
    setBanks({});
    std::vector<SnapshotInfo> snapshots;
    m->mixer.snapshots(snapshots);
    for (const SnapshotInfo& s : snapshots) {
        if (s.output) continue; // the player's
        m->mixer.setSnapshot(s.name, false);
        m->mixer.setSnapshotIntensity(s.name, 1.0f);
    }
    m->mixer.resetMixParams(); // what the match's values did to buses and snapshots (their curves)
    if (!m->effects.empty()) m->mixer.setBuses(m->file.buses); // the values of the file again
    m->effects.clear();
    if (m->kept) { // the device is away: nothing of the match comes back with it
        m->kept->banks.clear();
        m->kept->params.clear();
        std::erase_if(m->kept->snapshots, [](const SnapshotInfo& s) { return !s.output; });
    }
    setSpatializer(nullptr); // last: with one, the device is opened again
}

void Engine::setListener(Vec3 position, Vec3 forward) {
    m->listener = position;
    m->forward = forward;
    m->listeners.clear();
    m->mixer.setListener(toMk(position), toMk(forward));
}

void Engine::setListeners(const std::vector<ListenerPose>& listeners) {
    if (listeners.empty()) return;
    m->listener = listeners[0].position;
    m->listeners.assign(listeners.begin(), listeners.begin() + static_cast<std::ptrdiff_t>(std::min<size_t>(listeners.size(), m->desc.maxListeners)));
    if (m->listeners.size() == 1) return setListener(listeners[0].position, listeners[0].forward);
    m->sendListeners();
}

void Engine::setMaxListeners(u32 count) {
    count = std::clamp(count, 1u, 4u);
    if (m->desc.maxListeners == count) return;
    m->desc.maxListeners = count;
    if (m->listeners.size() > count) m->listeners.clear(); // the next setListener(s) says where
    m->restart();
}

u32 Engine::maxListeners() const { return m->desc.maxListeners; }

void Engine::setSurround(bool on) {
    const Speakers speakers = on ? Speakers::Device : Speakers::Stereo;
    if (m->desc.speakers == speakers && !m->kept) return;
    m->desc.speakers = speakers;
    m->restart();
}

bool Engine::surround() const { return m->desc.speakers != Speakers::Stereo; }

void Engine::setHeadphones(bool on) { m->headphones = on; } // update() passes it on

bool Engine::headphones() const { return m->headphones; }

bool Engine::hasSpatializer() const { return m->spatializer != nullptr; }

void Engine::setSpatializer(std::shared_ptr<HeadphoneSpatializer> spatializer) {
    if (m->spatializer == spatializer) return;
    m->spatializer = std::move(spatializer);
    const std::shared_ptr<HeadphoneSpatializer> old = m->inMixer; // alive until no sound uses it
    m->updateHeadphones(); // at once when they are wanted: a restart in the next update() would end what the game starts now
    if (!m->inMixer || m->inMixer == m->spatializer) return;
    m->inMixer = nullptr;
    m->restart();
}

u32 Engine::channels() const { return m->mixer.channels(); }

Vec3 Engine::listener() const { return m->listener; }

std::vector<ListenerPose> Engine::listeners() const {
    if (!m->listeners.empty()) return m->listeners;
    return {{m->listener, m->forward}};
}

void Engine::setBusVolume(std::string_view name, f32 volume) {
    if (m->kept) // the device is away
        for (BusInfo& b : m->kept->buses)
            if (b.name == name) b.volume = volume;
    m->mixer.setBusVolume(name, volume);
}

void Engine::setVcaVolume(std::string_view name, f32 volume) {
    m->vcas.insert_or_assign(std::string(name), volume); // for when the device is opened again
    m->mixer.setVcaVolume(name, volume);
}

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
    m->updateHeadphones();
    if (m->profiling && m->time > m->profileUntil) setProfiling(false);
    m->mixer.update(dt);
    if (m->recording) m->recording->add(m->mixer, m->time);
    m->reapJobs(false);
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
    const std::string file = m->findClip(std::string(name));
    return !file.empty() && m->mixer.reloadClip(file);
}

bool Engine::startRecording(const SessionLimits& limits) {
    if (!ready()) return false;
    m->recording = std::make_unique<mkaudio::SessionRecorder>();
    m->recording->start(limits);
    return true;
}

void Engine::stopRecording() {
    if (m->recording) m->recording->stop(); // add() does nothing any more, and what there is stays
}

RecordingInfo Engine::recording() const {
    if (!m->recording) return {};
    return {m->recording->on(), m->recording->seconds(), m->recording->bytes(), m->recording->dropped()};
}

bool Engine::saveRecording(const std::string& path) const { return m->recording && writeTextFile(path, m->recording->save()); }

bool Engine::recordedChunks(u64 from, size_t maxBytes, RecordedChunks& out) const {
    if (!m->recording) return false;
    out = {};
    out.head = m->recording->head();
    out.data = m->recording->chunks(from, maxBytes, out.first, out.next);
    return true;
}

void Engine::setProfiling(bool on) {
    m->profileUntil = m->time + kProfileSeconds;
    if (on == m->profiling || (on && !ready())) return;
    m->profiling = on;
    m->mixer.setProfiling(on);
}

bool Engine::profiling() const { return m->profiling; }

CpuInfo Engine::cpu() const { return m->profiling ? m->mixer.cpu() : CpuInfo{}; }

void Engine::setClipDecoders(const Decoders* decoders) { g_decoders = decoders; }

bool Engine::playsOpus() { return g_decoders != nullptr; }

void Engine::setClipEncoder(ClipEncoder encoder) { encoderSlot() = std::move(encoder); }

const ClipEncoder& Engine::clipEncoder() { return encoderSlot(); }

std::string Engine::clipFile(std::string_view name) const { return m->findClip(std::string(name)); }

std::vector<std::string> Engine::eventNames() const { return m->mixer.eventNames(); }

Handle Engine::playFile(const std::string& file, f32 volume) { return m->mixer.playFile(file, volume); }

bool Engine::peaks(const std::string& file, u32 bins, std::vector<f32>& out, f64& seconds) const { return m->mixer.peaks(file, bins, out, seconds); }

const EventDef* Engine::event(std::string_view name) const { return m->mixer.event(name); }

void Engine::voices(std::vector<VoiceInfo>& out) const { m->mixer.voices(out); }
u32 Engine::openStream(std::string_view bus, u32 sampleRate, bool spatial) {
    const u32 inMixer = m->mixer.openStream(bus, sampleRate, spatial);
    if (!inMixer) return 0;
    m->streams.push_back({m->nextStream++, inMixer, std::string(bus), sampleRate, spatial});
    return m->streams.back().id;
}
void Engine::setStreamPosition(u32 stream, Vec3 position, f32 minDistance, f32 maxDistance) {
    if (const Impl::Stream* s = m->stream(stream)) m->mixer.setStreamPosition(s->mixerId, toMk(position), minDistance, maxDistance);
}
u32 Engine::pushStream(u32 stream, const f32* mono, u32 frames) {
    const Impl::Stream* s = m->stream(stream);
    return s ? m->mixer.pushStream(s->mixerId, mono, frames) : 0u;
}
u32 Engine::streamBuffered(u32 stream) const {
    const Impl::Stream* s = m->stream(stream);
    return s ? m->mixer.streamBuffered(s->mixerId) : 0u;
}
void Engine::closeStream(u32 stream) {
    if (const Impl::Stream* s = m->stream(stream)) {
        m->mixer.closeStream(s->mixerId);
        std::erase_if(m->streams, [&](const Impl::Stream& each) { return each.id == stream; });
    }
}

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

    // For a dialogue: its conditions compare words as words, so any will do (the speaker, a state)
    bool readWord() {
        char* end = nullptr;
        value = static_cast<f32>(std::strtod(text.c_str(), &end));
        state = !text.empty() && *end;
        return !text.empty();
    }
};

std::string place(Vec3 p) { // to the millimetre in large worlds, which number() isn't
    char buf[96];
    std::snprintf(buf, sizeof(buf), ",\"x\":%.7g,\"y\":%.7g,\"z\":%.7g", p.x, p.y, p.z);
    return buf;
}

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

live::Response liveLanguage(Engine& engine, const std::string& body) {
    std::string name;
    for (const auto& [key, value] : formFields(body))
        if (key == "language") name = value;
    if (name.empty()) return failed(400, "language is missing");
    const std::vector<std::string> all = engine.voiceLanguages();
    if (std::find(all.begin(), all.end(), name) == all.end()) return failed(404, "no folder assets/voices/" + name);
    engine.setLanguage(name, engine.fallbackLanguage().empty() ? engine.language() : engine.fallbackLanguage());
    live::Response r;
    r.body = "{\"ok\":true}";
    return r;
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
            if (!track.empty() && track != now.track && track != now.playlist) return failed(400, "music '" + track + "' isn't playing: start it first");
            if (!engine.musicGoTo(section, point)) return failed(404, "no section '" + section + "' in the music that plays (saved?)");
        } else if (point) engine.playMusic(track, *point);
        else engine.playMusic(track); // at its own transition
    }
    live::Response r;
    r.body = "{\"ok\":true}";
    return r;
}

std::string base64(const std::string& bytes) {
    constexpr const char* kDigits = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve((bytes.size() + 2) / 3 * 4);
    for (size_t i = 0; i < bytes.size(); i += 3) {
        const size_t n = std::min<size_t>(3, bytes.size() - i);
        u32 v = 0;
        for (size_t k = 0; k < 3; ++k) v = v << 8 | (k < n ? static_cast<u8>(bytes[i + k]) : 0u);
        for (size_t k = 0; k < 4; ++k) out += k <= n ? kDigits[v >> (18 - 6 * k) & 63] : '=';
    }
    return out;
}

// Files in answers: a reader with more than 4 MB waiting is cut off (live::Server), and base64 adds a third
constexpr size_t kRecordAnswer = 760u << 10; // with base64 under 1 MB, beside a small head
constexpr size_t kEncodeAnswer = 5u << 19;   // 2.5 MiB
constexpr size_t kEncodeSource = 32u << 20;  // encoding holds the frame up: about 5 minutes of mono

live::Response liveRecord(Engine& engine, const std::string& body) {
    std::string on;
    SessionLimits limits;
    for (const auto& [key, value] : formFields(body)) {
        if (key == "on") on = value;
        else if (key == "audio") limits.audio = value == "1";
        else if (key == "maxSeconds") {
            char* end = nullptr;
            const f32 seconds = std::strtof(value.c_str(), &end);
            if (value.empty() || *end || !(seconds >= 10.0f && seconds <= 7200.0f)) return failed(400, "maxSeconds is a number from 10 to 7200");
            limits.maxSeconds = seconds;
        }
    }
    if (on != "0" && on != "1") return failed(400, "on is 0 or 1");
    if (on == "1") engine.startRecording(limits);
    else engine.stopRecording();
    live::Response r;
    r.body = "{\"ok\":true}";
    return r;
}

live::Response liveRecordData(Engine& engine, const std::string& query) {
    u64 from = 0;
    for (const auto& [key, value] : formFields(query))
        if (key == "chunk") from = std::strtoull(value.c_str(), nullptr, 10);
    RecordedChunks chunks;
    if (!engine.recordedChunks(from, kRecordAnswer, chunks)) return failed(404, "nothing was recorded");
    live::Response r;
    r.body = "{\"ok\":true,\"first\":" + std::to_string(chunks.first) + ",\"next\":" + std::to_string(chunks.next) + ",\"head\":\"" + base64(chunks.head) +
             "\",\"data\":\"" + base64(chunks.data) + "\"}";
    return r;
}

live::Response liveEncode(Engine& engine, const std::string& body) {
    std::string clip, codec, wav, out, error;
    for (const auto& [key, value] : formFields(body)) {
        if (key == "clip") clip = value;
        else if (key == "codec") codec = value;
    }
    if (clip.empty() || codec.empty()) return failed(400, "give clip and codec");
    const std::string file = clip.find("..") == std::string::npos ? engine.clipFile(clip) : std::string();
    if (file.empty()) return failed(404, "no clip assets/" + clip);
    if (!Engine::clipEncoder()) return failed(400, "this program has no encoder (a development build has one; in the editor press Play once)");
    if (!readTextFile(file, wav)) return failed(404, "cannot read assets/" + clip);
    if (wav.size() > kEncodeSource) return failed(413, "the clip is over " + std::to_string(kEncodeSource >> 20) + " MiB");
    if (wav.size() < 12 || wav.compare(0, 4, "RIFF") != 0 || wav.compare(8, 4, "WAVE") != 0) return failed(400, "assets/" + clip + " is not a WAV file"); // before "none" hands it back
    if (!Engine::clipEncoder()(wav, codec, out, error)) return failed(400, error);
    if (out.size() > kEncodeAnswer) return failed(413, "the encoded clip is too long to send");
    live::Response r;
    r.body = "{\"ok\":true,\"before\":" + std::to_string(wav.size()) + ",\"after\":" + std::to_string(out.size()) + ",\"data\":\"" + base64(out) + "\"}";
    return r;
}

live::Response liveProfile(Engine& engine, const std::string& body) {
    std::string on;
    for (const auto& [key, value] : formFields(body))
        if (key == "on") on = value;
    if (on != "0" && on != "1") return failed(400, "on is 0 or 1");
    engine.setProfiling(on == "1");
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
            if (!def && (req.path != "say" || engine.dialogue(event).empty())) {
                r.status = 404;
                r.body = "{\"ok\":false,\"error\":" + live::jsonString("no event '" + event + "' (saved?)") + "}";
                return r;
            }
            for (LiveParam& p : params)
                if (!(def ? p.read(*def) : p.readWord())) {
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
        if (req.method == "POST" && req.path == "language") return liveLanguage(engine, req.body);
        if (req.method == "POST" && req.path == "output") return liveOutput(engine, req.body);
        if (req.method == "POST" && req.path == "music") return liveMusic(engine, req.body);
        if (req.method == "POST" && req.path == "record") return liveRecord(engine, req.body);
        if (req.method == "POST" && req.path == "profile") return liveProfile(engine, req.body);
        if (req.method == "POST" && req.path == "encode") return liveEncode(engine, req.body);
        if (req.method == "GET" && req.path == "record/data") return liveRecordData(engine, req.query);
        if (req.method == "GET" && req.path == "record") {
            const RecordingInfo info = engine.recording();
            char seconds[32];
            std::snprintf(seconds, sizeof(seconds), "%.1f", info.seconds);
            r.body = std::string("{\"on\":") + (info.on ? "true" : "false") + ",\"seconds\":" + seconds + ",\"bytes\":" + std::to_string(info.bytes) +
                     ",\"dropped\":" + std::to_string(info.dropped) + "}";
            return r;
        }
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
                if (engine.hasRooms()) out += ",\"room\":" + live::jsonString(voices[i].room) + ",\"path\":\"" + (voices[i].viaPortal ? "portal" : "direct") + "\"";
                out += ",\"listener\":" + std::to_string(voices[i].listener) + ",\"blocked\":" + number(voices[i].blocked);
                if (!voices[i].clip.empty()) out += ",\"clip\":" + live::jsonString(voices[i].clip);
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
                   ",\"zone\":" + live::jsonString(sp.zone) + ",\"surface\":" + live::jsonString(sp.surface) + ",\"surfaceEvent\":" + live::jsonString(sp.surfaceEvent) + ",\"rooms\":" + stringArray(engine.roomNames()) + ",\"portals\":[";
            std::vector<PortalInfo> portals;
            engine.portals(portals);
            for (size_t i = 0; i < portals.size(); ++i)
                out += std::string(i ? "," : "") + "{\"name\":" + live::jsonString(portals[i].name) + ",\"open\":" + number(portals[i].open) + ",\"a\":" +
                       live::jsonString(portals[i].a) + ",\"b\":" + live::jsonString(portals[i].b) + place(portals[i].center) + ",\"hw\":" + number(portals[i].halfWidth) +
                       ",\"hh\":" + number(portals[i].halfHeight) + ",\"yaw\":" + number(std::atan2(-portals[i].right.z, portals[i].right.x)) + "}";
            out += "],\"roomBoxes\":[";
            for (const Room& room : engine.rooms()) {
                const Vec3 right = rotate(room.rotation, Vec3{1.0f, 0.0f, 0.0f});
                out += std::string(&room != engine.rooms().data() ? "," : "") + "{\"room\":" + live::jsonString(room.name) + place(room.center) + ",\"hx\":" + number(room.half.x) +
                       ",\"hy\":" + number(room.half.y) + ",\"hz\":" + number(room.half.z) + ",\"yaw\":" + number(std::atan2(-right.z, right.x)) + "}";
            }
            out += "],\"listeners\":[";
            const std::vector<ListenerPose> ears = engine.listeners();
            for (size_t i = 0; i < ears.size(); ++i)
                out += std::string(i ? "," : "") + "{\"listener\":" + std::to_string(i) + place(ears[i].position) + ",\"yaw\":" + number(std::atan2(ears[i].forward.x, ears[i].forward.z)) + "}";
            out += "],\"spatializer\":" + live::jsonString(engine.spatializerName()) + ",\"channels\":" + std::to_string(engine.channels()) + "}";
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
            for (size_t i = 0; i < lines.size(); ++i) {
                out += std::string(i ? "," : "") + "{\"event\":" + live::jsonString(lines[i].event) + ",\"playing\":" +
                       (lines[i].playing ? "true" : "false") + ",\"priority\":" + std::to_string(lines[i].priority) +
                       ",\"waited\":" + number(lines[i].waited);
                if (!lines[i].dialogue.empty()) out += ",\"dialogue\":" + live::jsonString(lines[i].dialogue);
                if (!lines[i].speaker.empty())
                    out += ",\"speaker\":" + live::jsonString(lines[i].speaker) + ",\"mouth\":" + number(lines[i].playing ? engine.mouthOf(lines[i].speaker) : 0.0f);
                out += "}";
            }
            out += "],\"language\":" + live::jsonString(engine.language()) + ",\"voiceLanguages\":" + stringArray(engine.voiceLanguages()) + ",\"subtitles\":[";
            const std::vector<Subtitle>& subtitles = engine.subtitles();
            for (size_t i = 0; i < subtitles.size(); ++i)
                out += std::string(i ? "," : "") + "{\"key\":" + live::jsonString(subtitles[i].key) + ",\"speaker\":" + live::jsonString(subtitles[i].speaker) +
                       ",\"left\":" + number(subtitles[i].secondsLeft) + "}";
            out += "],\"banks\":[";
            std::vector<BankInfo> banks;
            engine.banks(banks);
            for (size_t i = 0; i < banks.size(); ++i)
                out += std::string(i ? "," : "") + "{\"name\":" + live::jsonString(banks[i].name) + ",\"loaded\":" +
                       (banks[i].loaded ? "true" : "false") + ",\"events\":" + std::to_string(banks[i].events) +
                       ",\"bytes\":" + std::to_string(banks[i].bytes) +
                       (engine.bankLoading(banks[i].name) ? ",\"progress\":" + number(engine.bankProgress(banks[i].name)) : "") + "}";
            out += "]";
            if (engine.profiling()) {
                engine.setProfiling(true); // somebody still looks
                const CpuInfo cpu = engine.cpu();
                out += ",\"cpu\":{\"load\":" + number(cpu.load) + ",\"loadMax\":" + number(cpu.loadMax) + ",\"overruns\":" + std::to_string(cpu.overruns) +
                       ",\"voicesUs\":" + number(cpu.voicesUs) + ",\"buses\":[";
                for (const mkaudio::BusCpu& b : cpu.buses)
                    out += std::string(&b != cpu.buses.data() ? "," : "") + "{\"name\":" + live::jsonString(b.name) + ",\"filterUs\":" + number(b.filterUs) +
                           ",\"eqUs\":" + number(b.eqUs) + ",\"compressorUs\":" + number(b.compressorUs) + ",\"echoUs\":" + number(b.echoUs) + ",\"reverbUs\":" +
                           number(b.reverbUs) + ",\"limiterUs\":" + number(b.limiterUs) + ",\"effectsUs\":" + number(b.effectsUs) + ",\"maxUs\":" + number(b.maxUs) + "}";
                out += "]}";
            }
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
