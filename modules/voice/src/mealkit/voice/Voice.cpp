// Vendored copy of module-voice v0.1.0; change it in that repo (tools\module.ps1 update), not here.
#include "mealkit/voice/Voice.h"

#include <opus.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace mealkit::voice {

Encoder::Encoder(const EncoderConfig& config) : m_config(config) {
    int err = 0;
    OpusEncoder* enc = opus_encoder_create(static_cast<opus_int32>(kSampleRate), 1, OPUS_APPLICATION_VOIP, &err);
    if (err != OPUS_OK || !enc) return;
    opus_encoder_ctl(enc, OPUS_SET_BITRATE(config.bitrate));
    opus_encoder_ctl(enc, OPUS_SET_INBAND_FEC(config.fec ? 1 : 0));
    opus_encoder_ctl(enc, OPUS_SET_DTX(config.dtx ? 1 : 0));
    opus_encoder_ctl(enc, OPUS_SET_PACKET_LOSS_PERC(std::clamp(config.expectedLossPercent, 0, 100)));
    opus_encoder_ctl(enc, OPUS_SET_SIGNAL(OPUS_SIGNAL_VOICE));
    opus_int32 look = 0;
    opus_encoder_ctl(enc, OPUS_GET_LOOKAHEAD(&look));
    m_lookahead = look > 0 ? static_cast<u32>(look) : 0;
    m_enc = enc;
}

Encoder::~Encoder() {
    if (m_enc) opus_encoder_destroy(static_cast<OpusEncoder*>(m_enc));
}

u32 Encoder::encode(const float* pcm, u8* out) {
    if (!m_enc || !pcm || !out) return 0;
    double sum = 0.0;
    for (u32 i = 0; i < kFrameSamples; ++i) sum += static_cast<double>(pcm[i]) * pcm[i];
    m_level = static_cast<float>(std::sqrt(sum / kFrameSamples));
    if (m_level >= m_config.gateThreshold) {
        if (!m_open) opus_encoder_ctl(static_cast<OpusEncoder*>(m_enc), OPUS_RESET_STATE);  // a new burst starts clean
        m_open = true;
        m_hang = m_config.hangFrames;
    } else if (m_open) {
        if (m_hang > 0) {
            --m_hang;
        } else {
            m_open = false;
        }
    }
    if (!m_open) return 0;
    const int n = opus_encode_float(static_cast<OpusEncoder*>(m_enc), pcm, static_cast<int>(kFrameSamples), out, static_cast<opus_int32>(kMaxPayload));
    return n > 1 ? static_cast<u32>(n) : 0;  // a 1-byte result is DTX: nothing to send
}

Decoder::Decoder() {
    int err = 0;
    OpusDecoder* dec = opus_decoder_create(static_cast<opus_int32>(kSampleRate), 1, &err);
    if (err == OPUS_OK) m_dec = dec;
}

Decoder::~Decoder() {
    if (m_dec) opus_decoder_destroy(static_cast<OpusDecoder*>(m_dec));
}

bool Decoder::decode(const u8* payload, u32 size, float* pcm) {
    if (!m_dec || !pcm) return false;
    const int n = opus_decode_float(static_cast<OpusDecoder*>(m_dec), payload, static_cast<opus_int32>(size), pcm, static_cast<int>(kFrameSamples), 0);
    if (n == static_cast<int>(kFrameSamples)) return true;
    std::fill(pcm, pcm + kFrameSamples, 0.0f);
    return false;
}

void Decoder::conceal(const u8* next, u32 nextSize, float* pcm) {
    if (!m_dec || !pcm) return;
    OpusDecoder* dec = static_cast<OpusDecoder*>(m_dec);
    int n = 0;
    if (next && nextSize > 0)
        n = opus_decode_float(dec, next, static_cast<opus_int32>(nextSize), pcm, static_cast<int>(kFrameSamples), 1);  // the FEC copy of the lost frame
    if (n != static_cast<int>(kFrameSamples)) n = opus_decode_float(dec, nullptr, 0, pcm, static_cast<int>(kFrameSamples), 0);
    if (n != static_cast<int>(kFrameSamples)) std::fill(pcm, pcm + kFrameSamples, 0.0f);
}

void Decoder::reset() {
    if (m_dec) opus_decoder_ctl(static_cast<OpusDecoder*>(m_dec), OPUS_RESET_STATE);
}

u32 writePacket(u8 slot, u16 seq, const u8* payload, u32 size, u8* out, u32 cap) {
    if (!out || (size && !payload) || size > kMaxPayload || cap < kHeaderBytes + size) return 0;
    out[0] = slot;
    out[1] = static_cast<u8>(seq & 0xFF);
    out[2] = static_cast<u8>(seq >> 8);
    if (size) std::memcpy(out + kHeaderBytes, payload, size);
    return kHeaderBytes + size;
}

bool readPacket(const u8* data, u32 size, Packet& out) {
    if (!data || size <= kHeaderBytes || size > kMaxPacket) return false;
    out.slot = data[0];
    out.seq = static_cast<u16>(data[1] | (data[2] << 8));
    out.payload = data + kHeaderBytes;
    out.size = size - kHeaderBytes;
    return true;
}

namespace {
u32 le32(const u8* p) { return p[0] | (p[1] << 8) | (p[2] << 16) | (static_cast<u32>(p[3]) << 24); }
u32 le16(const u8* p) { return p[0] | (p[1] << 8); }
void put32(std::vector<u8>& v, u32 x) { for (int i = 0; i < 4; ++i) v.push_back(static_cast<u8>(x >> (8 * i))); }
void put16(std::vector<u8>& v, u32 x) { for (int i = 0; i < 2; ++i) v.push_back(static_cast<u8>(x >> (8 * i))); }
}  // namespace

bool loadWav(const std::string& path, std::vector<float>& pcm) {
    std::FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    std::vector<u8> bytes;
    u8 chunk[4096];
    size_t got;
    while ((got = std::fread(chunk, 1, sizeof(chunk), f)) > 0) {
        bytes.insert(bytes.end(), chunk, chunk + got);
        if (bytes.size() > (256u << 20)) break;  // a fake microphone is a short file
    }
    std::fclose(f);
    if (bytes.size() < 12 || std::memcmp(bytes.data(), "RIFF", 4) != 0 || std::memcmp(bytes.data() + 8, "WAVE", 4) != 0) return false;
    bool haveFmt = false;
    size_t pos = 12;
    while (pos + 8 <= bytes.size()) {
        const u32 len = le32(&bytes[pos + 4]);
        const size_t body = pos + 8;
        if (body + len > bytes.size()) return false;
        if (std::memcmp(&bytes[pos], "fmt ", 4) == 0 && len >= 16) {
            const bool ok = le16(&bytes[body]) == 1 && le16(&bytes[body + 2]) == 1 && le32(&bytes[body + 4]) == kSampleRate && le16(&bytes[body + 14]) == 16;
            if (!ok) return false;  // 16-bit PCM, mono, 48 kHz only
            haveFmt = true;
        } else if (std::memcmp(&bytes[pos], "data", 4) == 0 && haveFmt) {
            pcm.resize(len / 2);
            for (size_t i = 0; i < pcm.size(); ++i) pcm[i] = static_cast<float>(static_cast<short>(le16(&bytes[body + i * 2]))) / 32768.0f;
            return true;
        }
        pos = body + len + (len & 1);
    }
    return false;
}

bool saveWav(const std::string& path, const std::vector<float>& pcm) {
    std::vector<u8> v;
    const u32 data = static_cast<u32>(pcm.size() * 2);
    v.insert(v.end(), {'R', 'I', 'F', 'F'});
    put32(v, 36 + data);
    v.insert(v.end(), {'W', 'A', 'V', 'E', 'f', 'm', 't', ' '});
    put32(v, 16);
    put16(v, 1);
    put16(v, 1);
    put32(v, kSampleRate);
    put32(v, kSampleRate * 2);
    put16(v, 2);
    put16(v, 16);
    v.insert(v.end(), {'d', 'a', 't', 'a'});
    put32(v, data);
    for (float s : pcm) put16(v, static_cast<u32>(static_cast<unsigned short>(static_cast<short>(std::lround(std::clamp(s, -1.0f, 1.0f) * 32767.0f)))));
    std::FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    const bool ok = std::fwrite(v.data(), 1, v.size(), f) == v.size();
    return std::fclose(f) == 0 && ok;
}

LoopbackStats loopback(const std::vector<float>& in, std::vector<float>& out, const EncoderConfig& config, u32 lossPercent, u64 seed) {
    LoopbackStats stats;
    out.assign(in.size(), 0.0f);
    Encoder enc(config);
    Decoder dec;
    if (!enc.ok() || !dec.ok()) return stats;
    const u32 frames = static_cast<u32>(in.size() / kFrameSamples);
    stats.frames = frames;
    struct Sent {
        std::vector<u8> bytes;  // the packet as sent ([header][payload]); empty = nothing was sent (gate or DTX)
        bool arrived = false;
    };
    std::vector<Sent> link(frames);
    u64 rng = seed * 0x9E3779B97F4A7C15ull + 1;
    auto roll = [&] {
        rng ^= rng << 13;
        rng ^= rng >> 7;
        rng ^= rng << 17;
        return static_cast<u32>(rng % 100);
    };
    u8 payload[kMaxPayload];
    u8 packet[kMaxPacket];
    for (u32 f = 0; f < frames; ++f) {
        const u32 n = enc.encode(&in[static_cast<size_t>(f) * kFrameSamples], payload);
        if (n == 0) continue;
        const u32 total = writePacket(1, static_cast<u16>(f), payload, n, packet, sizeof(packet));
        link[f].bytes.assign(packet, packet + total);
        ++stats.packetsSent;
        stats.bytes += total;
        link[f].arrived = roll() >= lossPercent;
        if (!link[f].arrived) ++stats.packetsLost;
    }
    // Receiver: the packet of frame f+1 is known when frame f is played (one frame of jitter buffer), so FEC can rebuild f.
    // A frame that was never sent (gate or DTX) stays silent and resets nothing; the first packet after it starts a talk burst
    std::vector<float> pcm(kFrameSamples);
    bool inBurst = false;
    for (u32 f = 0; f < frames; ++f) {
        const Sent& s = link[f];
        const bool sent = !s.bytes.empty();
        if (sent && s.arrived) {
            if (!inBurst) dec.reset();
            inBurst = true;
            Packet p;
            if (readPacket(s.bytes.data(), static_cast<u32>(s.bytes.size()), p)) dec.decode(p.payload, p.size, pcm.data());
        } else if (sent) {
            const Sent* next = f + 1 < frames ? &link[f + 1] : nullptr;
            Packet p;
            const bool haveNext = next && next->arrived && !next->bytes.empty() && readPacket(next->bytes.data(), static_cast<u32>(next->bytes.size()), p);
            dec.conceal(haveNext ? p.payload : nullptr, haveNext ? p.size : 0, pcm.data());
            if (haveNext) ++stats.concealed;
            inBurst = true;
        } else {
            inBurst = false;
            std::fill(pcm.begin(), pcm.end(), 0.0f);
        }
        std::copy(pcm.begin(), pcm.end(), out.begin() + static_cast<size_t>(f) * kFrameSamples);
    }
    // Codec delay: the best-matching lag between input and output over the whole recording
    double best = 0.0;
    int bestLag = 0;
    const size_t span = std::min<size_t>(in.size(), 48000 * 4);
    for (int lag = 0; lag < 2400; lag += 4) {
        double xy = 0.0, xx = 0.0, yy = 0.0;
        for (size_t i = static_cast<size_t>(lag); i < span; i += 2) {
            const double x = in[i - static_cast<size_t>(lag)], y = out[i];
            xy += x * y;
            xx += x * x;
            yy += y * y;
        }
        const double c = xx > 0.0 && yy > 0.0 ? xy / std::sqrt(xx * yy) : 0.0;
        if (c > best) {
            best = c;
            bestLag = lag;
        }
    }
    stats.latencyMs = bestLag * 1000.0 / kSampleRate;
    return stats;
}

}  // namespace mealkit::voice
