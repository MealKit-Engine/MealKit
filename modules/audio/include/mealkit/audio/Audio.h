#pragma once

#include "mealkit/core/Math.h"

#include <mkaudio/Mixer.h>
#include <mkaudio/Session.h>
#include <mkaudio/Spatializer.h>

#include <deque>
#include <functional>
#include <initializer_list>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// Sound (docs/CODING_MODEL.md "How to play sounds"): a sound event name + one parameter.
//   ctx.audio.play("hit", position, {{"speed", 6.0f}});   // view/ only. sim/ only leaves tick events (SimCheck blocks audio/ headers)
// Events are in assets/sounds.events (edited by the authoring tool MkAudio, format in runtime mkaudio/Events.h): clips, containers (random / switch / blend),
// random volume/pitch, parameter curves, attenuation distance, buses, priority, concurrency limit and what to cut on overflow, cooldown, subtitles.
// View-only (outside the content hash), so edits during play are heard immediately.
// Voice management (cap on actually mixed voices, virtual voices, same-frame grouping) is the engine's job. The game doesn't choose.
// Layers (docs/DECISIONS.md 2026-10-26 audio runtime): mixing, voices, buses, containers, and the event file format are done by the runtime mkaudio
// (separate repo MkAudio, third_party/mkaudio), and this folder is the glue layer: finding and reloading files, clip asset paths, logging,
// profile markers, live connection service audio/ (the authoring tool plays in a running game and sees state).
// Spatial glue (docs/ROADMAP.md "Spatial audio and interactive music"): occlusion rays through the match's physics world (setOcclusionWorld) and
// scene reverb zones (setReverbZones) become the runtime's per-voice occlusion and reverb values. Both only read; nothing here touches the simulation.
// Rooms and portals (zones with a room name, sound_portal objects) and floor materials come from the scene the same way.
namespace mealkit::live {
class Server;
}
namespace mealkit::physics {
class PhysicsWorld;
}
namespace mealkit::scene {
struct Entity;
struct Scene;
}

namespace mealkit::audio {

inline constexpr const char* kEventsFile = "sounds.events";    // relative to assets
inline constexpr const char* kOldSoundTable = "sounds.table"; // format up to 0.5.1: if still present, read with a warning (upgrade_project migrates it)

// Use the runtime's value types as is (playback handle, parameters, event definitions, [Sound] panel info)
using Param = mkaudio::Param;
using mkaudio::stateParam;          // a parameter by the name of a state of the event: play("step", at, {stateParam("surface", "wood")})
using Handle = mkaudio::Handle;     // one playing sound. Becomes invalid when it ends or is cut (later calls are ignored)
using EventDef = mkaudio::EventDef;
using ParamDef = mkaudio::ParamDef; // a declared parameter of an event: range, states, where the value comes from
using ValueInfo = mkaudio::ValueInfo; // a parameter or modulator of a playing sound and its value now
using MouthShape = mkaudio::MouthShape; // open, and the five vowels' shares of it (0..1)
using PartInfo = mkaudio::PartInfo; // a clip that plays inside a sound (one of its tracks, groups, start or end parts)
using Playhead = mkaudio::Playhead; // where a sound is, in its clip or on its timeline
using VoiceInfo = mkaudio::VoiceInfo;
using Audition = mkaudio::Audition; // events and buses a tool mutes or solos while it listens
using CullInfo = mkaudio::CullInfo; // reason is an English word from the runtime (the editor [Sound] panel translates it)
using BusInfo = mkaudio::BusInfo;
using Subtitle = mkaudio::Subtitle; // a sound with a subtitle played (same keys merge into one line and extend the time)
using Stats = mkaudio::Stats;
using Quantize = mkaudio::Quantize;   // where a music switch or stinger lands: Immediate, Beat, Bar
using MusicInfo = mkaudio::MusicInfo;
using MusicDef = mkaudio::MusicDef;   // a track or playlist of the events file: its sections, jumps, stems
using SnapshotInfo = mkaudio::SnapshotInfo;
using EffectInfo = mkaudio::EffectInfo; // an effect of a bus (BusInfo::effects)
using HdrInfo = mkaudio::HdrInfo;       // a bus with HDR: how loud its loudest sound is
using LineInfo = mkaudio::LineInfo; // a dialogue line (say): the playing one or a waiting one
using SessionLimits = mkaudio::SessionLimits; // of a recording: bytes, seconds, frames per second, with sound or not
using CpuInfo = mkaudio::CpuInfo;   // load of the audio thread and what the buses cost
using Decoders = mkaudio::Decoders; // reads more kinds of clip files (Opus: the opt-in library mealkit_audio_opus)
using BankInfo = mkaudio::BankInfo; // clips that are in memory together (event key "bank")
using ReverbParams = mkaudio::ReverbParams;
// What Engine::listen tells: a sound started, ended or passed a marker, the music's beats, bars and markers
using Notice = mkaudio::Notice;
using NoticeKind = mkaudio::NoticeKind;
using EndReason = mkaudio::EndReason;
using Listener = mkaudio::Listener;
using mkaudio::noticeBit; // the kinds to hear: noticeBit(NoticeKind::MusicBeat) | noticeBit(NoticeKind::MusicBar)

inline constexpr u32 kOcclusionRaysPerFrame = 4; // mixed 3D voices checked per frame (in turn), a ray each
inline constexpr u32 kOcclusionRayBudget = 8;    // rays per frame on average when a voice needs several (EngineDesc::occlusionRays 5, or materials)
inline constexpr u32 kMaxWalls = 3;              // that a sound is followed through (materials of sounds.events)
using Speakers = mkaudio::Speakers;              // Stereo, or Device: 5.1 or 7.1 when the device has it

// Reverb zone in world coordinates (scene reverb_zone object)
struct ReverbZone {
    Vec3 center;
    Quat rotation;
    Vec3 half; // half size
    ReverbParams reverb;
    f32 fade = 0.8f;
};

// A room: boxes with the same name are one room. A point is in the smallest box that holds it; no box = outside
struct Room {
    std::string name;
    Vec3 center;
    Quat rotation;
    Vec3 half;
};
// A door or window: a rectangle that sound comes through from the room behind it to the one in front (scene sound_portal object)
struct Portal {
    std::string name;
    Vec3 center;
    Vec3 right{1.0f, 0.0f, 0.0f}, up{0.0f, 1.0f, 0.0f}; // unit
    f32 halfWidth = 0.5f, halfHeight = 1.0f;
    f32 open = 1.0f; // 0 closed .. 1 open
};
struct PortalInfo {
    std::string name;
    f32 open = 1.0f;
    std::string a, b; // the rooms on its two sides, empty = outside. The same on both: it does nothing
    Vec3 center, right;
    f32 halfWidth = 0.0f, halfHeight = 0.0f;
};

struct ListenerPose {
    Vec3 position;
    Vec3 forward{0.0f, 0.0f, 1.0f};
    Vec3 up{0.0f, 1.0f, 0.0f};
};

// HRTF, directions for headphones: given to Engine::setSpatializer by the opt-in library mealkit_hrtf (mealkit/audio/Hrtf.h)
class HeadphoneSpatializer : public mkaudio::Spatializer {
public:
    enum class State : u8 { Unloaded, Loading, Ready, Failed };
    virtual State state() const = 0;
    virtual void load() = 0; // starts in the background, after open()
};

struct SpatialStats {
    u32 rays = 0;         // occlusion rays this frame
    u32 occluded = 0;     // mixed 3D voices currently behind something
    std::string zone;     // reverb zone the listener is in (index as text, empty if none)
    std::string surface, surfaceEvent; // the last floor material a sound got, and the sound. Empty: none yet, or an unmarked floor
};

inline constexpr const char* kSurfaceParam = "surface"; // an event's parameter of this name gets the floor material (Engine::surfaceAt)

// What setSurfaces asks for the shapes of scene objects, so this module needs no asset module. game::setSceneSounds fills it
struct SurfaceShapes {
    std::function<bool(const std::string& model, Vec3& min, Vec3& max)> modelBounds;     // model space. false: not known, the object's own box counts
    std::function<bool(const scene::Entity& terrain, f32 x, f32 z, f32& y)> terrainHeight; // world height. false: outside
};

// Holds a listener: it hears nothing more once this is gone. Keep it in the object the callback uses. May outlive the Engine
struct Listeners;
class Subscription {
public:
    Subscription() = default;
    ~Subscription() { reset(); }
    Subscription(Subscription&& other) noexcept;
    Subscription& operator=(Subscription&& other) noexcept;
    void reset();
    explicit operator bool() const { return m_id != 0 && !m_owner.expired(); }

private:
    friend class Engine;
    std::weak_ptr<Listeners> m_owner;
    u32 m_id = 0;
};

// A notice in the list tools read (Engine::recordNotices)
struct NoticeInfo {
    u64 number = 0; // counts up from 1
    Notice notice;
};

inline constexpr f64 kRecordSeconds = 5.0;            // notices are recorded for this long after the last recordNotices()
inline constexpr size_t kMaxRecorded = 256;
inline constexpr f64 kProfileSeconds = 5.0;           // setProfiling(true) holds for this long

// A recording of what the mixer did (startRecording)
struct RecordingInfo {
    bool on = false;
    f64 seconds = 0.0; // that are kept
    u64 bytes = 0;
    u64 dropped = 0;   // chunks of a second that went from the start because of the limits
};
// Whole chunks of it: head + data is a file, and the data of the next call goes behind
struct RecordedChunks {
    u64 first = 0, next = 0; // number of the first chunk in data, and the one to ask for next. They count on when old chunks go
    std::string head, data;
};
// A WAV file as another codec ("vorbis 5", "opus 32", "adpcm", "none") -> a file. The cook step's encoders, given by the game module
using ClipEncoder = std::function<bool(const std::string& wav, const std::string& codec, std::string& out, std::string& error)>;

inline constexpr f64 kPreviewSeconds = 5.0;           // a preview ends when its tool is silent for this long
inline constexpr size_t kPreviewMaxText = 4u << 20;   // bytes of an events file taken for a preview

// The unsaved events file of a tool (MkAudio) that is heard instead of the one on disk
struct PreviewInfo {
    std::string session;    // the tool's word for itself, empty = none
    f64 secondsLeft = 0.0;  // until it ends by itself
};

struct EngineDesc {
    u32 maxVoices = 32; // number of actually mixed voices (project setting audioVoices)
    bool muted = false; // muted from the start (join windows of editor multiplayer play)
    bool noDevice = false; // mixes without an output device (tests)
    Speakers speakers = Speakers::Stereo;
    u32 maxListeners = 1;  // up to 4 (setListeners)
    u32 occlusionRays = 1; // rays to a sound: 1 = behind a wall or not, 5 = also how much of it is hidden
    // init() and changed events don't wait for their clips: they are decoded on the job workers, bank or not (bankLoaded("") is true when those without
    // one are there), and from a pack the files of music and streams are read there too. A sound or track that needs one begins a moment later
    bool background = false;
};

class Engine {
public:
    Engine();
    ~Engine();
    Engine(const Engine&) = delete;
    Engine& operator=(const Engine&) = delete;

    // Opens the default output device. false if there's no device (all later calls do nothing — the game runs without sound).
    bool init(const EngineDesc& desc = {});
    void shutdown();
    bool ready() const;
    // EngineDesc::noDevice only: mixes the next frames (interleaved, channels() each) and moves the clock of the sounds on, which otherwise stands
    // still. Returns the frames written
    u64 render(f32* out, u64 frames);

    // Plays a sound event. The actual start happens in update() (if the same event is played many times in one frame, up to the limit, loudest first).
    // An event with a parameter "surface" that has states gets the floor under the position (surfaceAt), unless params give one
    Handle play(std::string_view event, Vec3 position, std::initializer_list<Param> params = {});
    Handle play2D(std::string_view event, std::initializer_list<Param> params = {}); // no position (UI, background music)
    // The event with a sound file the game chose (a recording of the player, a downloaded line; a full path). It plays in place of the event's part
    // called "slot", or without one of every clip that would play; bus, effects and 3D are the event's (mkaudio::Mixer::playWith)
    Handle playWith(std::string_view event, const std::string& file, Vec3 position, std::initializer_list<Param> params = {});
    Handle play2DWith(std::string_view event, const std::string& file, std::initializer_list<Param> params = {});
    void setParam(Handle handle, std::string_view name, f32 value);
    void setParam(Handle handle, std::string_view name, std::string_view state); // by the name of a state: "wood". One the event's parameter doesn't have is ignored: the value stays
    // What moves in a playing sound now: its parameters (after range and speed) and modulators. Empty before the first update() and once it ended
    void values(Handle handle, std::vector<ValueInfo>& out) const;
    // The clips it plays now (or is about to: PartInfo::waiting), and where it is. Empty and not valid when it isn't mixed or ended
    void parts(Handle handle, std::vector<PartInfo>& out) const;
    Playhead playhead(Handle handle) const;
    void setPosition(Handle handle, Vec3 position);
    void setDirection(Handle handle, Vec3 forward); // where it faces, for events with a cone. Without a call it sounds the same all around
    void stop(Handle handle, f32 fadeSeconds = 0.0f);
    void stopAll();
    bool playing(Handle handle) const;
    // Dialogue: lines play one at a time and wait for each other. The higher priority goes first and interrupts a lower one; a line that waited
    // longer than its event's lineWait is dropped. The subtitle shows when the line starts. stopAll() stops them too
    // event may also be a dialogue: events with "dialogue <name>" are its lines, and the one whose conditions fit the parameters best is said:
    //   ctx.audio.say("greet", at, {stateParam("speaker", "guard"), {"health", 0.2f}});
    void say(std::string_view event, Vec3 position, std::initializer_list<Param> params = {});
    void say2D(std::string_view event, std::initializer_list<Param> params = {});
    void stopLines(f32 fadeSeconds = 0.1f); // the one playing and all that wait
    std::vector<const EventDef*> dialogue(std::string_view name) const; // its lines. Empty: no such dialogue
    // Clips named "voices/..." are looked up in voices/<language>/..., then voices/<fallback>/..., then as written, then in the
    // other languages' folders. A line that plays ends in the old language. The settings module calls it with the player's choice
    void setLanguage(std::string_view language, std::string_view fallback = {});
    const std::string& language() const;
    const std::string& fallbackLanguage() const;
    std::vector<std::string> voiceLanguages() const; // folders of assets/voices/ named like a language ("en", "pt-BR")
    // How far the mouth is open, 0..1, from the loudness of the recording. Only for events with "mouth true"; 0 otherwise. For the picture only
    f32 mouth(Handle handle) const;
    f32 mouthOf(std::string_view speaker) const; // of the line this speaker says now
    // The same with the vowel it hears in the recording, in any language. asset::setMouth(model.morphs, weights, shape) puts it on a face
    MouthShape mouthShape(Handle handle) const;
    MouthShape mouthShapeOf(std::string_view speaker) const;
    void lines(std::vector<LineInfo>& out) const; // the one playing first, then the waiting ones in the order they will play

    // Banks: clips of events with a bank are in memory only while it is loaded. An event of a bank that isn't loaded still plays, read from
    // disk with a warning. setBanks: exactly these are loaded afterwards (what stays is not decoded again; the new ones are loaded before the
    // old ones are freed). Loading returns when the clips are decoded, so call it in GameInstance::start, behind the loading screen
    void setBanks(const std::vector<std::string>& banks);
    void loadBank(std::string_view bank);
    // In the background: returns at once, so a loading screen can go on moving until bankProgress() is 1. Events of the bank play meanwhile, read
    // from disk. loadBank() or setBanks() with the bank wait for the rest. In browsers it is decoded in update(), a little per frame
    void loadBankAsync(std::string_view bank);
    f32 bankProgress(std::string_view bank) const; // 0..1. 1: loaded, also when a clip is missing (a warning in the log)
    bool bankLoading(std::string_view bank) const;
    void unloadBank(std::string_view bank);
    bool bankLoaded(std::string_view bank) const;
    void banks(std::vector<BankInfo>& out) const; // the banks events name (an empty name: events without one)

    // Value used when an event looks up an unknown parameter (e.g. "music_intensity"); also music stem parameters (e.g. "tension"), and what the
    // curves of a "mixbus" or "snapshot" block go by: a game value then moves a bus or a snapshot's intensity (resetMatch forgets those)
    void setGlobalParam(std::string_view name, f32 value);
    void setGlobalParam(std::string_view name, std::string_view state); // each event looks the state up in its own parameter (one weather for all)

    // PCM streams for sound the game makes itself (voice chat): mono floats played on a bus. See mkaudio::Mixer::openStream
    // spatial: placed with setStreamPosition and heard through the listener (setListener), like a 3D sound
    u32 openStream(std::string_view bus, u32 sampleRate = 48000, bool spatial = false);
    void setStreamPosition(u32 stream, Vec3 position, f32 minDistance = 1.0f, f32 maxDistance = 25.0f);
    u32 pushStream(u32 stream, const f32* mono, u32 frames);
    u32 streamBuffered(u32 stream) const;
    void closeStream(u32 stream);
    // Microphone (mkaudio::Capture): mono 48 kHz floats. Opens only when asked, and closeCapture() stops the device
    static std::vector<std::string> captureDevices();
    // False if there is no microphone or the person has not allowed it yet: on Android the first call shows the permission prompt
    // and microphonePending() stays true until they answer, so the caller tries again later (voice::Device does, once a second)
    bool openCapture(const std::string& device = {});
    bool microphonePending() const;
    u32 readCapture(f32* out, u32 maxFrames);
    void closeCapture();

    // Music (assets/sounds.events "music <name>"): switches at the track's transition point (next bar by default) with a short crossfade
    void playMusic(std::string_view track);
    void playMusic(std::string_view track, Quantize at);
    void stopMusic(f32 fadeSeconds = 1.0f);
    Handle stinger(std::string_view event, Quantize at = Quantize::Beat, std::initializer_list<Param> params = {}); // 2D, on the music's beat
    MusicInfo music() const;
    // A track with sections ("section <id> <seconds>" lines) moves through them by itself, by its jump lines and the global parameters they ask for:
    // say what happens ("threat" is "boss"), not where to go. musicGoTo is for the rest, a cutscene for example. keep: lands on the same bar and beat.
    // at: Bar if left out. false: the track that plays has no such section. View only: players may hear different sections
    bool musicGoTo(std::string_view section, std::optional<Quantize> at = {}, bool keep = false);
    void musicNext(Quantize at = Quantize::Bar); // the next track of the playlist that plays (a "music" block with a "tracks" line)
    const MusicDef* musicTrack(std::string_view name) const; // of the events file, nullptr if it isn't there
    // Callbacks. Listeners run at the end of update(), so they come after the frame's ticks and never inside play() or stop(); they may play, stop and
    // listen. View only: feeding one into the tick input makes a match differ from its replay. Rules that follow the music count ticks (bpm and
    // tick rate are known). Without an output device no time passes for sounds, so nothing may wait for one.
    //   m_beat = ctx.audio.listen(noticeBit(NoticeKind::MusicBeat), "", [this](const Notice& n) { m_flash = 1.0f; });
    // kinds: noticeBit of each, combined with |. name: an event or track, empty = all
    [[nodiscard]] Subscription listen(u32 kinds, std::string_view name, Listener f);
    [[nodiscard]] Subscription listen(Handle handle, u32 kinds, Listener f); // of one sound. Over by itself after its Ended
    // For tools: keeps the last kMaxRecorded notices while this is called at least every kRecordSeconds of update().
    // Returns the number of the newest one so far
    u64 recordNotices();
    const std::deque<NoticeInfo>& notices() const;

    // Snapshots ("snapshot <name>": bus volume/lowpass sets, e.g. "pause"), faded in/out
    void setSnapshot(std::string_view name, bool on); // not for output presets: setOutput
    bool snapshot(std::string_view name) const;
    void setSnapshotIntensity(std::string_view name, f32 amount); // 0..1, how much of it is heard while it is on; moves there within its fade
    // Output presets (snapshots with "output true", e.g. "night"): what the player listens with, on top of all snapshots, one at a time, "" = none.
    // It belongs to the player, not the match: it stays through resetMatch() and when the file is read again. A name the file doesn't have plays as none
    void setOutput(std::string_view name);
    const std::string& output() const;
    std::vector<std::string> outputs() const; // the presets there are, in the order of the file: the choices of an options menu
    // A value of an effect line of a bus ("<effect>.<key>", or "on"), e.g. the drive of a distortion by how hurt the player is. Holds until the
    // file is read again and until resetMatch()
    void setEffect(std::string_view bus, std::string_view effect, std::string_view key, f32 value);

    // Occlusion: the match's physics world (nullptr = off). The engine sets it every frame from GameInstance::physics() after the game's update,
    // and update() casts up to kOcclusionRaysPerFrame rays from the listener to mixed 3D voices (blocked = muffled and quieter, eased by the runtime)
    // With "material" lines in sounds.events the wall says how much comes through: that of the scene object with a field "surface" (setSurfaces) at
    // the place the ray hit
    void setOcclusionWorld(const physics::PhysicsWorld* world);
    void setWallMaterials(std::function<std::string(u32 body)> surfaceOf); // names the material of a body instead. Stays until resetMatch()
    void setOcclusionRays(u32 rays); // EngineDesc::occlusionRays: 1 or 5, until resetMatch()
    // Reverb zones from a scene's reverb_zone objects (world boxes). Empty scene = none (reverb fades out). Also the rooms (zones with a field
    // "room") and portals (sound_portal objects, a box whose thinnest side is the way through) of the scene
    void setReverbZones(const scene::Scene& scene);
    void setReverbZones(std::vector<ReverbZone> zones);
    // Rooms and portals: a sound in another room comes around through the doors, or muffled through the wall, whichever is louder. No rooms: no cost
    void setRooms(std::vector<Room> rooms, std::vector<Portal> portals);
    void setPortalOpen(std::string_view name, f32 open); // 0..1, from what the view shows of the door; eased by the runtime. Also before the portals are set
    void portals(std::vector<PortalInfo>& out) const;
    std::string_view roomAt(Vec3 position) const; // empty = outside
    bool hasRooms() const;
    const std::vector<Room>& rooms() const;
    std::vector<std::string> roomNames() const; // each once
    // Floor materials: scene objects of any kind with a field "surface" ("field surface wood"). Their boxes (a model's bounds, a terrain's heights)
    // are taken as they are now: something that moves later keeps its place here. View only: the simulation can't read them
    void setSurfaces(const scene::Scene& scene, const SurfaceShapes& shapes = {});
    // The material of the highest marked object under the position (from 0.25 m above it, 3 m down). Empty: none. An unmarked floor on top of a
    // marked one isn't seen
    std::string_view surfaceAt(Vec3 position) const;
    const SpatialStats& spatialStats() const;
    // After a match (editor play stop): music and dialogue lines stop, snapshots go off and back to full intensity, values of setEffect are gone,
    // banks are unloaded, no occlusion world, reverb zones, rooms or surfaces, one listener, and nobody listens any more (listen). The output preset,
    // the speakers and the choice of headphones stay; the spatializer itself goes (its code may be in the game's library)
    void resetMatch();

    void setListener(Vec3 position, Vec3 forward); // listener = camera (the engine calls this every frame via FrameParams)
    Vec3 listener() const;
    std::vector<ListenerPose> listeners() const; // the one, or those of setListeners
    // Split screen: up to EngineDesc::maxListeners. A sound plays once, for the nearest one. The engine passes one per view (game::Frontend)
    void setListeners(const std::vector<ListenerPose>& listeners);
    // How many setListeners may pass from now on (1 to 4). A change opens the device again (see setSurround), so only when the number of views on this PC
    // changes; with 1 the directions for headphones are back
    void setMaxListeners(u32 count);
    u32 maxListeners() const;

    // How the player listens (settings audio.surround and audio.headphones). Both stay through a match.
    // setSurround: the speakers of the device (5.1, 7.1) instead of stereo. A change opens the device again. Sounds that play end, and who listens to
    // one by its handle gets Ended (Stopped): start loops again there. The music goes on at its place, a playlist with its first track; volumes,
    // snapshots, banks, streams and listeners are kept
    void setSurround(bool on);
    bool surround() const;
    // Directions for headphones. Does nothing without a spatializer, with more than two speakers or several listeners. The first time it is
    // turned on the device is opened again as above and the table is read in the background; until then sounds are panned as usual
    void setHeadphones(bool on);
    bool headphones() const;    // the choice
    bool hasSpatializer() const; // the game has one: only then an options menu should offer it
    void setSpatializer(std::shared_ptr<HeadphoneSpatializer> spatializer); // costs nothing until headphones are on. nullptr = none.
    // Given while the player wants headphones, it opens the device again at once: call it in start() before sounds are started
    std::string spatializerName() const; // while it is heard, else empty
    u32 channels() const;       // mixed now: 2, 6 or 8
    void setBusVolume(std::string_view bus, f32 volume);
    f32 busVolume(std::string_view bus) const;
    // The game's fader of a VCA of the events file ("vca NAME VOLUME"), on top of the file's: one for several buses. 1 = as the file says
    void setVcaVolume(std::string_view vca, f32 volume);
    void setMuted(bool muted); // when the window loses focus (setting "Mute when unfocused")
    // Subtitles to show now (in order played, regardless of whether the sound is actually audible: shown even when muted or at volume 0)
    const std::vector<Subtitle>& subtitles() const;
    bool muted() const;

    // Once per frame: reload the event file (if changed), handle play requests, manage voices, clean up finished sounds
    void update(f64 dt);
    // Reload the event file now (audio/reload after the authoring tool saves)
    void reloadEvents();
    const std::string& eventsPath() const; // file that was read (empty string if none)

    // Unsaved edits of a tool, heard in the running game (audio/preview). Nothing is written, and the file on disk wins: when it changes, on
    // reloadEvents() and when keepPreview() stops coming for kPreviewSeconds of update(), its events are back.
    // false: the text has errors (listed in messages) and nothing changes. true: messages are warnings. Another session's preview is replaced
    bool previewEvents(std::string_view session, std::string_view text, std::vector<std::string>& messages);
    bool keepPreview(std::string_view session); // false: this session has none (it ended, or another one took over)
    void endPreview();
    const PreviewInfo& preview() const;
    void setAudition(const Audition& audition); // only during a preview, and gone with it
    const Audition& audition() const;
    // Reads a clip (its name in the events file) again after a program wrote over it; sounds that use it go on. false: unreadable, or nothing uses it
    bool reloadClip(std::string_view name);

    // Records what update() leaves behind (voices, buses, music, drops), so a tool can go back through it: MkAudio opens the file. Goes on through
    // resetMatch(). Off, it costs one test per frame. startRecording() again throws the last one away
    bool startRecording(const SessionLimits& limits = {}); // false without an output device
    void stopRecording();
    RecordingInfo recording() const;
    bool saveRecording(const std::string& path) const; // full path, e.g. userDataDirectory() + "/sound.mkas" on a phone. false: nothing recorded, or not writable
    bool recordedChunks(u64 from, size_t maxBytes, RecordedChunks& out) const; // false: nothing recorded
    // CPU time per bus and effect, and the load of the audio thread. Measuring costs a little itself, so it ends kProfileSeconds after the last call
    void setProfiling(bool on);
    bool profiling() const;
    CpuInfo cpu() const; // zeros while it is off

    // More codecs, for all engines of the program: before init(). mealkit_audio_opus does it by itself when a game links it
    static void setClipDecoders(const Decoders* decoders);
    static bool playsOpus();
    static void setClipEncoder(ClipEncoder encoder); // for audio/encode, development builds
    static const ClipEncoder& clipEncoder();
    std::string clipFile(std::string_view name) const; // the file a clip name of the events file means now (language of the voices). Empty: none

    // Editor [Sound] panel
    std::vector<std::string> eventNames() const;
    // Editor [Assets] preview: plays one clip file (full path) 2D on the ui bus, replacing the previous one, and reads its waveform (see mkaudio::Mixer)
    Handle playFile(const std::string& file, f32 volume = 1.0f);
    bool peaks(const std::string& file, u32 bins, std::vector<f32>& out, f64& seconds) const;
    const EventDef* event(std::string_view name) const;
    void voices(std::vector<VoiceInfo>& out) const;
    const std::deque<CullInfo>& culls() const; // the last 256 sounds that were dropped, and why
    f64 time() const; // seconds of update() so far: the clock of CullInfo::time
    void buses(std::vector<BusInfo>& out) const;
    void snapshots(std::vector<SnapshotInfo>& out) const; // also ones the game turned on that the file doesn't have
    bool hasSnapshot(std::string_view name) const;         // the file has it (output presets too)
    void hdr(std::vector<HdrInfo>& out) const; // empty without a bus that has hdrWindow
    const Stats& stats() const;

private:
    struct Impl;
    Impl* m = nullptr;
};

// Live connection service audio/ (used by MkAudio, dev build games and the editor):
//   POST audio/play     body "event=<name>&p.<param>=<number or name of a state>..." → play at the listener. 404: no such event, or its
//                       parameter has states and the value is neither one of them nor a number
//   POST audio/say      the same body → a dialogue line (up to 16 parameters). The name may be a dialogue
//   POST audio/language body "language=<name>" → voices in another language until the settings change it. 404: no such folder in assets/voices/
//   POST audio/reload   reload the event file now (ends a preview). With "clips=<names, one per line>" only these clips are read again → {"ok","clips"}
//   POST audio/preview  body "session=<word>&text=<the whole events file>" → heard instead of the file on disk, which is not written.
//                       muteEvents, soloEvents, muteBuses, soloBuses (names, one per line): what is silent; left out = as it was, empty = none.
//                       Without text: keeps it alive (needed every kPreviewSeconds). end=1: back to the file. Answers {"ok","events","warnings"};
//                       400: no session, or errors in the text (nothing changes); 409: this session has no preview (any more); 413: too long
//   POST audio/snapshot body "name=<snapshot>&on=<0|1>&intensity=<0..1>" (one of the two, or both). 404: no such snapshot; 400: bad values, or it is
//                       an output preset
//   POST audio/output   body "name=<output preset>", empty = none. 404: no such preset
//   POST audio/music    body "track=<name>" → playMusic, "section=<id>" → musicGoTo, "next=1" → musicNext, "stop=1" → stopMusic: one of them, or a section
//                       together with the track that plays. at=<immediate|beat|bar> with the first three. 404: no such track or section; 400: anything
//                       else, also a section of a track that doesn't play, and next without a playlist
//   POST audio/record   body "on=<0|1>", "maxSeconds=<10..7200>", "audio=1" (also the sound, the last 120 s) -> records what the mixer does
//   GET  audio/record   {"on","seconds","bytes","dropped"}
//   GET  audio/record/data?chunk=<n>  {"ok","first","next","head","data"}: whole chunks from number n on in base64, 1 MB an answer at most. 404:
//                       nothing recorded
//   POST audio/profile  body "on=<0|1>" -> "cpu" in audio/state, until kProfileSeconds after the last audio/state
//   POST audio/encode   body "clip=<name in the events file>&codec=<none|vorbis 1..10|opus 16..256|adpcm>" -> {"ok","before","after","data"} (base64), as the
//                       cook step packs it. 404: no such clip; 400: not a plain WAV, or this program has no such encoder; 413: too long
//   GET  audio/state    {"file","events","stats":{...},"voices":[...],"buses":[...],"music":{...},"output","snapshots":[...],"hdr":[...],"spatial":{...},
//                        "dropSeq","drops":[{"seq","event","reason","age"}],"lines":[...],"banks":[...]}, and "preview":{"session","seconds"} while there is one
//        ?since=<seq>   only the drops after that number (oldest first). dropSeq is the newest one: the next poll's since. When it is
//                       smaller than the poller's, the audio started over; when the first seq isn't since + 1, older ones were missed
//        ?notices=<seq> also "noticeSeq","notices":[{"seq","kind","name","late"}] after that number, with "marker", "section", "bar" and "beat", or "reason" by kind.
//                       Recorded from the first such request until kRecordSeconds after the last one; nothing listens otherwise
//        "music" has "section", "nextSection", "nextIn" (seconds), "playlist", "bpm" and "beats" (per bar)
//        a voice has "clip" (what it plays now, as named in the events file; "synth:<id>" for a sound without a file), "listener", "room", "blocked" and "path" ("direct" or "portal"); "spatial" has "rooms", "portals":[{"name","open","a","b","x","y","z","hw","hh","yaw"}],
//        "roomBoxes":[{"room","x","y","z","hx","hy","hz","yaw"}], "listeners":[{"listener","x","y","z","yaw"}],
//        "spatializer" (its name while it is heard) and "channels"
//        "cpu":{"load","loadMax","overruns","voicesUs","buses":[...]} only while profiling. A bank that loads in the background has "progress"
//        "spatial" has "surface" and "surfaceEvent": the last floor material a sound got
// engine() is called per request and returns the audio currently in use (nullptr if none → 503)
void addLiveService(live::Server& server, std::function<Engine*()> engine);

} // namespace mealkit::audio
