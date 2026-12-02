// Vendored copy of module-voice v0.8.2; change it in that repo (tools\module.ps1 update), not here.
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
    if (m_force || m_level >= m_config.gateThreshold) {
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

u32 writePacket(u8 slot, u16 seq, const u8* payload, u32 size, u8* out, u32 cap, u8 channel) {
    if (!out || (size && !payload) || size > kMaxPayload || cap < kHeaderBytes + size) return 0;
    out[0] = slot;
    out[1] = static_cast<u8>(seq & 0xFF);
    out[2] = static_cast<u8>(seq >> 8);
    out[3] = channel;
    if (size) std::memcpy(out + kHeaderBytes, payload, size);
    return kHeaderBytes + size;
}

bool readPacket(const u8* data, u32 size, Packet& out) {
    if (!data || size <= kHeaderBytes || size > kMaxPacket) return false;
    out.slot = data[0];
    out.seq = static_cast<u16>(data[1] | (data[2] << 8));
    out.channel = data[3];
    if (out.channel > kChannelTeam) return false;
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


// ---- V2 ----

namespace {
constexpr u32 kMaxConceal = 5;   // frames of plain concealment before a talker counts as finished (100 ms)
constexpr u32 kMaxTarget = 8;
constexpr i16 sdiff(u16 a, u16 b) { return static_cast<i16>(static_cast<u16>(a - b)); }
}  // namespace

JitterBuffer::JitterBuffer() = default;
JitterBuffer::~JitterBuffer() = default;

void JitterBuffer::reset() {
    for (Entry& e : m_ring) e.valid = false;
    m_playing = false;
    m_haveAny = false;
    m_misses = 0;
    m_count = 0;
    m_haveArrival = false;
    m_stats.buffered = 0;
}

u32 JitterBuffer::countAhead() const { return m_count; }

void JitterBuffer::push(u16 seq, const u8* payload, u32 size, f64 now) {
    if (!payload || size == 0 || size > kMaxPayload) return;
    // Arrival jitter: how far the gap between two packets is from the gap their sequence numbers promise
    if (m_haveArrival) {
        const i16 dseq = sdiff(seq, m_lastSeq);
        if (dseq > 0 && dseq < 50) {
            const f64 dev = std::abs((now - m_lastArrival) - dseq * (kFrameMs / 1000.0));
            m_jitter = std::max(dev, m_jitter * 0.98);
            m_lastSeq = seq;
            m_lastArrival = now;
        }
    } else {
        m_lastSeq = seq;
        m_lastArrival = now;
        m_haveArrival = true;
    }
    m_stats.target = std::clamp<u32>(2 + static_cast<u32>(std::ceil(m_jitter * 1000.0 / kFrameMs)), 3, kMaxTarget);

    if (m_playing || m_haveAny) {
        const i16 d = sdiff(seq, m_next);
        if (m_playing && d < 0) {
            ++m_stats.late;
            return;
        }
        if (d >= static_cast<i16>(kRing) || (!m_playing && d < -static_cast<i16>(kRing))) {  // far from what is buffered: a new burst
            reset();
            m_lastSeq = seq;
            m_lastArrival = now;
            m_haveArrival = true;
        }
    }
    if (!m_haveAny) {
        m_haveAny = true;
        m_next = seq;
    } else if (!m_playing && sdiff(seq, m_next) < 0) {
        m_next = seq;  // reordered before the first packet we saw
    }
    Entry& e = m_ring[seq % kRing];
    if (!e.valid) ++m_count;
    e.valid = true;
    e.seq = seq;
    e.size = static_cast<u16>(size);
    std::memcpy(e.data, payload, size);
    ++m_stats.received;
    m_stats.buffered = m_count;
}

bool JitterBuffer::pull(float* pcm) {
    auto silence = [&] {
        std::fill(pcm, pcm + kFrameSamples, 0.0f);
        return false;
    };
    if (!m_decoder.ok()) return silence();
    if (!m_playing) {
        if (m_count < m_stats.target) return silence();
        m_playing = true;
        m_misses = 0;
        ++m_stats.bursts;
        m_decoder.reset();
    }
    auto take = [&](u16 seq) -> Entry* {
        Entry& e = m_ring[seq % kRing];
        return e.valid && e.seq == seq ? &e : nullptr;
    };
    auto drop = [&](Entry& e) {
        e.valid = false;
        if (m_count > 0) --m_count;
    };
    Entry* cur = take(m_next);
    if (cur) {
        m_decoder.decode(cur->data, cur->size, pcm);
        drop(*cur);
        m_misses = 0;
    } else if (Entry* nxt = take(static_cast<u16>(m_next + 1))) {
        m_decoder.conceal(nxt->data, nxt->size, pcm);  // the next packet carries a low-rate copy of this frame
        ++m_stats.recovered;
        m_misses = 0;
    } else if (m_count > 0) {
        m_decoder.conceal(nullptr, 0, pcm);  // later packets exist, this one is gone
        ++m_stats.concealed;
    } else if (m_misses < kMaxConceal) {
        m_decoder.conceal(nullptr, 0, pcm);  // the buffer ran dry: wait a little for a late packet, fading out
        ++m_stats.concealed;
        ++m_misses;
    } else {
        m_playing = false;  // the talker stopped
        m_haveAny = false;
        m_stats.buffered = 0;
        return silence();
    }
    ++m_next;
    // Too far behind the newest packet (a burst of late arrivals): jump forward so the delay does not grow
    if (m_count > kMaxTarget + 4) {
        u16 newest = m_next;
        for (const Entry& e : m_ring)
            if (e.valid && sdiff(e.seq, newest) > 0) newest = e.seq;
        const u16 to = static_cast<u16>(newest - m_stats.target);
        for (Entry& e : m_ring)
            if (e.valid && sdiff(e.seq, to) < 0) drop(e);
        m_next = to;
    }
    m_stats.buffered = m_count;
    return true;
}


bool BlockList::load(const std::string& path) {
    m_keys.clear();
    std::FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    std::string line;
    int ch;
    auto flush = [&] {
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        if (!line.empty() && line[0] != '#' && !blocked(line) && m_keys.size() < 1000) m_keys.push_back(line);
        line.clear();
    };
    while ((ch = std::fgetc(f)) != EOF) {
        if (ch == '\n') flush();
        else if (line.size() < 256) line.push_back(static_cast<char>(ch));
    }
    flush();
    std::fclose(f);
    return true;
}

bool BlockList::save(const std::string& path) const {
    std::FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    std::fputs("# MealKit voice chat block list: one person per line\n", f);
    for (const std::string& k : m_keys) std::fprintf(f, "%s\n", k.c_str());
    return std::fclose(f) == 0;
}

bool BlockList::blocked(const std::string& key) const { return std::find(m_keys.begin(), m_keys.end(), key) != m_keys.end(); }

void BlockList::block(const std::string& key) {
    if (!key.empty() && key.find('\n') == std::string::npos && !blocked(key) && m_keys.size() < 1000) m_keys.push_back(key);
}

void BlockList::unblock(const std::string& key) { m_keys.erase(std::remove(m_keys.begin(), m_keys.end(), key), m_keys.end()); }

Channel::Channel(const EncoderConfig& config) : m_encoder(config) { m_slotVolume.fill(1.0f); }
Channel::~Channel() = default;

bool Channel::pushMic(const float* pcm, bool talkHeld, u8 channel) {
    if (m_mode == TalkMode::Off || !pcm) return false;
    float scaled[kFrameSamples];
    for (u32 i = 0; i < kFrameSamples; ++i) scaled[i] = std::clamp(pcm[i] * m_micVolume, -1.0f, 1.0f);
    m_encoder.setForceOpen(m_mode == TalkMode::PushToTalk && talkHeld);
    if (m_mode == TalkMode::PushToTalk && !talkHeld && !m_encoder.speaking()) return false;  // not talking, tail over
    u8 payload[kMaxPayload], packet[kMaxPacket];
    const u32 n = m_encoder.encode(scaled, payload);
    if (n == 0 || !m_send) return false;
    const u32 total = writePacket(0, m_seq, payload, n, packet, sizeof(packet), channel);
    if (total == 0 || !m_send(packet, total)) return false;
    ++m_seq;
    ++m_sent;
    m_bytes += total;
    return true;
}

void Channel::setMicVolume(float volume) { m_micVolume = std::clamp(volume, 0.0f, 2.0f); }
void Channel::setOutVolume(float volume) { m_outVolume = std::clamp(volume, 0.0f, 2.0f); }
void Channel::setSlotVolume(u32 slot, float volume) {
    if (slot < kMaxSlots) m_slotVolume[slot] = std::clamp(volume, 0.0f, 2.0f);
}
float Channel::slotVolume(u32 slot) const { return slot < kMaxSlots ? m_slotVolume[slot] : 1.0f; }

void Channel::receive(const u8* packet, u32 size, f64 now) {
    Packet p;
    if (!readPacket(packet, size, p) || p.slot >= kMaxSlots || m_muted[p.slot]) return;
    auto& slot = m_slots[p.slot];
    if (!slot) slot = std::make_unique<JitterBuffer>();
    slot->push(p.seq, p.payload, p.size, now);
    m_team[p.slot] = p.channel == kChannelTeam;
}

u32 Channel::pull(float* out) {
    std::fill(out, out + kFrameSamples, 0.0f);
    float frame[kFrameSamples];
    u32 talkers = 0;
    for (u32 s = 0; s < kMaxSlots; ++s) {
        if (!m_slots[s] || !m_slots[s]->pull(frame)) continue;
        ++talkers;
        const float gain = m_slotVolume[s];
        for (u32 i = 0; i < kFrameSamples; ++i) out[i] += frame[i] * gain;
    }
    for (u32 i = 0; i < kFrameSamples; ++i) out[i] = std::clamp(out[i] * m_outVolume, -1.0f, 1.0f);
    return talkers;
}

bool Channel::pullSlot(u32 slot, float* out) {
    if (slot >= kMaxSlots || !m_slots[slot]) {
        std::fill(out, out + kFrameSamples, 0.0f);
        return false;
    }
    const bool talking = m_slots[slot]->pull(out);
    const float gain = m_slotVolume[slot] * m_outVolume;
    for (u32 i = 0; i < kFrameSamples; ++i) out[i] = std::clamp(out[i] * gain, -1.0f, 1.0f);
    return talking;
}

bool Channel::talking(u32 slot) const { return slot < kMaxSlots && m_slots[slot] && m_slots[slot]->talking(); }

void Channel::muteSlot(u32 slot, bool muted) {
    if (slot >= kMaxSlots) return;
    m_muted[slot] = muted;
    if (muted && m_slots[slot]) m_slots[slot]->reset();
}

const JitterStats* Channel::stats(u32 slot) const { return slot < kMaxSlots && m_slots[slot] ? &m_slots[slot]->stats() : nullptr; }


void Pump::update(bool talkHeld, bool teamHeld) {
    float chunk[kFrameSamples];
    if (m_io.readMic) {
        for (u32 n; (n = m_io.readMic(chunk, kFrameSamples)) > 0;) {
            m_pending.insert(m_pending.end(), chunk, chunk + n);
            if (m_pending.size() > kFrameSamples * 25) m_pending.erase(m_pending.begin(), m_pending.end() - kFrameSamples * 25); // 0.5 s at most
        }
        size_t used = 0;
        for (; used + kFrameSamples <= m_pending.size(); used += kFrameSamples) {
            m_channel.pushMic(&m_pending[used], talkHeld || teamHeld, teamHeld ? kChannelTeam : kChannelAll);
            ++m_micFrames;
        }
        m_pending.erase(m_pending.begin(), m_pending.begin() + static_cast<std::ptrdiff_t>(used));
    }
    if (m_perTalker && m_io.playSlot && m_io.slotBuffered) {
        for (u32 slot = 0; slot < Channel::kMaxSlots; ++slot) {
            if (!m_channel.hasSlot(slot)) continue;
            for (int guard = 0; guard < 8 && m_io.slotBuffered(slot) < kFrameSamples * 3; ++guard) {
                if (!m_channel.pullSlot(slot, chunk)) break; // not talking: the queue plays dry, nothing to feed
                m_io.playSlot(slot, chunk, kFrameSamples);
            }
        }
    } else if (m_io.play && m_io.playBuffered) {
        for (int guard = 0; guard < 8 && m_io.playBuffered() < kFrameSamples * 3; ++guard) {
            m_channel.pull(chunk);
            m_io.play(chunk, kFrameSamples);
        }
    }
}


BandwidthReport measureBandwidth(const EncoderConfig& config, bool encrypted, u32 seconds) {
    BandwidthReport r;
    Encoder enc(config);
    if (!enc.ok() || seconds == 0) return r;
    enc.setForceOpen(true); // the talker never pauses
    u32 noise = 7;
    const u32 frames = seconds * 1000 / kFrameMs;
    std::vector<float> pcm(kFrameSamples);
    u8 payload[kMaxPayload];
    u64 packets = 0, bytes = 0;
    for (u32 f = 0; f < frames; ++f) {
        for (u32 i = 0; i < kFrameSamples; ++i) { // voiced speech-like signal with a syllable swell and a little noise
            const float t = static_cast<float>(f * kFrameSamples + i) / static_cast<float>(kSampleRate);
            const float env = 0.5f + 0.5f * std::sin(6.2831853f * 3.0f * t);
            float v = 0.0f;
            for (int h = 1; h <= 8; ++h) v += std::sin(6.2831853f * 140.0f * static_cast<float>(h) * t) / static_cast<float>(h);
            noise ^= noise << 13;
            noise ^= noise >> 17;
            noise ^= noise << 5;
            pcm[i] = 0.25f * env * v + (static_cast<float>(noise & 0xFFFF) / 32768.0f - 1.0f) * 0.01f;
        }
        const u32 n = enc.encode(pcm.data(), payload);
        if (n == 0) continue;
        ++packets;
        bytes += kHeaderBytes + n;
    }
    const double secs = static_cast<double>(frames) * kFrameMs / 1000.0;
    r.packetsPerSecond = static_cast<double>(packets) / secs;
    r.voiceBytesPerSecond = static_cast<double>(bytes) / secs;
    r.bytesPerPacket = packets ? static_cast<double>(bytes) / static_cast<double>(packets) : 0.0;
    const double overhead = 5.0 + (encrypted ? 21.0 : 0.0) + 28.0;
    r.wireBytesPerSecond = r.voiceBytesPerSecond + overhead * r.packetsPerSecond;
    return r;
}

std::string bandwidthText(const BandwidthReport& r) {
    char line[200];
    std::snprintf(line, sizeof(line), "voice       per active talker: %.2f KB/s voice packets (%.0f B x %.0f/s), %.2f KB/s on the wire; the host forwards each talker to every other player\n",
                  r.voiceBytesPerSecond / 1000.0, r.bytesPerPacket, r.packetsPerSecond, r.wireBytesPerSecond / 1000.0);
    return line;
}

}  // namespace mealkit::voice
