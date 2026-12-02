// Vendored copy of module-voice v0.1.0; change it in that repo (tools\module.ps1 update), not here.
#pragma once

// Voice chat, step V1 (docs/ROADMAP.md "Voice chat design"): the codec side. A microphone frame goes through a noise gate and an energy
// voice detector into Opus (24 kbps, in-band FEC, DTX) and out as a packet; a received packet goes back to PCM with loss concealment.
// This module is view-side only: nothing here touches the simulation, the state hash or a tick, and a lost voice packet never affects a match.
// Transport, the jitter buffer and settings come in the later steps (V2, V3).

#include "mealkit/core/Types.h"

#include <string>
#include <vector>

namespace mealkit::voice {

inline constexpr u32 kSampleRate = 48000;
inline constexpr u32 kFrameSamples = 960;    // 20 ms at 48 kHz, mono
inline constexpr u32 kFrameMs = 20;
inline constexpr u32 kMaxPayload = 400;      // an encoded frame never exceeds this (24 kbps is about 60 bytes)
inline constexpr u32 kHeaderBytes = 3;       // slot u8, sequence u16 (little endian)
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

private:
    void* m_enc = nullptr;
    EncoderConfig m_config;
    bool m_open = false;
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

// The voice packet (sent on the unreliable voice channel, V2): [slot u8][sequence u16 LE][Opus payload]
struct Packet {
    u8 slot = 0;
    u16 seq = 0;
    const u8* payload = nullptr;
    u32 size = 0;
};
u32 writePacket(u8 slot, u16 seq, const u8* payload, u32 size, u8* out, u32 cap);  // bytes written, 0 if it does not fit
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

}  // namespace mealkit::voice
