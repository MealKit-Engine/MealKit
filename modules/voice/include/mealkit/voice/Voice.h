// Vendored copy of module-voice v0.8.0; change it in that repo (tools\module.ps1 update), not here.
#pragma once

// Voice chat, step V1 (docs/ROADMAP.md "Voice chat design"): the codec side. A microphone frame goes through a noise gate and an energy
// voice detector into Opus (24 kbps, in-band FEC, DTX) and out as a packet; a received packet goes back to PCM with loss concealment.
// This module is view-side only: nothing here touches the simulation, the state hash or a tick, and a lost voice packet never affects a match.
// V2 adds the JitterBuffer and the Channel that joins it to a transport; settings and push-to-talk come in V3.


#include "mealkit/core/Types.h"

#include <array>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace mealkit::voice {

inline constexpr u32 kSampleRate = 48000;
inline constexpr u32 kFrameSamples = 960;    // 20 ms at 48 kHz, mono
inline constexpr u32 kFrameMs = 20;
inline constexpr u32 kMaxPayload = 400;      // an encoded frame never exceeds this (24 kbps is about 60 bytes)
inline constexpr u32 kHeaderBytes = 4;       // slot u8, sequence u16 (little endian), channel u8 (the net module reads the last byte for team chat)
inline constexpr u8 kChannelAll = 0;         // everyone hears it
inline constexpr u8 kChannelTeam = 1;        // only the sender's team (the host decides who that is: LockstepSession::setVoiceGroup)
inline constexpr u32 kMaxPacket = kHeaderBytes + kMaxPayload;

struct EncoderConfig {
    int bitrate = 24000;           // bits per second
    bool fec = true;               // in-band forward error correction: a packet carries a low-rate copy of the previous frame
    bool dtx = true;               // discontinuous transmission: silence costs nearly nothing
    int expectedLossPercent = 10;  // tunes how much FEC the encoder spends
    float gateThreshold = 0.004f;  // frame RMS (0..1) above which the gate opens
    u32 hangFrames = 10;           // frames the gate stays open after the voice drops below the threshold (200 ms)
};

class Encoder {
public:
    explicit Encoder(const EncoderConfig& config = {});
    ~Encoder();
    Encoder(const Encoder&) = delete;
    Encoder& operator=(const Encoder&) = delete;
    bool ok() const { return m_enc != nullptr; }

    // One 20 ms frame (kFrameSamples floats in -1..1). Returns the payload size written to out, or 0 when there is nothing to send:
    // the gate is closed, or Opus returned a DTX "silence" frame. out must hold kMaxPayload bytes.
    u32 encode(const float* pcm, u8* out);
    bool speaking() const { return m_open; }  // the gate is open (voice activity, including the hang time)
    float level() const { return m_level; }   // RMS of the last frame, for a speaking indicator and input meter
    u32 lookaheadSamples() const { return m_lookahead; }
    void setForceOpen(bool force) { m_force = force; }  // push-to-talk: the gate is open while true, whatever the level

private:
    void* m_enc = nullptr;
    EncoderConfig m_config;
    bool m_open = false;
    bool m_force = false;
    u32 m_hang = 0;
    float m_level = 0.0f;
    u32 m_lookahead = 0;
};

class Decoder {
public:
    Decoder();
    ~Decoder();
    Decoder(const Decoder&) = delete;
    Decoder& operator=(const Decoder&) = delete;
    bool ok() const { return m_dec != nullptr; }

    // Decodes one payload into kFrameSamples floats. Returns false on a damaged payload (pcm is then filled with concealment).
    bool decode(const u8* payload, u32 size, float* pcm);
    // The packet for this frame was lost. next = the payload of the following frame if it arrived (its in-band copy rebuilds this frame),
    // or null/0 for plain loss concealment.
    void conceal(const u8* next, u32 nextSize, float* pcm);
    void reset();  // a new talker took the slot

private:
    void* m_dec = nullptr;
};

// The voice packet (sent on the unreliable voice channel, V2): [slot u8][sequence u16 LE][channel u8][Opus payload]
struct Packet {
    u8 slot = 0;
    u16 seq = 0;
    u8 channel = kChannelAll;
    const u8* payload = nullptr;
    u32 size = 0;
};
u32 writePacket(u8 slot, u16 seq, const u8* payload, u32 size, u8* out, u32 cap, u8 channel = kChannelAll);  // bytes written, 0 if it does not fit
bool readPacket(const u8* data, u32 size, Packet& out);                           // false for a short or oversized packet

// A file as a fake microphone, so an agent can check the pipeline without a device: 16-bit PCM WAV, mono, 48 kHz.
bool loadWav(const std::string& path, std::vector<float>& pcm);
bool saveWav(const std::string& path, const std::vector<float>& pcm);

struct LoopbackStats {
    u32 frames = 0;
    u32 packetsSent = 0;
    u32 packetsLost = 0;
    u32 concealed = 0;       // lost frames rebuilt from the next packet's FEC data
    u32 bytes = 0;           // payload plus header
    double latencyMs = 0.0;  // codec delay measured between input and output (the Opus lookahead); the 20 ms capture frame and any jitter buffer come on top
};

// Runs a recording through gate, encoder, a lossy link (every packet is dropped with lossPercent chance, seeded) and decoder, with the
// one-frame reordering a jitter buffer would give (the decoder sees frame n+1 before it conceals frame n). out gets the same length as in.
LoopbackStats loopback(const std::vector<float>& in, std::vector<float>& out, const EncoderConfig& config = {}, u32 lossPercent = 0, u64 seed = 1);

// ---- V2: receiving ----

struct JitterStats {
    u32 received = 0;   // packets stored
    u32 late = 0;       // arrived after their frame was played (dropped)
    u32 recovered = 0;  // lost frames rebuilt from the next packet's FEC copy
    u32 concealed = 0;  // lost frames filled by plain concealment
    u32 bursts = 0;     // times the talker started again after silence
    u32 buffered = 0;   // frames waiting now
    u32 target = 3;     // frames the buffer waits for before it starts playing (adapts to the measured jitter)
};

// One talker's playout: packets come in any order (push), and every 20 ms pull() gives the next frame. It waits for `target` frames before
// a talk burst starts (about 3 = 60 ms; more when the arrival times vary), rebuilds a single lost frame from FEC, conceals longer gaps for at
// most 100 ms, and then stops: the sender sends nothing in silence. Sequence numbers count packets that were sent (u16, wrap safe).
class JitterBuffer {
public:
    JitterBuffer();
    ~JitterBuffer();
    JitterBuffer(const JitterBuffer&) = delete;
    JitterBuffer& operator=(const JitterBuffer&) = delete;
    void push(u16 seq, const u8* payload, u32 size, f64 now);
    bool pull(float* pcm);  // false = silent (the talker is not talking); pcm is zeroed then
    bool talking() const { return m_playing; }
    const JitterStats& stats() const { return m_stats; }
    void reset();

private:
    struct Entry {
        bool valid = false;
        u16 seq = 0;
        u16 size = 0;
        u8 data[kMaxPayload];
    };
    static constexpr u32 kRing = 64;
    Decoder m_decoder;
    std::array<Entry, kRing> m_ring;
    JitterStats m_stats;
    bool m_playing = false;
    bool m_haveAny = false;
    u16 m_next = 0;
    u32 m_misses = 0;
    u32 m_count = 0;
    bool m_haveArrival = false;
    u16 m_lastSeq = 0;
    f64 m_lastArrival = 0.0;
    f64 m_jitter = 0.0;  // seconds, decaying maximum of the arrival deviation
    u32 countAhead() const;
};

// How the microphone is used. Off is the default: nothing is captured or sent unless the player turned voice on
enum class TalkMode : u8 { Off, PushToTalk, Activation };

// People the player never wants to hear, kept in a text file in the user folder (one key per line, "#" starts a comment). The key is
// whatever identifies a person for the game: the platform user id, or the name when there is none
class BlockList {
public:
    bool load(const std::string& path);        // false if the file does not exist (the list is then empty)
    bool save(const std::string& path) const;
    bool blocked(const std::string& key) const;
    void block(const std::string& key);
    void unblock(const std::string& key);
    const std::vector<std::string>& keys() const { return m_keys; }

private:
    std::vector<std::string> m_keys;
};

// Everything a game needs for one voice connection: the microphone side (gate, encoder, packets out through `send`) and the speakers
// side (one JitterBuffer per talker slot, mixed into one frame). Transport is a callback, so it rides the session (net) or anything else.
class Channel {
public:
    using Send = std::function<bool(const u8* packet, u32 size)>;
    static constexpr u32 kMaxSlots = 32;

    explicit Channel(const EncoderConfig& config = {});
    ~Channel();
    void setSend(Send send) { m_send = std::move(send); }
    // A 20 ms microphone frame; talkHeld = the voice_talk action is down. true if a packet went out. Nothing is encoded in TalkMode::Off;
    // PushToTalk opens the gate while talkHeld (and keeps the 200 ms tail); Activation lets the level decide
    // channel = kChannelAll or kChannelTeam for the packet this frame makes
    bool pushMic(const float* pcm, bool talkHeld = false, u8 channel = kChannelAll);
    void setMode(TalkMode mode) { m_mode = mode; }
    TalkMode mode() const { return m_mode; }
    void setMicVolume(float volume);   // 0..2, applied before the gate and the encoder
    void setOutVolume(float volume);   // 0..2, the whole mix (settings audio.voice also scales the voice bus)
    void setSlotVolume(u32 slot, float volume);  // per talker, 0..2
    float slotVolume(u32 slot) const;
    bool localSpeaking() const { return m_mode != TalkMode::Off && m_encoder.speaking(); }  // for the speaking indicator
    // A packet from the transport: [slot][seq][payload]. now = seconds on any steady clock
    void receive(const u8* packet, u32 size, f64 now);
    // Plays one 20 ms frame: mixes every talking slot into out (kFrameSamples). Returns how many slots were talking
    u32 pull(float* out);
    bool talking(u32 slot) const;
    bool teamTalk(u32 slot) const { return slot < kMaxSlots && m_team[slot]; }  // the talker's last packet was team chat (show it differently)
    // One talker's next 20 ms with the per-talker volume applied, for per-talker playback (proximity voice). false = silent
    bool pullSlot(u32 slot, float* out);
    bool hasSlot(u32 slot) const { return slot < kMaxSlots && m_slots[slot] != nullptr; }
    void muteSlot(u32 slot, bool muted);  // drops a talker's packets (per-player mute, V3 adds the UI)
    const JitterStats* stats(u32 slot) const;
    Encoder& encoder() { return m_encoder; }
    const Encoder& encoder() const { return m_encoder; }
    u32 packetsSent() const { return m_sent; }
    u32 bytesSent() const { return m_bytes; }

private:
    Encoder m_encoder;
    Send m_send;
    TalkMode m_mode = TalkMode::Off;
    float m_micVolume = 1.0f, m_outVolume = 1.0f;
    std::array<float, kMaxSlots> m_slotVolume{};
    u16 m_seq = 0;
    u32 m_sent = 0, m_bytes = 0;
    std::array<std::unique_ptr<JitterBuffer>, kMaxSlots> m_slots;
    std::array<bool, kMaxSlots> m_muted{};
    std::array<bool, kMaxSlots> m_team{};
};

// Moves audio between a microphone and speakers (any source, any sink) and a Channel, once per frame. The device glue (Device.h) fills in the
// functions with a real microphone and the audio engine; tests fill them with a file and a buffer.
class Pump {
public:
    struct Io {
        std::function<u32(float* out, u32 maxFrames)> readMic;       // captured frames, oldest first; returns how many
        std::function<void(const float* mono, u32 frames)> play;     // queue frames for the speakers
        std::function<u32()> playBuffered;                           // frames queued and not yet played
        // Per-talker playback (proximity voice): each talking slot gets its own queue, placed in the world by the device. Both set = on
        std::function<void(u32 slot, const float* mono, u32 frames)> playSlot;
        std::function<u32(u32 slot)> slotBuffered;
    };
    Pump(Channel& channel, Io io) : m_channel(channel), m_io(std::move(io)) {}
    // talkHeld = the voice_talk action is down, teamHeld = the team talk action (sent on the team channel). Sends every full microphone
    // frame, then tops the speaker queue up to 3 frames with the mix of everyone talking (silence when nobody is), or, with the per-talker
    // functions set and perTalker(true), tops up each talker's own queue
    void update(bool talkHeld, bool teamHeld = false);
    void setPerTalker(bool on) { m_perTalker = on; }
    u32 micFrames() const { return m_micFrames; }

private:
    Channel& m_channel;
    Io m_io;
    std::vector<float> m_pending;
    u32 m_micFrames = 0;
    bool m_perTalker = false;
};

// What one active talker costs on the network, measured by encoding ten seconds of voice-like audio with the given settings. "Wire" adds what
// each packet carries around the voice packet: the session header (5 bytes), the encryption (21 bytes, when on) and IPv4 + UDP (28 bytes).
// The host forwards every talker's packets to the other players, so a host's upload is this times the talkers times (players - 1).
struct BandwidthReport {
    double packetsPerSecond = 0.0;
    double voiceBytesPerSecond = 0.0;  // voice packets only: header + Opus payload
    double wireBytesPerSecond = 0.0;   // including the session header, encryption and IP/UDP
    double bytesPerPacket = 0.0;       // voice packet size
};
BandwidthReport measureBandwidth(const EncoderConfig& config = {}, bool encrypted = true, u32 seconds = 10);
std::string bandwidthText(const BandwidthReport& report);  // one report line: "voice  per active talker: ..."

}  // namespace mealkit::voice
