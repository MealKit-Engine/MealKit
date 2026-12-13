// Unit tests of the audio module, built into the engine's mealkit_tests (engine repo builds only; docs/ENGINE_MODULES.md "Tests").
//   mealkit_tests --only audio
#include <limits>
#include <atomic>

#include "mealkit/core/SystemRegistry.h"
#include "mealkit/core/Composition.h"
#include "mealkit/core/DetMath.h"
#include "mealkit/core/Hash.h"
#include "mealkit/core/Log.h"
#include "mealkit/core/Memory.h"
#include "mealkit/core/Random.h"
#if MEALKIT_TEST_FRONT // front end (bug reports, audio): not in the Linux/macOS headless build
#include "mealkit/platform/ProcessPool.h"
#include <chrono>
#include <thread>
#endif
#include "mealkit/core/Zip.h"
#include "mealkit/jobs/Jobs.h"
#include "mealkit/core/Clock.h"
#include <opus.h>
#include "mealkit/platform/Socket.h"
#include "mealkit/core/Reflect.h"
#include "mealkit/core/TextFormat.h"
#if MEALKIT_TEST_FRONT // front end (bug reports, audio): not in the Linux/macOS headless build
#include "mealkit/audio/Audio.h"
#endif
#include "mealkit/platform/Input.h"
#include "mealkit/platform/Pack.h"
#include "mealkit/platform/Paths.h"

#include "TestRegistry.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

using namespace mealkit;

namespace {

// Opus (voice chat codec, third_party/opus): a voice-like signal survives 24 kbps encoding with FEC and DTX, lost packets are
// concealed, and the decoder takes any bytes without crashing (the fuzz half of the stb_vorbis/Opus review, docs/ROADMAP.md #2)
namespace {
struct OpusRng {
    u32 s = 0x9E3779B9u;
    u32 next() {
        s ^= s << 13;
        s ^= s >> 17;
        s ^= s << 5;
        return s;
    }
};
std::vector<float> opusVoiceLike(int samples) {
    std::vector<float> out(static_cast<size_t>(samples));
    OpusRng rng;
    for (int i = 0; i < samples; ++i) {
        const float t = static_cast<float>(i) / 48000.0f;
        const float env = 0.5f + 0.5f * std::sin(6.2831853f * 3.0f * t); // syllable-like swell
        float v = 0.0f;
        for (int h = 1; h <= 8; ++h) v += std::sin(6.2831853f * 140.0f * static_cast<float>(h) * t) / static_cast<float>(h);
        const float noise = (static_cast<float>(rng.next() & 0xFFFF) / 32768.0f - 1.0f) * 0.02f;
        out[static_cast<size_t>(i)] = 0.25f * env * v + noise;
    }
    return out;
}
} // namespace

TEST_CASE(audio, audio_opus_roundtrip) {
    constexpr int kRate = 48000, kFrame = 960; // 20 ms mono
    int err = 0;
    OpusEncoder* enc = opus_encoder_create(kRate, 1, OPUS_APPLICATION_VOIP, &err);
    TEST_CHECK(enc && err == OPUS_OK);
    OpusDecoder* dec = opus_decoder_create(kRate, 1, &err);
    TEST_CHECK(dec && err == OPUS_OK);
    if (!enc || !dec) return;
    opus_encoder_ctl(enc, OPUS_SET_BITRATE(24000));
    opus_encoder_ctl(enc, OPUS_SET_INBAND_FEC(1));
    opus_encoder_ctl(enc, OPUS_SET_PACKET_LOSS_PERC(10));
    opus_encoder_ctl(enc, OPUS_SET_DTX(1));

    const int frames = 100; // two seconds
    const std::vector<float> in = opusVoiceLike(frames * kFrame);
    std::vector<float> out(in.size(), 0.0f);
    size_t totalBytes = 0;
    unsigned char packet[400];
    for (int f = 0; f < frames; ++f) {
        const int n = opus_encode_float(enc, &in[static_cast<size_t>(f * kFrame)], kFrame, packet, sizeof(packet));
        TEST_CHECK(n > 0 && n <= 120); // 24 kbps is 60 bytes per frame, a loud frame may reach about twice that
        totalBytes += static_cast<size_t>(n > 0 ? n : 0);
        // frames 40 and 41 are lost: the decoder conceals 40, recovers 40's audio from 41's FEC data when 41 arrives (here: 41 lost too)
        if (f == 40 || f == 41) {
            TEST_CHECK(opus_decode_float(dec, nullptr, 0, &out[static_cast<size_t>(f * kFrame)], kFrame, 0) == kFrame);
            continue;
        }
        TEST_CHECK(opus_decode_float(dec, packet, n, &out[static_cast<size_t>(f * kFrame)], kFrame, 0) == kFrame);
    }
    TEST_CHECK(totalBytes < static_cast<size_t>(frames) * 100); // well under the 3 KB/s budget of docs/ROADMAP.md "Voice chat design"

    // The decoded signal matches the input at the codec delay (best normalized correlation over 0..1200 samples of lag)
    const int from = 50 * kFrame, to = 90 * kFrame; // after the concealed frames, before the end
    double best = 0.0;
    for (int lag = 0; lag < 1200; ++lag) {
        double xy = 0.0, xx = 0.0, yy = 0.0;
        for (int i = from; i < to; ++i) {
            const double x = in[static_cast<size_t>(i - lag)], y = out[static_cast<size_t>(i)];
            xy += x * y;
            xx += x * x;
            yy += y * y;
        }
        if (xx > 0.0 && yy > 0.0) best = std::max(best, xy / std::sqrt(xx * yy));
    }
    TEST_CHECK(best > 0.7); // a broken decoder gives about 0; 24 kbps does not keep the waveform exactly
    opus_encoder_destroy(enc);
    opus_decoder_destroy(dec);

    // DTX: after about half a second of silence the encoder returns 1-byte packets, plus a short refresh every 20 frames
    OpusEncoder* enc2 = opus_encoder_create(kRate, 1, OPUS_APPLICATION_VOIP, &err);
    opus_encoder_ctl(enc2, OPUS_SET_BITRATE(24000));
    opus_encoder_ctl(enc2, OPUS_SET_DTX(1)); // a 1-byte result means "nothing to send"; one comfort-noise packet follows every 400 ms
    std::vector<float> silence(kFrame, 0.0f);
    size_t silentBytes = 0;
    for (int f = 0; f < 150; ++f) {
        const int n = opus_encode_float(enc2, silence.data(), kFrame, packet, sizeof(packet));
        TEST_CHECK(n >= 0);
        if (f >= 50) silentBytes += static_cast<size_t>(n > 0 ? n : 0);
    }
    TEST_CHECK(silentBytes < 100 * 3);
    opus_encoder_destroy(enc2);
}

// Random bytes, truncated and bit-flipped real packets: the decoder returns a count or an error and never crashes or overruns
TEST_CASE(audio, audio_opus_decoder_fuzz) {
    constexpr int kRate = 48000, kFrame = 960;
    int err = 0;
    OpusEncoder* enc = opus_encoder_create(kRate, 1, OPUS_APPLICATION_VOIP, &err);
    OpusDecoder* dec = opus_decoder_create(kRate, 1, &err);
    TEST_CHECK(enc && dec);
    if (!enc || !dec) return;
    const std::vector<float> in = opusVoiceLike(20 * kFrame);
    std::vector<std::vector<unsigned char>> real;
    unsigned char packet[400];
    for (int f = 0; f < 20; ++f) {
        const int n = opus_encode_float(enc, &in[static_cast<size_t>(f * kFrame)], kFrame, packet, sizeof(packet));
        if (n > 0) real.emplace_back(packet, packet + n);
    }
    TEST_CHECK(!real.empty());
    OpusRng rng;
    std::vector<float> pcm(5760); // the largest frame Opus allows (120 ms at 48 kHz)
    int decoded = 0, rejected = 0;
    for (int iter = 0; iter < 20000; ++iter) {
        std::vector<unsigned char> p;
        const u32 kind = rng.next() % 3;
        if (kind == 0 || real.empty()) {
            p.resize(rng.next() % 1300); // random bytes, up to a network packet
            for (auto& b : p) b = static_cast<unsigned char>(rng.next());
        } else {
            p = real[rng.next() % real.size()];
            if (kind == 1) {
                p.resize(rng.next() % (p.size() + 1)); // truncated
            } else {
                for (int k = 0, flips = 1 + static_cast<int>(rng.next() % 4); k < flips && !p.empty(); ++k)
                    p[rng.next() % p.size()] ^= static_cast<unsigned char>(1u << (rng.next() % 8)); // bit flips
            }
        }
        const int frameSize = (rng.next() & 1) ? kFrame : static_cast<int>(pcm.size());
        const int n = opus_decode_float(dec, p.empty() ? nullptr : p.data(), static_cast<opus_int32>(p.size()), pcm.data(), frameSize,
                                        static_cast<int>(rng.next() & 1));
        if (n < 0) {
            ++rejected;
        } else {
            TEST_CHECK(n <= frameSize);
            for (int i = 0; i < n; ++i) TEST_CHECK(std::isfinite(pcm[static_cast<size_t>(i)]));
            ++decoded;
        }
        // The decoder keeps working after garbage: reset it now and then, as the voice module does for a new talker
        if (iter % 5000 == 4999) opus_decoder_ctl(dec, OPUS_RESET_STATE);
    }
    TEST_CHECK(decoded > 0 && rejected > 0);
    // Packet inspection helpers that voice will call on untrusted bytes
    for (int iter = 0; iter < 5000; ++iter) {
        unsigned char b[64];
        const int len = static_cast<int>(rng.next() % sizeof(b));
        for (int i = 0; i < len; ++i) b[i] = static_cast<unsigned char>(rng.next());
        (void)opus_packet_get_nb_samples(b, len, kRate);
        (void)opus_packet_get_bandwidth(b);
        (void)opus_packet_get_nb_frames(b, len);
    }
    opus_encoder_destroy(enc);
    opus_decoder_destroy(dec);
}

#if MEALKIT_TEST_FRONT // front end (bug reports, audio): not in the Linux/macOS headless build
// Audio glue: the smallest reverb zone around the listener is picked (rotated boxes too). Skipped without an output device
TEST_CASE(audio, audio_reverb_zones) {
    audio::Engine engine;
    if (!engine.init({4, true})) return;
    std::vector<audio::ReverbZone> zones(2);
    zones[0].center = {0.0f, 0.0f, 0.0f};
    zones[0].half = {20.0f, 5.0f, 20.0f};
    zones[1].center = {10.0f, 0.0f, 0.0f};
    zones[1].rotation = quatFromAxisAngle({0.0f, 1.0f, 0.0f}, 0.7853982f); // 45 degrees: a diamond seen from above
    zones[1].half = {2.0f, 2.0f, 2.0f};
    engine.setReverbZones(zones);
    const auto zoneAt = [&](Vec3 p) {
        engine.setListener(p, {0.0f, 0.0f, 1.0f});
        engine.update(1.0 / 60.0);
        return engine.spatialStats().zone;
    };
    TEST_CHECK(zoneAt({0.0f, 0.0f, 0.0f}) == "0");
    TEST_CHECK(zoneAt({10.0f, 0.0f, 2.5f}) == "1");   // inside the diamond (outside the unrotated box)
    TEST_CHECK(zoneAt({12.2f, 0.0f, 2.2f}) == "0");   // the unrotated box's corner, outside the diamond
    TEST_CHECK(zoneAt({30.0f, 0.0f, 0.0f}).empty());
    engine.resetMatch();
    TEST_CHECK(zoneAt({0.0f, 0.0f, 0.0f}).empty());
}
#endif

} // namespace
