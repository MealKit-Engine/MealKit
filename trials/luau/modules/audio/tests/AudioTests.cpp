// Vendored copy of module-audio 0.1.21; change it in that repo (tools\module.ps1 update), not here.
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
#if MEALKIT_TEST_HRTF
#include "mealkit/audio/Hrtf.h"
#endif
#include "mealkit/live/Server.h"
#include "mealkit/physics/PhysicsWorld.h"
#include "mealkit/scene/Scene.h"
#endif
#include "mealkit/platform/Input.h"
#include "mealkit/platform/Pack.h"
#include "mealkit/platform/Paths.h"

#include "TestRegistry.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>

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
// Audio glue: the smallest reverb zone around the listener is picked (rotated boxes too)
TEST_CASE(audio, audio_reverb_zones) {
    audio::Engine engine;
    TEST_CHECK(engine.init({4, true, true})); // no device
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

// A project folder with short clips and the given events; the old project root is back when it goes
struct AudioProject {
    std::string dir, oldRoot = projectRoot();
    int version; // of the events file
    explicit AudioProject(const char* name, const std::string& events, int format = 2) : dir(executableDirectory() + "/" + name), version(format) {
        createDirectories(dir + "/assets/sounds");
        for (const char* each : {"a", "b", "c", "both"}) TEST_CHECK(writeTextFile(clip(each), wav(4800)));
        write(events);
        setProjectRoot(dir);
    }
    ~AudioProject() { setProjectRoot(oldRoot); }
    void write(const std::string& events) const {
        TEST_CHECK(writeTextFile(dir + "/assets/sounds.events", "@format audio-events " + std::to_string(version) + "\n\n" + events));
    }
    std::string clip(const std::string& name) const { return dir + "/assets/sounds/" + name + ".wav"; }
    static std::string wav(u32 frames) { // mono, 16 bit, 48 kHz
        std::string out;
        const auto put = [&](u32 v, int bytes) {
            for (int i = 0; i < bytes; ++i) out += static_cast<char>((v >> (8 * i)) & 0xFF);
        };
        out += "RIFF";
        put(36 + frames * 2, 4);
        out += "WAVEfmt ";
        put(16, 4), put(1, 2), put(1, 2), put(48000, 4), put(96000, 4), put(2, 2), put(16, 2);
        out += "data";
        put(frames * 2, 4);
        for (u32 i = 0; i < frames; ++i) put((i / 50) % 2 ? 8000 : 0, 2);
        return out;
    }
};

audio::EngineDesc withoutDevice() {
    audio::EngineDesc desc;
    desc.noDevice = true;
    return desc;
}

// Frames of a game without a device: the clock of the sounds only runs while they are mixed
void play(audio::Engine& engine, f64 seconds) {
    std::vector<f32> out(480 * engine.channels()); // 10 ms at 48 kHz
    for (int i = 0; i < static_cast<int>(seconds * 100.0 + 0.5); ++i) {
        engine.update(0.01);
        engine.render(out.data(), 480);
    }
}

constexpr const char* kBankEvents = "event ea\nclips sounds/a.wav sounds/both.wav\nbank A\n\n"
                                    "event eb\nclips sounds/b.wav\nbank B\n\n"
                                    "event ec\nclips sounds/c.wav sounds/both.wav\nbank C\n";

// setBanks loads exactly the banks it's given; what stays isn't touched, a reload keeps them, resetMatch unloads them
TEST_CASE(audio, audio_banks) {
    const AudioProject project("test_audio_banks", kBankEvents);
    audio::Engine engine;
    engine.setBanks({"A"}); // nothing before init
    TEST_CHECK(!engine.bankLoaded("A"));
    TEST_CHECK(engine.init(withoutDevice()));
    const auto bytes = [&](const char* name) {
        std::vector<audio::BankInfo> banks;
        engine.banks(banks);
        for (const audio::BankInfo& b : banks)
            if (b.name == name) return b.bytes;
        return u64{0};
    };
    const auto clips = [&] {
        engine.update(1.0 / 60.0); // stats
        return engine.stats().clipBytes;
    };
    TEST_CHECK(clips() == 0);
    engine.setBanks({"A", "B", "", "A"}); // an empty name and a second one change nothing
    const u64 one = bytes("B");
    TEST_CHECK(one > 0 && engine.bankLoaded("A") && engine.bankLoaded("B") && !engine.bankLoaded("C"));
    TEST_CHECK(bytes("A") == one * 2 && clips() == one * 3);
    for (const char* name : {"b", "both"}) TEST_CHECK(std::remove(project.clip(name).c_str()) == 0); // decoding one again would fail now
    engine.setBanks({"B", "C"}); // both.wav is used by A and C
    TEST_CHECK(!engine.bankLoaded("A") && engine.bankLoaded("B") && engine.bankLoaded("C"));
    TEST_CHECK(bytes("C") == one * 2 && clips() == one * 3);
    for (const char* name : {"b", "both"}) TEST_CHECK(writeTextFile(project.clip(name), AudioProject::wav(4800)));
    engine.setBanks({"B", "C", "nobody"}); // only a warning
    TEST_CHECK(clips() == one * 3);
    engine.setBanks({"B"});
    TEST_CHECK(!engine.bankLoaded("C") && !engine.bankLoaded("nobody") && clips() == one);

    // A reload keeps loaded banks and decodes the clip an event got
    project.write(std::string(kBankEvents) + "\nevent more\nclips sounds/a.wav\nbank B\n");
    engine.reloadEvents();
    TEST_CHECK(engine.bankLoaded("B") && clips() == one * 2);

    engine.unloadBank("C"); // not loaded
    engine.loadBank("C");
    TEST_CHECK(engine.bankLoaded("C"));
    engine.unloadBank("C");
    TEST_CHECK(!engine.bankLoaded("C") && clips() == one * 2);
    engine.resetMatch();
    TEST_CHECK(!engine.bankLoaded("B") && clips() == 0);
    engine.setBanks({"A"});
    engine.shutdown();
    TEST_CHECK(!engine.bankLoaded("A"));
    TEST_CHECK(engine.init(withoutDevice()));
    TEST_CHECK(!engine.bankLoaded("A"));
}

// In the background: the game goes on, and the end is the same as with loadBank
TEST_CASE(audio, audio_bank_async) {
    const AudioProject project("test_audio_bank_async", kBankEvents);
    audio::Engine engine;
    engine.loadBankAsync("A"); // nothing before init
    TEST_CHECK(engine.bankProgress("A") == 0.0f && !engine.bankLoading("A"));
    TEST_CHECK(engine.init(withoutDevice()));
    const auto wait = [&](const char* bank) {
        f32 last = 0.0f;
        bool forward = true;
        for (int i = 0; i < 2000 && !engine.bankLoaded(bank); ++i) {
            engine.update(0.01);
            forward = forward && engine.bankProgress(bank) >= last;
            last = engine.bankProgress(bank);
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        engine.update(0.01); // stats
        return forward && engine.bankLoaded(bank) && engine.bankProgress(bank) == 1.0f && !engine.bankLoading(bank);
    };
    engine.loadBankAsync("A");
    engine.loadBankAsync("A"); // one load
    TEST_CHECK(engine.bankLoading("A") || engine.bankLoaded("A"));
    TEST_CHECK(wait("A"));
    const u64 bytes = engine.stats().clipBytes;
    engine.unloadBank("A");
    engine.loadBank("A");
    engine.update(0.01);
    TEST_CHECK(bytes > 0 && engine.stats().clipBytes == bytes);
    engine.loadBankAsync("B");
    engine.loadBank("B"); // waits for the rest
    TEST_CHECK(engine.bankLoaded("B"));
    engine.loadBankAsync("C");
    engine.setBanks({"C"});
    TEST_CHECK(engine.bankLoaded("C") && !engine.bankLoaded("A") && !engine.bankLoaded("B"));
    engine.setBanks({});
    std::remove(project.clip("b").c_str());
    engine.loadBankAsync("B");
    TEST_CHECK(wait("B")); // a missing clip is a warning, not a loading screen without an end
    for (int i = 0; i < 20; ++i) { // the end of a match or of the engine in the middle
        engine.loadBankAsync("A");
        engine.loadBankAsync("C");
        if (i % 2) engine.resetMatch();
        else {
            engine.shutdown();
            TEST_CHECK(engine.init(withoutDevice()));
        }
        TEST_CHECK(!engine.bankLoaded("A") && !engine.bankLoading("C"));
    }
}

std::string unbase64(const std::string& text) {
    std::string out;
    u32 v = 0, bits = 0;
    for (const char c : text) {
        const int digit = c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52 : c == '+' ? 62 : c == '/' ? 63 : 64;
        if (digit > 63) break;
        v = v << 6 | static_cast<u32>(digit);
        if ((bits += 6) < 8) continue;
        bits -= 8;
        out += static_cast<char>(v >> bits & 0xFF);
    }
    return out;
}

// A recording is fetched in pieces that make the saved file; the CPU numbers are there only while somebody asks; clips are encoded on request
TEST_CASE(audio, audio_recording) {
    const AudioProject project("test_audio_recording", "event hum\nclips sounds/a.wav\nloop true\n");
    audio::Engine engine;
    TEST_CHECK(!engine.startRecording() && !engine.recording().on);
    TEST_CHECK(engine.init(withoutDevice()));
    live::Server server;
    live::ServerConfig config;
    config.kind = "game";
    config.token = "tok";
    TEST_CHECK(server.start(config));
    audio::addLiveService(server, [&] { return &engine; });
    const auto get = [&](const std::string& path) { return server.handle("GET", "/tok/audio/" + path, "", ""); };
    const auto post = [&](const std::string& path, const std::string& body) { return server.handle("POST", "/tok/audio/" + path, "", body); };
    const auto text = [](const std::string& json, const std::string& key) { // of a field without quotes in it
        const std::string start = "\"" + key + "\":\"";
        const size_t at = json.find(start);
        if (at == std::string::npos) return std::string();
        return json.substr(at + start.size(), json.find('"', at + start.size()) - at - start.size());
    };
    TEST_CHECK(get("record/data").status == 404 && get("record").body.find("\"on\":false,\"seconds\":0.0") != std::string::npos);
    TEST_CHECK(!engine.saveRecording(project.dir + "/none.mkas"));
    for (const char* bad : {"", "on=2", "on=1&maxSeconds=0", "on=1&maxSeconds=x", "on=1&maxSeconds="}) TEST_CHECK(post("record", bad).status == 400);
    TEST_CHECK(post("record", "on=1&maxSeconds=60").status == 200);
    engine.play("hum", {0.0f, 0.0f, 1.0f});
    play(engine, 3.0);
    engine.resetMatch(); // goes on
    play(engine, 1.0);
    TEST_CHECK(engine.recording().on && engine.recording().seconds > 3.5 && engine.recording().dropped == 0);
    TEST_CHECK(post("record", "on=0").status == 200 && !engine.recording().on);
    const u64 bytes = engine.recording().bytes;
    play(engine, 0.5);
    TEST_CHECK(bytes > 0 && engine.recording().bytes == bytes);
    const std::string file = project.dir + "/run.mkas";
    std::string saved;
    TEST_CHECK(engine.saveRecording(file) && readTextFile(file, saved) && saved.compare(0, 4, "MKAS") == 0);
    const std::string whole = get("record/data?chunk=0").body;
    TEST_CHECK(unbase64(text(whole, "head")) + unbase64(text(whole, "data")) == saved);
    audio::RecordedChunks a, b;
    TEST_CHECK(engine.recordedChunks(0, 1, a) && a.first == 0 && a.next == 1 && !a.data.empty()); // one chunk at least
    TEST_CHECK(engine.recordedChunks(a.next, size_t(1) << 20, b) && b.first == 1 && b.head + a.data + b.data == saved);
    TEST_CHECK(engine.recordedChunks(b.next, 1, a) && a.data.empty() && a.next == b.next);

    // CPU
    const auto has = [&](const char* part) { return get("state").body.find(part) != std::string::npos; };
    TEST_CHECK(!has("\"cpu\":") && engine.cpu().buses.empty() && post("profile", "on=yes").status == 400);
    TEST_CHECK(post("profile", "on=1").status == 200);
    engine.play("hum", {0.0f, 0.0f, 1.0f});
    play(engine, 1.5);
    TEST_CHECK(engine.cpu().load > 0.0f && has("\"cpu\":{\"load\":") && has("\"reverbUs\":"));
    play(engine, 4.0);
    TEST_CHECK(has("\"cpu\":")); // the question itself keeps it on
    play(engine, 5.5);
    TEST_CHECK(!engine.profiling() && !has("\"cpu\":"));

    // Encoding
    const audio::ClipEncoder before = audio::Engine::clipEncoder();
    audio::Engine::setClipEncoder({});
    TEST_CHECK(post("encode", "clip=sounds/a.wav&codec=vorbis 5").status == 400);
    audio::Engine::setClipEncoder([](const std::string& wav, const std::string& codec, std::string& out, std::string& error) {
        error = "no " + codec;
        out = wav.substr(0, 4) + codec;
        return codec != "mp3";
    });
    const live::Response encoded = post("encode", "clip=sounds/a.wav&codec=opus 32");
    TEST_CHECK(encoded.status == 200 && unbase64(text(encoded.body, "data")) == "RIFFopus 32" && encoded.body.find("\"after\":11,") != std::string::npos);
    TEST_CHECK(post("encode", "clip=sounds/a.wav&codec=mp3").status == 400 && post("encode", "clip=sounds/none.wav&codec=none").status == 404 &&
               post("encode", "clip=sounds/../sounds/a.wav&codec=none").status == 404 && post("encode", "codec=none").status == 400);
    TEST_CHECK(writeTextFile(project.dir + "/assets/sounds/odd.wav", "OggS, not a WAV") && post("encode", "clip=sounds/odd.wav&codec=none").status == 400);
    audio::Engine::setClipEncoder(before);
    server.stop();
}

constexpr const char* kLineEvents = "event low\nclips sounds/a.wav\nbus voice\npriority 10\nsubtitle sub.low\n\n"
                                    "event middle\nclips sounds/b.wav\nbus voice\npriority 50\n\n"
                                    "event high\nclips sounds/c.wav\nbus voice\npriority 90\n";

// Lines wait for each other by priority; a match's end takes them all
TEST_CASE(audio, audio_lines) {
    const AudioProject project("test_audio_lines", kLineEvents);
    audio::Engine engine;
    engine.say2D("middle"); // nothing before init
    engine.stopLines();
    TEST_CHECK(engine.init(withoutDevice()));
    std::vector<audio::LineInfo> lines;
    const auto names = [&] {
        engine.lines(lines);
        std::string out;
        for (const audio::LineInfo& l : lines) out += (out.empty() ? "" : " ") + l.event + (l.playing ? "*" : "");
        return out;
    };
    engine.say2D("low");
    engine.say("middle", {1.0f, 0.0f, 0.0f});
    TEST_CHECK(names() == "middle low" && engine.subtitles().empty());
    engine.update(1.0 / 60.0);
    TEST_CHECK(names() == "middle* low");
    engine.say2D("high"); // interrupts
    engine.update(1.0 / 60.0);
    TEST_CHECK(names() == "high* low" && !engine.culls().empty() && std::string(engine.culls().back().reason) == "line interrupted");
    engine.stopLines(0.0f);
    TEST_CHECK(names().empty());
    engine.update(1.0);
    engine.say2D("low");
    engine.update(1.0 / 60.0);
    TEST_CHECK(names() == "low*" && engine.subtitles().size() == 1);
    engine.say2D("middle");
    engine.resetMatch();
    TEST_CHECK(names().empty());
}

// Clips in voices/ come from the player's language, then the project's, then as written. A dialogue picks its line by the speaker
TEST_CASE(audio, audio_voices) {
    const AudioProject project("test_audio_voices",
                               "event a\nclips voices/a.wav\nbus voice\nsubtitle sub.a\n\nevent b\nclips voices/b.wav\nbus voice\nsubtitle sub.b\n\n"
                               "event old\nclips voices/old.wav\nbus voice\nsubtitle sub.old\n\n"
                               "event hi.guard\nclips voices/a.wav\nbus voice\ndialogue greet\nspeaker guard\nmouth true\n\n"
                               "event hi.cook\nclips voices/b.wav\nbus voice\ndialogue greet\nspeaker cook\n\n"
                               "event timed.a\nclips voices\\a.wav\nbus voice\nsubtitle sub.a\ncue 0.05 sub.a.en en\ncue 0.05 sub.a.ko ko\n\n"
                               "event timed.b\nclips assets/voices/b.wav\nbus voice\nsubtitle sub.b\ncue 0.05 sub.b.en en\ncue 0.05 sub.b.ko ko\n", 3);
    const auto record = [&](const char* file, f64 seconds) {
        const std::string path = project.dir + "/assets/voices/" + file;
        createDirectories(parentDirectory(path));
        TEST_CHECK(writeTextFile(path, AudioProject::wav(static_cast<u32>(seconds * 48000.0))));
    };
    record("en/a.wav", 0.1);
    record("en/b.wav", 0.2);
    record("ko/a.wav", 0.3); // ko has no b
    record("old.wav", 0.4);
    audio::Engine engine;
    engine.setLanguage("en"); // before init: kept
    TEST_CHECK(engine.init(withoutDevice()));
    TEST_CHECK(engine.voiceLanguages() == std::vector<std::string>({"en", "ko"}) && engine.language() == "en");
    const auto seconds = [&](const char* event) { // which recording it is, by its length
        engine.stopLines(0.0f);
        play(engine, 0.02);
        engine.say2D(event);
        engine.update(0.01);
        return engine.subtitles().size() == 1 ? engine.subtitles()[0].secondsLeft : 0.0f;
    };
    const auto near = [](f32 a, f32 b) { return std::fabs(a - b) < 0.03f; };
    TEST_CHECK(near(seconds("a"), 0.1f) && near(seconds("b"), 0.2f) && near(seconds("old"), 0.4f));
    engine.setLanguage("ko", "en");
    TEST_CHECK(near(seconds("a"), 0.3f) && near(seconds("b"), 0.2f) && near(seconds("old"), 0.4f));
    engine.reloadEvents(); // the language stays
    TEST_CHECK(near(seconds("a"), 0.3f));
    engine.setLanguage("fr", "en"); // no such folder
    TEST_CHECK(near(seconds("a"), 0.1f));
    engine.setLanguage("fr", "de"); // neither has a folder: another language is better than silence
    TEST_CHECK(near(seconds("a"), 0.1f) && near(seconds("old"), 0.4f));

    // Cues go with the recording that is heard: Korean has no b, and a line that plays ends as it began
    const auto keyAt = [&](const char* event, const char* next) {
        engine.stopLines(0.0f);
        play(engine, 0.02);
        engine.say2D(event);
        play(engine, 0.02);
        if (next) engine.setLanguage(next, "en");
        play(engine, 0.05);
        return engine.subtitles().size() == 1 ? engine.subtitles()[0].key : std::string();
    };
    engine.setLanguage("ko", "en");
    TEST_CHECK(keyAt("timed.a", nullptr) == "sub.a.ko" && keyAt("timed.b", nullptr) == "sub.b.en");
    engine.setLanguage("en");
    TEST_CHECK(keyAt("timed.a", "ko") == "sub.a.en");
    engine.setLanguage("ko", "en");
    engine.setLanguage(engine.fallbackLanguage(), engine.language()); // its own strings
    TEST_CHECK(engine.language() == "en" && engine.fallbackLanguage() == "ko");
    engine.setLanguage("fr", "en");

    std::vector<audio::LineInfo> lines;
    TEST_CHECK(engine.dialogue("greet").size() == 2 && engine.dialogue("a").empty());
    engine.stopLines(0.0f);
    play(engine, 0.02);
    engine.say2D("greet", {audio::stateParam("speaker", "cook")});
    engine.update(0.01);
    engine.lines(lines);
    TEST_CHECK(lines.size() == 1 && lines[0].event == "hi.cook" && lines[0].speaker == "cook" && engine.mouthOf("cook") == 0.0f); // no "mouth true"
    engine.stopLines(0.0f);
    play(engine, 0.02);

    live::Server server;
    live::ServerConfig config;
    config.kind = "game";
    config.token = "tok";
    TEST_CHECK(server.start(config));
    audio::addLiveService(server, [&] { return &engine; });
    const auto post = [&](const std::string& path, const std::string& body) { return server.handle("POST", "/tok/audio/" + path, "", body).status; };
    TEST_CHECK(post("say", "event=greet&p.speaker=guard") == 200 && post("say", "event=greet&p.speaker=") == 404 && post("play", "event=greet") == 404);
    play(engine, 0.05);
    TEST_CHECK(engine.mouthOf("guard") > 0.0f && engine.mouthOf("cook") == 0.0f);
    TEST_CHECK(engine.mouthShapeOf("guard").open == engine.mouthOf("guard") && engine.mouthShapeOf("cook").open == 0.0f);
    const std::string state = server.handle("GET", "/tok/audio/state", "", "").body;
    for (const char* part : {"\"dialogue\":\"greet\",\"speaker\":\"guard\",\"mouth\":", "\"language\":\"fr\",\"voiceLanguages\":[\"en\",\"ko\"]"})
        TEST_CHECK(state.find(part) != std::string::npos);
    TEST_CHECK(post("language", "language=ko") == 200 && engine.language() == "ko" && engine.fallbackLanguage() == "en");
    TEST_CHECK(post("language", "language=xx") == 404 && post("language", "") == 400 && engine.language() == "ko");
    engine.setLanguage("en"); // no fallback: the language before becomes it
    TEST_CHECK(post("language", "language=ko") == 200 && engine.language() == "ko" && engine.fallbackLanguage() == "en");
    server.stop();
}

u32 g_warnings = 0; // counted by the sink of audio_synth
std::string g_firstWarning;

// Sounds without a file: nobody looks for one, a parameter moves them, and the state says what plays
TEST_CASE(audio, audio_synth) {
    const AudioProject project("test_audio_synth",
                               "event wind\nspatial false\nloop true\nparameter storm\nsynth base wind\nbase.seed 1\nbase.gust 0\ncurve storm base.strength 0:0 1:1\n\n"
                               "event confirm\nspatial false\nbank menu\nsynth a ui\na.length 0.08\n\n"
                               "event mixed\nspatial false\ngroup any shuffle\nclip one sounds/a.wav\none.in any\nsynth two ui\ntwo.in any\n", 3);
    log::setSink([](log::Level level, double, const char* message) {
        if (level == log::Level::Info) return;
        if (!g_warnings++) g_firstWarning = message;
    });
    g_warnings = 0;
    audio::Engine engine;
    TEST_CHECK(engine.init(withoutDevice()));
    engine.reloadEvents();
    engine.setBanks({"menu"}); // a bank without a clip
    TEST_CHECK(engine.bankLoaded("menu"));
    const audio::Handle wind = engine.play2D("wind", {{"storm", 0.0f}});
    std::vector<f32> block(480 * engine.channels());
    const auto peak = [&](int blocks) {
        f32 most = 0.0f;
        for (int i = 0; i < blocks; ++i) {
            engine.update(0.01);
            engine.render(block.data(), 480);
            for (const f32 v : block) most = std::max(most, std::fabs(v));
        }
        return most;
    };
    peak(20);
    TEST_CHECK(peak(20) < 0.001f && engine.playing(wind));
    engine.setParam(wind, "storm", 1.0f);
    TEST_CHECK(peak(50) > 0.01f);
    std::vector<audio::VoiceInfo> voices;
    engine.voices(voices);
    TEST_CHECK(voices.size() == 1 && voices[0].clip == "synth:base");
    live::Server server;
    live::ServerConfig config;
    config.kind = "game";
    config.token = "tok";
    TEST_CHECK(server.start(config));
    audio::addLiveService(server, [&] { return &engine; });
    TEST_CHECK(server.handle("GET", "/tok/audio/state", "", "").body.find("\"clip\":\"synth:base\"") != std::string::npos);
    server.stop();
    engine.stop(wind);
    peak(10);
    const audio::Handle confirm = engine.play2D("confirm");
    TEST_CHECK(peak(5) > 0.01f);
    peak(20);
    TEST_CHECK(!engine.playing(confirm)); // ends by itself
    engine.play2D("mixed");
    peak(5);
    engine.play2D("mixed"); // the other one of the shuffle
    peak(20);
    log::setSink(nullptr);
    TEST_CHECK(g_warnings == 0);
    if (g_warnings) MEALKIT_WARN("audio_synth: %s", g_firstWarning.c_str());
    project.write("event confirm\nspatial false\nbank menu\nclips sounds/a.wav\n"); // the bank was loaded, so its first clip is too
    engine.reloadEvents();
    peak(1);
    TEST_CHECK(engine.bankLoaded("menu") && engine.stats().clipBytes > 0);
}

// audio/state for a poller: every dropped sound once, with its reason; the fields older tools read are still there. audio/play and audio/say
TEST_CASE(audio, audio_live_service) {
    const AudioProject project("test_audio_live", std::string(kBankEvents) + "\n" + kLineEvents +
                                                      "\nevent slow\nclips sounds/a.wav\ncooldown 100\nparam speed\nparamMax 10\n"
                                                      "\nevent fast\nclips sounds/a.wav\nparam speed\nparamMax 2\npitchAtMax 2\nsubtitle sub.fast\n");
    audio::Engine engine;
    audio::Engine* current = nullptr;
    live::Server server;
    live::ServerConfig config;
    config.kind = "game";
    config.token = "tok";
    TEST_CHECK(server.start(config));
    audio::addLiveService(server, [&] { return current; });
    const auto get = [&](const std::string& query) { return server.handle("GET", "/tok/audio/state" + query, "", "").body; };
    const auto post = [&](const std::string& path, const std::string& body) { return server.handle("POST", "/tok/audio/" + path, "", body).status; };
    const auto has = [](const std::string& text, const std::string& part) { return text.find(part) != std::string::npos; };
    TEST_CHECK(server.handle("GET", "/tok/audio/state", "", "").status == 503);
    TEST_CHECK(engine.init(withoutDevice()));
    current = &engine;

    std::string state = get("");
    for (const char* key : {"\"file\":", "\"events\":8", "\"stats\":{\"realVoices\":0", "\"updateMs\":", "\"clipBytes\":", "\"voices\":[", "\"buses\":[",
                            "\"music\":{", "\"snapshots\":[", "\"spatial\":{", "\"dropSeq\":0,\"drops\":[]", "\"lines\":[]", "\"banks\":[{\"name\":\"\","})
        TEST_CHECK(has(state, key));
    TEST_CHECK(has(state, "{\"name\":\"A\",\"loaded\":false,\"events\":1,\"bytes\":0}"));

    TEST_CHECK(post("play", "event=nobody") == 404 && post("say", "event=nobody") == 404 && post("sing", "event=slow") == 404);
    TEST_CHECK(get("").find("\"dropSeq\":0") != std::string::npos); // a refused request isn't a dropped sound
    TEST_CHECK(post("play", "event=slow&p.speed=5") == 200);
    engine.update(0.5);
    TEST_CHECK(post("play", "event=slow") == 200);
    engine.update(0.5); // cooling down: number 1
    engine.play2D("gone"); // number 2
    engine.update(0.25);
    state = get("?since=0");
    TEST_CHECK(has(state, "\"dropSeq\":2,\"drops\":[{\"seq\":1,\"event\":\"slow\",\"reason\":\"cooldown\",\"age\":0.250},"
                          "{\"seq\":2,\"event\":\"gone\",\"reason\":\"missing event\",\"age\":0.250}]"));
    TEST_CHECK(has(get(""), "\"drops\":[{\"seq\":1,")); // without since: all that are kept
    TEST_CHECK(has(get("?since=2"), "\"dropSeq\":2,\"drops\":[]")); // nothing twice
    engine.play2D("gone");
    TEST_CHECK(has(get("?since=2"), "\"dropSeq\":3,\"drops\":[{\"seq\":3,")); // nothing missed

    TEST_CHECK(post("say", "event=middle&p.x=1") == 200 && post("say", "event=low") == 200 && post("say", "event=slow&p.speed=2") == 200);
    engine.update(0.25);
    state = get("");
    TEST_CHECK(has(state, "\"lines\":[{\"event\":\"middle\",\"playing\":true,\"priority\":50,\"waited\":0},") && has(state, "{\"event\":\"low\",\"playing\":false,"));
    // The parameter reaches the line: at speed 2 it is an octave higher, so the 0.1 s clip and its subtitle last half as long
    engine.stopLines(0.0f);
    engine.update(1.0);
    TEST_CHECK(post("say", "event=fast&p.speed=2") == 200);
    engine.update(0.01);
    TEST_CHECK(engine.subtitles().size() == 1 && std::fabs(engine.subtitles()[0].secondsLeft - 0.05f) < 0.005f);
    server.stop();
}

// An event with several parameters and a parameter with names for its values, and one that measures and moves by itself
constexpr const char* kStateEvents = "event step\nloop true\ncontainer switch\nparam surface\nparameter surface\nsurface.max 2\nsurface.state grass 0\n"
                                     "surface.state wood 1\nparameter wet\nwet.max 10\nwet.default 4\ncurve wet volume 0:1 10:0.5\n"
                                     "clip g sounds/a.wav\ng.when grass\nclip w sounds/b.wav\nw.when wood\n\n"
                                     "event engine\nloop true\nclips sounds/c.wav\nparameter rpm\nrpm.max 10\nrpm.speed 2\n"
                                     "parameter far\nfar.max 100\nfar.source distance\ncurve far lowpass 0:20000 100:500\n"
                                     "modulator shake lfo\nshake.shape square\ncurve shake pitch 0:1 1:1.1\n\n"
                                     "event line\nclips sounds/a.wav\nparameter one\nparameter two\ntwo.state low 1\ntwo.state high 2\ntwo.max 2\n"
                                     "curve one pitch 0:1 1:2\ncurve two pitch 0:1 2:2\nsubtitle sub.line\n";

// The value of a playing sound's parameter or modulator; -1: it has none of that name
f32 valueOf(const audio::Engine& engine, audio::Handle h, const std::string& name) {
    std::vector<audio::ValueInfo> values;
    engine.values(h, values);
    for (const audio::ValueInfo& v : values)
        if (v.name == name) return v.value;
    return -1.0f;
}

// Parameters by the name of a state, for one sound and for all; what is measured; what values() tells
TEST_CASE(audio, audio_states) {
    const AudioProject project("test_audio_states", kStateEvents, 3);
    audio::Engine engine;
    TEST_CHECK(engine.init(withoutDevice()));
    const audio::Handle step = engine.play("step", {1.0f, 0.0f, 0.0f}, {audio::stateParam("surface", "wood"), {"wet", 20.0f}});
    TEST_CHECK(valueOf(engine, step, "surface") == -1.0f); // not before the first update
    engine.update(0.01);
    TEST_CHECK(valueOf(engine, step, "surface") == 1.0f && valueOf(engine, step, "wet") == 10.0f); // the range counts
    engine.setParam(step, "surface", "grass");
    engine.setParam(step, "wet", 2.0f);
    engine.update(0.01);
    TEST_CHECK(valueOf(engine, step, "surface") == 0.0f && valueOf(engine, step, "wet") == 2.0f);
    engine.setParam(step, "surface", "wood");
    engine.setParam(step, "surface", "lava"); // no such state: it stays wood
    engine.setParam(step, "wet", "wood");     // nor of a parameter without states
    const audio::Handle lava = engine.play2D("step", {audio::stateParam("surface", "lava")}); // as if it wasn't given: the default, grass
    engine.update(0.01);
    TEST_CHECK(valueOf(engine, step, "surface") == 1.0f && valueOf(engine, step, "wet") == 2.0f && valueOf(engine, lava, "surface") == 0.0f);
    engine.setParam(step, "surface", "grass");
    engine.stop(lava);
    engine.setGlobalParam("surface", "wood"); // for sounds that aren't told themselves
    const audio::Handle other = engine.play2D("step");
    engine.update(0.01);
    TEST_CHECK(valueOf(engine, other, "surface") == 1.0f && valueOf(engine, step, "surface") == 0.0f && valueOf(engine, other, "wet") == 4.0f);
    TEST_CHECK(engine.culls().empty());
    engine.play2D("step", {{"surface", 2.0f}}); // no clip for it
    engine.update(0.01);
    TEST_CHECK(engine.culls().size() == 1 && std::string(engine.culls()[0].reason) == "nothing picked");

    const audio::Handle car = engine.play("engine", {30.0f, 0.0f, 0.0f});
    engine.update(0.01);
    TEST_CHECK(std::fabs(valueOf(engine, car, "far") - 30.0f) < 0.01f && valueOf(engine, car, "rpm") == 0.0f && valueOf(engine, car, "shake") >= 0.0f);
    engine.setParam(car, "rpm", 10.0f);
    engine.setPosition(car, {50.0f, 0.0f, 0.0f});
    engine.update(0.5);
    TEST_CHECK(std::fabs(valueOf(engine, car, "rpm") - 1.0f) < 0.01f && std::fabs(valueOf(engine, car, "far") - 50.0f) < 0.01f); // 2 units a second
    engine.stopAll();
    engine.update(0.5);
    TEST_CHECK(valueOf(engine, car, "rpm") == -1.0f);
}

// Tracks with times, a start and an end part, a clip that is never played by chance
constexpr const char* kPartEvents = "event boom\ntrack body\ntrack debris\nclip a sounds/a.wav\na.in body\na.to 0.05\ngroup rocks shuffle\n"
                                    "rocks.in debris\nrocks.at 0.06\nrocks.clips sounds/b.wav sounds/c.wav\nparameter size\nsize.default 0.5\n"
                                    "curve size volume 0:0.5 1:1\n\n"
                                    "event machine\nloop true\nclips sounds/a.wav\nclip on sounds/b.wav\non.part start\nclip off sounds/c.wav\noff.part end\n\n"
                                    "event never\nclips sounds/a.wav\nchance 0\n\n"
                                    "event birds\nclips sounds/a.wav\nscatterMin 5\nscatterMax 10\n";

TEST_CASE(audio, audio_parts) {
    const AudioProject project("test_audio_parts", kPartEvents, 3);
    audio::Engine engine;
    TEST_CHECK(engine.init(withoutDevice()));
    std::vector<audio::PartInfo> parts;
    const audio::Handle boom = engine.play2D("boom");
    engine.parts(boom, parts);
    TEST_CHECK(parts.empty() && !engine.playhead({}).valid);
    engine.update(0.01);
    engine.parts(boom, parts);
    TEST_CHECK(parts.size() == 2 && parts[0].track == "body" && parts[0].node == "a" && parts[0].clip == "sounds/a.wav" && !parts[0].waiting);
    TEST_CHECK(parts.size() == 2 && parts[1].track == "debris" && parts[1].node == "rocks" && parts[1].waiting && std::fabs(parts[1].start - 0.06) < 0.001);
    TEST_CHECK(engine.playhead(boom).timeline && std::fabs(engine.playhead(boom).length - 0.16) < 0.001); // the clips are 0.1 s

    const audio::Handle machine = engine.play2D("machine");
    engine.update(0.01);
    TEST_CHECK(engine.playhead(machine).part == mkaudio::Part::Start);
    engine.stop(machine); // the end part plays, so it still counts as playing
    engine.update(0.01);
    TEST_CHECK(engine.playing(machine) && engine.playhead(machine).part == mkaudio::Part::End);
    engine.stop(machine);
    engine.update(0.1);
    engine.update(0.1);
    TEST_CHECK(!engine.playing(machine));

    TEST_CHECK(engine.culls().empty());
    engine.play2D("never");
    engine.update(0.01);
    TEST_CHECK(engine.culls().size() == 1 && std::string(engine.culls()[0].reason) == "chance");
    engine.play("birds", {0.0f, 0.0f, 0.0f}); // the listener is there: a sound in the ring is 5 to 10 m away
    engine.update(0.01);
    std::vector<audio::VoiceInfo> voices;
    engine.voices(voices);
    const auto birds = std::find_if(voices.begin(), voices.end(), [](const audio::VoiceInfo& v) { return v.event == "birds"; });
    TEST_CHECK(birds != voices.end() && birds->distance > 4.99f && birds->distance < 10.01f);
}

TEST_CASE(audio, audio_live_states) {
    const AudioProject project("test_audio_live_states", kStateEvents, 3);
    audio::Engine engine;
    TEST_CHECK(engine.init(withoutDevice()));
    live::Server server;
    live::ServerConfig config;
    config.kind = "game";
    config.token = "tok";
    TEST_CHECK(server.start(config));
    audio::addLiveService(server, [&] { return &engine; });
    const auto post = [&](const std::string& path, const std::string& body) { return server.handle("POST", "/tok/audio/" + path, "", body); };
    const auto drops = [&] { return engine.culls().size(); };
    TEST_CHECK(post("play", "event=step&p.surface=wood&p.wet=3").status == 200);
    engine.update(0.01);
    TEST_CHECK(drops() == 0 && engine.stats().realVoices == 1);
    TEST_CHECK(server.handle("GET", "/tok/audio/state", "", "").body.find("\"params\":{\"surface\":1,\"wet\":3}}") != std::string::npos);
    TEST_CHECK(post("play", "event=step&p.surface=1").status == 200); // numbers as before
    engine.update(0.01);
    TEST_CHECK(drops() == 0 && engine.stats().realVoices == 2);
    TEST_CHECK(post("play", "event=step&p.surface=2").status == 200);
    engine.update(0.01);
    TEST_CHECK(drops() == 1);
    const live::Response refused = post("play", "event=step&p.surface=lava");
    TEST_CHECK(refused.status == 404 && refused.body.find("no state 'lava' of surface") != std::string::npos);
    TEST_CHECK(post("say", "event=step&p.surface=lava").status == 404);
    engine.update(0.01);
    TEST_CHECK(drops() == 1 && engine.stats().realVoices == 2); // a refused request plays nothing

    // A line takes several parameters: two octaves higher, so the 0.1 s clip lasts a quarter
    TEST_CHECK(post("say", "event=line&p.one=1&p.two=high").status == 200);
    engine.update(0.01);
    TEST_CHECK(engine.subtitles().size() == 1 && std::fabs(engine.subtitles()[0].secondsLeft - 0.025f) < 0.005f);
    server.stop();
}

// Every file below a folder with its bytes: what a preview must not touch
std::string folderContents(const std::string& dir) {
    std::vector<std::string> files;
    for (const auto& e : std::filesystem::recursive_directory_iterator(dir)) {
        std::string bytes;
        if (e.is_regular_file()) readTextFile(e.path().string(), bytes);
        files.push_back(e.path().string() + "\n" + bytes);
    }
    std::sort(files.begin(), files.end());
    std::string out;
    for (const std::string& f : files) out += f + "\n";
    return out;
}

std::string formEncode(const std::string& text) {
    std::string out;
    char hex[4];
    for (const char c : text) {
        std::snprintf(hex, sizeof(hex), "%%%02X", static_cast<unsigned>(static_cast<unsigned char>(c)));
        out += hex;
    }
    return out;
}

constexpr const char* kPreviewText = "@format audio-events 2\n\nevent ea\nclips sounds/b.wav\npitch 2\nsubtitle sub.ea\n\nevent fresh\nclips sounds/c.wav\nloop true\n";

struct PreviewGame { // a game with the live service
    const AudioProject project{"test_audio_preview", "event ea\nclips sounds/a.wav\n\nevent hum\nclips sounds/b.wav\nloop true\n"};
    audio::Engine engine;
    live::Server server;
    PreviewGame() {
        TEST_CHECK(engine.init(withoutDevice()));
        live::ServerConfig config;
        config.kind = "game";
        config.token = "tok";
        TEST_CHECK(server.start(config));
        audio::addLiveService(server, [this] { return &engine; });
    }
    ~PreviewGame() { server.stop(); }
    live::Response post(const std::string& path, const std::string& body) { return server.handle("POST", "/tok/audio/" + path, "", body); }
    int preview(const std::string& session, const std::string& more = {}) { return post("preview", "session=" + session + more).status; }
    int send(const std::string& session, const std::string& text) { return preview(session, "&text=" + formEncode(text)); }
    bool previewed() const { return engine.event("fresh") != nullptr; } // else the file on disk
};

// Unsaved events of a tool are heard at once, running sounds go on, and the file on disk comes back when the tool ends or falls silent
TEST_CASE(audio, audio_preview) {
    PreviewGame g;
    const std::string before = folderContents(g.project.dir);
    const audio::Handle ea = g.engine.play2D("ea");
    const audio::Handle hum = g.engine.play2D("hum");
    g.engine.update(0.01);
    TEST_CHECK(g.preview("one") == 409 && g.preview("one", "&end=1") == 200 && g.post("preview", "text=x").status == 400);
    const live::Response sent = g.post("preview", "session=one&text=" + formEncode(std::string(kPreviewText) + "wobble 3\n"));
    TEST_CHECK(sent.status == 200 && sent.body == "{\"ok\":true,\"events\":2,\"warnings\":[\"line 11: unknown key 'wobble' ignored\"]}");
    TEST_CHECK(g.previewed() && g.engine.event("ea")->pitch == 2.0f && g.engine.eventsPath() == g.project.dir + "/assets/sounds.events");
    g.engine.update(0.01);
    TEST_CHECK(g.engine.playing(ea) && !g.engine.playing(hum)); // hum isn't in the text
    TEST_CHECK(g.post("play", "event=fresh").status == 200);    // heard without saving
    g.engine.update(0.01);
    TEST_CHECK(g.engine.stats().realVoices >= 1 && g.engine.culls().empty());
    const std::string state = g.server.handle("GET", "/tok/audio/state", "", "").body;
    TEST_CHECK(state.find("\"preview\":{\"session\":\"one\",\"seconds\":4.98}}") != std::string::npos);

    // Refused texts change nothing
    TEST_CHECK(g.send("one", "@format scene 1\n") == 400 && g.send("one", "") == 400 && g.previewed());
    const live::Response bad = g.post("preview", "session=two&text=" + formEncode("@format audio-events 2\nevent a b\nevent c\nvolume loud\n"));
    TEST_CHECK(bad.status == 400 && bad.body.rfind("{\"ok\":false,\"error\":\"line ", 0) == 0 && g.engine.preview().session == "one");
    TEST_CHECK(g.send("two", std::string(audio::kPreviewMaxText + 1, '#')) == 413 && g.engine.preview().session == "one");
    TEST_CHECK(g.send("one", "#" + std::string(audio::kPreviewMaxText - 1, ' ')) == 200 && !g.previewed()); // the longest

    // Another tool takes over; the first one is told, and can't end it
    TEST_CHECK(g.send("one", kPreviewText) == 200 && g.send("two", kPreviewText) == 200 && g.preview("one") == 409 && g.preview("two") == 200);
    TEST_CHECK(g.preview("one", "&end=1") == 200 && g.previewed());
    TEST_CHECK(g.preview("two", "&end=1") == 200 && !g.previewed() && g.engine.event("hum") && g.engine.event("ea")->pitch == 1.0f);
    TEST_CHECK(g.server.handle("GET", "/tok/audio/state", "", "").body.find("\"preview\"") == std::string::npos);

    // Mute and solo come with the preview and go with it
    const auto silent = [&](size_t me, size_t se, size_t mb, size_t sb) {
        const audio::Audition& a = g.engine.audition();
        return a.muteEvents.size() == me && a.soloEvents.size() == se && a.muteBuses.size() == mb && a.soloBuses.size() == sb;
    };
    TEST_CHECK(g.preview("one", "&muteEvents=ea") == 409 && silent(0, 0, 0, 0));
    TEST_CHECK(g.preview("one", "&muteEvents=ea%0Afresh&soloBuses=sfx&text=" + formEncode(kPreviewText)) == 200 && silent(2, 0, 0, 1));
    TEST_CHECK(g.engine.audition().muteEvents[1] == "fresh" && g.preview("one", "&soloEvents=ea") == 200 && silent(2, 1, 0, 1)); // the rest stays
    TEST_CHECK(g.preview("one", "&muteEvents=") == 200 && silent(0, 1, 0, 1) && g.send("one", kPreviewText) == 200 && silent(0, 1, 0, 1));
    TEST_CHECK(g.send("two", kPreviewText) == 200 && silent(0, 0, 0, 0)); // another tool starts anew
    TEST_CHECK(g.preview("two", "&muteBuses=ui") == 200 && silent(0, 0, 1, 0) && g.preview("two", "&end=1") == 200 && silent(0, 0, 0, 0));

    // A clip a program wrote over is read again, without ending the preview
    TEST_CHECK(g.send("one", kPreviewText) == 200);
    const audio::Handle loop = g.engine.play2D("fresh");
    g.engine.update(0.01);
    TEST_CHECK(std::fabs(g.engine.playhead(loop).length - 0.1) < 0.001 && writeTextFile(g.project.clip("c"), AudioProject::wav(9600)));
    TEST_CHECK(g.post("reload", "clips=sounds/c.wav%0Asounds/gone.wav").body == "{\"ok\":true,\"clips\":1}" && g.previewed());
    g.engine.update(0.01);
    TEST_CHECK(g.engine.playing(loop) && std::fabs(g.engine.playhead(loop).length - 0.2) < 0.001);
    TEST_CHECK(writeTextFile(g.project.clip("c"), AudioProject::wav(4800)) && g.preview("one", "&end=1") == 200);

    // Silence for 5 s ends it, a slow frame counts as a quarter second
    TEST_CHECK(g.send("one", kPreviewText) == 200);
    g.engine.update(10.0);
    TEST_CHECK(g.previewed());
    for (int i = 0; i < 18; ++i) g.engine.update(0.25);
    TEST_CHECK(g.previewed() && g.preview("one") == 200); // kept
    for (int i = 0; i < 19; ++i) g.engine.update(0.25);
    TEST_CHECK(g.previewed());
    g.engine.update(0.25);
    TEST_CHECK(!g.previewed() && g.preview("one") == 409);

    TEST_CHECK(g.send("one", kPreviewText) == 200 && g.post("reload", "").status == 200 && !g.previewed());
    TEST_CHECK(folderContents(g.project.dir) == before); // nothing was written

    // The disk wins: saving ends it
    TEST_CHECK(g.send("one", kPreviewText) == 200);
    g.project.write("event saved\nclips sounds/a.wav\n");
    std::filesystem::last_write_time(g.project.dir + "/assets/sounds.events", std::filesystem::file_time_type::clock::now() + std::chrono::seconds(5));
    g.engine.update(0.25);
    g.engine.update(0.25);
    TEST_CHECK(g.engine.event("saved") && !g.previewed() && g.preview("one") == 409);
}

constexpr const char* kNoticeEvents = "event short\nclips sounds/a.wav\nspatial false\nmarker mid 0.05\n\n"
                                      "event long\nclips sounds/b.wav\nspatial false\nloop true\n\n"
                                      "music tune\nstems sounds/c.wav\nbpm 240\n";

// Listeners hear what they asked for until their Subscription goes, a match ends or the engine does
TEST_CASE(audio, audio_listen) {
    using audio::NoticeKind;
    const AudioProject project("test_audio_listen", kNoticeEvents, 3);
    audio::Subscription orphan;
    TEST_CHECK(!orphan);
    {
        audio::Engine engine;
        TEST_CHECK(engine.init(withoutDevice()));
        const auto step = [&](int n) { play(engine, n * 0.01); };
        std::vector<audio::Notice> heard;
        const auto hear = [&](const audio::Notice& n) { heard.push_back(n); };

        audio::Subscription first = engine.listen(~0u, "short", hear);
        TEST_CHECK(first && heard.empty());
        engine.play2D("long");
        engine.play2D("short");
        TEST_CHECK(heard.empty()); // never inside play()
        step(30);
        TEST_CHECK(heard.size() == 3 && heard[0].kind == NoticeKind::Started && heard[1].kind == NoticeKind::Marker && heard[1].marker == "mid" &&
                   heard[2].kind == NoticeKind::Ended && heard[2].reason == audio::EndReason::Finished && heard[2].name == "short");

        audio::Subscription moved = std::move(first);
        TEST_CHECK(!first && moved);
        heard.clear();
        engine.play2D("short");
        step(30);
        TEST_CHECK(heard.size() == 3);
        moved.reset();
        engine.play2D("short");
        step(30);
        TEST_CHECK(!moved && heard.size() == 3);

        // One sound
        heard.clear();
        const audio::Handle loop = engine.play2D("long");
        const audio::Subscription one = engine.listen(loop, audio::noticeBit(NoticeKind::Ended), hear);
        step(30);
        TEST_CHECK(heard.empty());
        engine.stop(loop);
        step(30);
        TEST_CHECK(heard.size() == 1 && heard[0].reason == audio::EndReason::Stopped);

        // Beats of the music: the bar comes before its first beat
        heard.clear();
        const audio::Subscription beats = engine.listen(audio::noticeBit(NoticeKind::MusicBar) | audio::noticeBit(NoticeKind::MusicBeat), "tune", hear);
        engine.playMusic("tune", audio::Quantize::Immediate);
        step(60);
        TEST_CHECK(heard.size() == 4 && heard[0].kind == NoticeKind::MusicBar && heard[1].kind == NoticeKind::MusicBeat && heard[1].beat == 0 && heard[3].beat == 2);

        // The end of a match: nobody is told, and nobody listens afterwards
        heard.clear();
        engine.resetMatch();
        step(5);
        engine.playMusic("tune", audio::Quantize::Immediate);
        step(60);
        TEST_CHECK(heard.empty() && !beats && !one);
        orphan = engine.listen(~0u, "", hear);
        TEST_CHECK(static_cast<bool>(orphan));
    }
    TEST_CHECK(!orphan); // the engine went first
    orphan.reset();
}

// audio/state?notices= records what happens while somebody asks
TEST_CASE(audio, audio_notices_live) {
    const AudioProject project("test_audio_notices", kNoticeEvents, 3);
    audio::Engine engine;
    TEST_CHECK(engine.init(withoutDevice()));
    live::Server server;
    live::ServerConfig config;
    config.kind = "game";
    config.token = "tok";
    TEST_CHECK(server.start(config));
    audio::addLiveService(server, [&] { return &engine; });
    const auto state = [&](const std::string& query) { return server.handle("GET", "/tok/audio/state" + query, "", "").body; };
    const auto has = [](const std::string& text, const char* part) { return text.find(part) != std::string::npos; };
    const auto shot = [&] {
        engine.play2D("short");
        play(engine, 0.3);
    };
    shot();
    TEST_CHECK(!has(state(""), "\"notice") && engine.notices().empty()); // nobody asked
    TEST_CHECK(has(state("?notices=0"), "\"noticeSeq\":0,\"notices\":[]"));
    shot();
    const std::string all = state("?notices=0");
    TEST_CHECK(has(all, "\"noticeSeq\":3,\"notices\":[{\"seq\":1,\"kind\":\"started\",\"name\":\"short\",\"late\":"));
    TEST_CHECK(has(all, "{\"seq\":2,\"kind\":\"marker\",\"name\":\"short\",\"marker\":\"mid\",") && has(all, "\"kind\":\"ended\",\"name\":\"short\",\"reason\":\"finished\","));
    const std::string rest = state("?notices=2");
    TEST_CHECK(has(rest, "\"noticeSeq\":3") && !has(rest, "\"seq\":2,") && has(rest, "{\"seq\":3,"));
    engine.resetMatch(); // a tool goes on listening
    shot();
    TEST_CHECK(has(state("?notices=3"), "\"noticeSeq\":6"));
    for (int i = 0; i < 60; ++i) engine.update(0.1); // nobody asks for longer than kRecordSeconds
    shot();
    TEST_CHECK(has(state("?notices=0"), "\"noticeSeq\":6,\"notices\":[]"));
}

constexpr const char* kStepEvents = "event step\ncontainer switch\nparam surface\nclips sounds/a.wav sounds/b.wav\n"
                                    "parameter surface\nsurface.max 1\nsurface.state dirt 0\nsurface.state wood 1\n\n"
                                    "event plain\nclips sounds/c.wav\n";

// Floor materials: the field "surface" of scene objects, and the parameter of that name that events get by themselves
TEST_CASE(audio, audio_surfaces) {
    const AudioProject project("test_audio_surfaces", kStepEvents, 3);
    audio::Engine engine;
    TEST_CHECK(engine.init(withoutDevice()));
    scene::Scene scene;
    const auto add = [&](const char* type, const char* surface, Vec3 position, Vec3 scale) -> scene::Entity& {
        scene::Entity& e = scene.add(type, "floor");
        e.position = position;
        e.scale = scale;
        if (*surface) e.fields.push_back({"surface", surface});
        return e;
    };
    add(scene::kTypeSolid, "wood", {0.0f, 0.0f, 0.0f}, {10.0f, 1.0f, 10.0f}); // top at 0.5
    add(scene::kTypeSolid, "", {0.0f, 0.4f, 0.0f}, {10.0f, 1.0f, 10.0f});     // unmarked: not seen
    add(scene::kTypeSolid, "dirt", {20.0f, 0.0f, 0.0f}, {4.0f, 1.0f, 4.0f}).rotation = quatFromAxisAngle({0.0f, 1.0f, 0.0f}, 0.7853982f);
    add(scene::kTypeDecoration, "metal", {40.0f, 0.0f, 0.0f}, {2.0f, 2.0f, 2.0f}).model = "crate.glb";
    add(scene::kTypeSolid, "stone", {60.0f, 0.0f, 0.0f}, {1.0f, 1.0f, 1.0f}); // buried in the hill
    add(scene::kTypeTerrain, "grass", {60.0f, 0.0f, 0.0f}, {20.0f, 4.0f, 20.0f});
    const u32 parent = add(scene::kTypeSolid, "", {100.0f, 0.0f, 0.0f}, {1.0f, 1.0f, 1.0f}).id;
    add(scene::kTypeSolid, "ice", {3.0f, 0.0f, 0.0f}, {1.0f, 1.0f, 1.0f}).parent = parent;
    scene::Entity& tiles = add(scene::kTypeTilemap, "brick", {200.0f, 0.0f, 0.0f}, {1.0f, 1.0f, 2.0f}); // position: the lower left corner of the grid
    for (const auto& [key, value] : reflect::TextFields{{"width", "4"}, {"height", "2"}, {"cellSize", "1"}, {"solid", "1"}, {"cells", ". . . . 1 1 1 ."}}) tiles.fields.push_back({key, value});
    add(scene::kTypeDecoration, "leaves", {-4.0f, 0.5f, 4.0f}, {1.0f, 1.0f, 1.0f}).model = "crate.glb"; // a tree on the wood
    add(scene::kTypeDecoration, "leaves", {-40.0f, 0.0f, 0.0f}, {1.0f, 1.0f, 1.0f}).model = "crate.glb";
    audio::SurfaceShapes shapes;
    shapes.modelBounds = [](const std::string& model, Vec3& min, Vec3& max) {
        min = {-1.0f, 0.0f, -1.0f};
        max = {1.0f, 2.0f, 1.0f};
        return model == "crate.glb";
    };
    shapes.terrainHeight = [](const scene::Entity& terrain, f32 x, f32, f32& y) {
        y = terrain.position.y + 1.0f;
        return std::fabs(x - terrain.position.x) < 10.0f;
    };
    TEST_CHECK(engine.surfaceAt({0.0f, 0.5f, 0.0f}).empty());
    engine.setSurfaces(scene, shapes);
    TEST_CHECK(engine.surfaceAt({0.0f, 0.5f, 0.0f}) == "wood" && engine.surfaceAt({4.9f, 0.5f, -4.9f}) == "wood" && engine.surfaceAt({5.1f, 0.5f, 0.0f}).empty());
    TEST_CHECK(engine.surfaceAt({0.0f, 3.2f, 0.0f}) == "wood" && engine.surfaceAt({0.0f, 3.5f, 0.0f}).empty()); // 3 m down at most
    TEST_CHECK(engine.surfaceAt({0.0f, 0.4f, 0.0f}) == "wood" && engine.surfaceAt({0.0f, -1.0f, 0.0f}).empty()); // feet a little in the floor, and below it
    TEST_CHECK(engine.surfaceAt({22.5f, 0.5f, 0.0f}) == "dirt" && engine.surfaceAt({21.9f, 0.5f, 1.9f}).empty()); // the diamond, not its unrotated box
    TEST_CHECK(engine.surfaceAt({41.5f, 4.0f, 1.5f}) == "metal" && engine.surfaceAt({42.5f, 4.0f, 0.0f}).empty());
    TEST_CHECK(engine.surfaceAt({60.0f, 1.0f, 0.0f}) == "grass" && engine.surfaceAt({69.0f, 1.0f, 0.0f}) == "grass" && engine.surfaceAt({71.0f, 1.0f, 0.0f}).empty());
    TEST_CHECK(engine.surfaceAt({103.0f, 0.5f, 0.0f}) == "ice");
    TEST_CHECK(engine.surfaceAt({200.5f, 1.0f, 0.0f}) == "brick" && engine.surfaceAt({202.9f, 1.0f, 0.9f}) == "brick"); // the solid cells only
    TEST_CHECK(engine.surfaceAt({203.5f, 1.0f, 0.0f}).empty() && engine.surfaceAt({199.5f, 1.0f, 0.0f}).empty());
    TEST_CHECK(engine.surfaceAt({-4.0f, 0.5f, 4.0f}) == "wood");    // under the tree, inside the box around its model
    TEST_CHECK(engine.surfaceAt({-40.0f, 0.5f, 0.0f}) == "leaves"); // in a model with nothing below

    // What the event plays with
    const auto played = [&](const char* event, Vec3 at, std::initializer_list<audio::Param> params = {}) {
        engine.setListener(at, {0.0f, 0.0f, 1.0f});
        const audio::Handle h = engine.play(event, at, params);
        engine.update(0.01);
        std::vector<audio::ValueInfo> values;
        engine.values(h, values);
        for (const audio::ValueInfo& v : values)
            if (v.name == audio::kSurfaceParam) return v.value;
        return -1.0f;
    };
    TEST_CHECK(played("step", {0.0f, 0.5f, 0.0f}) == 1.0f && engine.spatialStats().surface == "wood" && engine.spatialStats().surfaceEvent == "step");
    TEST_CHECK(played("step", {22.5f, 0.5f, 0.0f}) == 0.0f && engine.spatialStats().surface == "dirt");
    TEST_CHECK(played("step", {0.0f, 0.5f, 0.0f}, {audio::stateParam("surface", "dirt")}) == 0.0f && engine.spatialStats().surface == "dirt"); // the caller's
    TEST_CHECK(played("step", {41.5f, 4.0f, 1.5f}) == 0.0f && engine.spatialStats().surface == "metal"); // a word it doesn't have: its default
    TEST_CHECK(played("plain", {0.0f, 0.5f, 0.0f}) == -1.0f && engine.spatialStats().surface == "metal");
    engine.resetMatch();
    TEST_CHECK(engine.surfaceAt({0.0f, 0.5f, 0.0f}).empty() && played("step", {0.0f, 0.5f, 0.0f}) == 0.0f && engine.spatialStats().surface.empty());
}

constexpr const char* kMusicEvents = "music plain\nstems sounds/long.wav\nbpm 120\n\n"
                                     "music battle\nstems sounds/long.wav\nbpm 240\nsection calm 0\nsection loud 2 4\njump calm loud at bar if threat = 1\njump calm calm\n"
                                     "jump loud loud\nparameter threat\n\n"
                                     "music radio\ntracks plain battle\n";

// Sections, playlists and audio/music. The jumps themselves are tested in the runtime
TEST_CASE(audio, audio_music) {
    const AudioProject project("test_audio_music", kMusicEvents, 3);
    TEST_CHECK(writeTextFile(project.clip("long"), AudioProject::wav(4 * 48000)));
    audio::Engine engine;
    TEST_CHECK(!engine.musicGoTo("calm") && !engine.musicTrack("battle")); // before init
    engine.musicNext();
    TEST_CHECK(engine.init(withoutDevice()));
    live::Server server;
    live::ServerConfig config;
    config.kind = "game";
    config.token = "tok";
    TEST_CHECK(server.start(config));
    audio::addLiveService(server, [&] { return &engine; });
    const auto post = [&](const std::string& body) { return server.handle("POST", "/tok/audio/music", "", body).status; };
    const auto state = [&](const std::string& query = {}) { return server.handle("GET", "/tok/audio/state" + query, "", "").body; };
    const auto has = [](const std::string& text, const char* part) { return text.find(part) != std::string::npos; };
    const auto run = [&](f64 seconds) { play(engine, seconds); };
    TEST_CHECK(engine.musicTrack("battle") && engine.musicTrack("battle")->sections.size() == 2 && !engine.musicTrack("gone"));
    TEST_CHECK(has(state(), "\"music\":{\"track\":\"\",\"next\":\"\",") && has(state(), "\"section\":\"\",\"nextSection\":\"\""));
    for (const char* bad : {"", "at=bar", "track=battle&stop=1", "next=1&stop=1", "track=battle&at=soon", "stop=1&at=bar", "next=1", "track=battle&section=loud"}) TEST_CHECK(post(bad) == 400);
    TEST_CHECK(post("track=gone") == 404 && post("section=loud") == 404 && engine.music().track.empty());

    // A condition: the game says what happens, and the section follows at the next bar (1 s here)
    std::vector<std::string> entered;
    const audio::Subscription sections = engine.listen(audio::noticeBit(audio::NoticeKind::MusicSection), "battle", [&](const audio::Notice& n) { entered.push_back(n.marker); });
    state("?notices=0");
    TEST_CHECK(post("track=battle") == 200);
    run(0.5);
    TEST_CHECK(engine.music().section == "calm" && has(state("?notices=0"), "\"kind\":\"musicSection\",\"name\":\"battle\",\"section\":\"calm\""));
    TEST_CHECK(has(state(), "\"section\":\"calm\"") && has(state(), "\"playlist\":\"\",\"bpm\":240,\"beats\":4}"));
    engine.setGlobalParam("threat", 1.0f);
    run(1.0);
    TEST_CHECK(engine.music().section == "loud" && (entered == std::vector<std::string>{"calm", "loud"}));
    engine.setGlobalParam("threat", 0.0f);

    // By hand
    TEST_CHECK(post("section=calm&at=beat") == 200);
    run(0.6);
    TEST_CHECK(engine.music().section == "calm" && post("track=battle&section=loud&at=immediate") == 200 && post("section=gone") == 404);
    run(0.3);
    TEST_CHECK(engine.music().section == "loud" && !engine.musicGoTo("gone"));

    // A playlist
    TEST_CHECK(post("track=radio&at=immediate") == 200);
    run(0.5);
    TEST_CHECK(engine.music().playlist == "radio" && engine.music().track == "plain" && post("next=1&at=immediate") == 200);
    run(0.5);
    TEST_CHECK(engine.music().track == "battle" && has(state(), "\"playlist\":\"radio\""));
    TEST_CHECK(post("track=radio&section=loud") == 200 && post("track=battle&section=loud") == 200 && post("track=plain&section=loud") == 400); // the playlist or its track
    TEST_CHECK(post("stop=1") == 200);
    run(1.5);
    TEST_CHECK(engine.music().track.empty());
    server.stop();
}

constexpr const char* kMixEvents = "mixbus master\nlimiter true\neffect late compressor\nlate.on false\nlate.makeup 6\n\n"
                                   "mixbus hall\neffect room reverb\nroom.dry 0\n\n"
                                   "mixbus sfx\nsend hall 0.25\neffect grit distortion\ngrit.drive 6\nhdrWindow 30\n\n"
                                   "snapshot tv\nfade 0\noutput true\nset master late.on 1\n\n"
                                   "snapshot hurt\nfade 0\npriority 3\nset sfx grit.drive 20\n\n"
                                   "snapshot night\nfade 0\noutput true\nset master late.on 1\nset master late.threshold -30\n\n"
                                   "event hum\nclips sounds/a.wav\nloop true\nloudness 12\nspatial false\n";

// Snapshot intensity, effect values and output presets, in code and through the live service. The output is the player's: a match doesn't take it
TEST_CASE(audio, audio_mixing) {
    const AudioProject project("test_audio_mixing", kMixEvents, 3);
    audio::Engine engine;
    TEST_CHECK(engine.init(withoutDevice()));
    live::Server server;
    live::ServerConfig config;
    config.kind = "game";
    config.token = "tok";
    TEST_CHECK(server.start(config));
    audio::addLiveService(server, [&] { return &engine; });
    const auto post = [&](const std::string& path, const std::string& body) { return server.handle("POST", "/tok/audio/" + path, "", body); };
    const auto has = [&](const std::string& part) { return server.handle("GET", "/tok/audio/state", "", "").body.find(part) != std::string::npos; };
    const auto step = [&](int n = 5) {
        for (int i = 0; i < n; ++i) engine.update(0.05);
    };
    const auto snapshot = [&](const std::string& name) {
        std::vector<audio::SnapshotInfo> all;
        engine.snapshots(all);
        for (const audio::SnapshotInfo& s : all)
            if (s.name == name) return s;
        TEST_CHECK(false);
        return audio::SnapshotInfo{};
    };
    const auto effectOn = [&](const std::string& bus, const std::string& id) {
        std::vector<audio::BusInfo> buses;
        engine.buses(buses);
        for (const audio::BusInfo& b : buses)
            for (const audio::EffectInfo& e : b.effects)
                if (b.name == bus && e.id == id) return e.on;
        TEST_CHECK(false);
        return false;
    };
    TEST_CHECK((engine.outputs() == std::vector<std::string>{"tv", "night"}) && engine.output().empty());
    engine.play2D("hum");
    step();
    TEST_CHECK(has("\"output\":\"\",\"snapshots\":[") && has("{\"name\":\"hurt\",\"on\":false,\"weight\":0,\"intensity\":1,\"priority\":3,\"output\":false}"));
    TEST_CHECK(has("\"sends\":[{\"bus\":\"hall\",\"amount\":0.25}],\"effects\":[{\"id\":\"grit\",\"kind\":\"distortion\",\"on\":true,\"gain\":1}]"));
    TEST_CHECK(has("{\"id\":\"late\",\"kind\":\"compressor\",\"on\":false") && has("\"hdr\":[{\"bus\":\"sfx\",\"top\":") && has("\"window\":30}]"));

    // Snapshot
    TEST_CHECK(post("snapshot", "name=hurt&on=1&intensity=0.5").body == "{\"ok\":true}");
    step();
    TEST_CHECK(engine.snapshot("hurt") && snapshot("hurt").intensity == 0.5f && has("\"intensity\":0.5"));
    TEST_CHECK(post("snapshot", "name=hurt&intensity=1").status == 200 && engine.snapshot("hurt") && post("snapshot", "name=hurt&on=0").status == 200);
    step();
    TEST_CHECK(!engine.snapshot("hurt") && snapshot("hurt").intensity == 1.0f);
    engine.setSnapshot("gone", true); // a name the file doesn't have stays unknown
    TEST_CHECK(post("snapshot", "name=gone&on=1").status == 404 && post("snapshot", "on=1").status == 404 && post("snapshot", "name=hurt").status == 400);
    for (const char* bad : {"on=yes", "intensity=2", "intensity=-1", "intensity=x", "intensity=nan"}) TEST_CHECK(post("snapshot", std::string("name=hurt&") + bad).status == 400);
    TEST_CHECK(post("snapshot", "name=night&on=1").status == 400 && !engine.snapshot("hurt"));

    // Output
    TEST_CHECK(post("output", "name=night").status == 200 && engine.output() == "night");
    step();
    TEST_CHECK(effectOn("master", "late") && has("\"output\":\"night\""));
    TEST_CHECK(post("output", "name=gone").status == 404 && post("output", "name=hurt").status == 404 && post("output", "").status == 400 && engine.output() == "night");

    // A match ends: what it set is gone, what the player chose stays. It also stays when the file is read again
    engine.setSnapshot("hurt", true);
    engine.setSnapshotIntensity("hurt", 0.25f);
    engine.setEffect("sfx", "grit", "on", 0.0f);
    step();
    TEST_CHECK(!effectOn("sfx", "grit"));
    engine.resetMatch();
    step();
    TEST_CHECK(effectOn("sfx", "grit") && !engine.snapshot("hurt") && snapshot("hurt").intensity == 1.0f);
    TEST_CHECK(engine.output() == "night" && effectOn("master", "late"));
    TEST_CHECK(post("reload", "").status == 200);
    step();
    TEST_CHECK(engine.output() == "night" && effectOn("master", "late"));
    TEST_CHECK(post("output", "name=").status == 200 && engine.output().empty());
    step();
    TEST_CHECK(!effectOn("master", "late"));

    // A preset the file doesn't have: plays as none, and starts when it comes
    engine.setOutput("later");
    step();
    TEST_CHECK(engine.output() == "later" && !effectOn("master", "late"));
    project.write(std::string(kMixEvents) + "\nsnapshot later\nfade 0\noutput true\nset master late.on 1\n");
    engine.reloadEvents();
    step();
    TEST_CHECK(engine.outputs().size() == 3 && effectOn("master", "late"));
    server.stop();
}

constexpr const char* kSpaceEvents = "material wood volume 0.5 lowpass 2000\nmaterial default volume 0.2 lowpass 800\n\n"
                                     "mixbus master\n\nmixbus sfx\neffect grit distortion\ngrit.drive 6\n\n"
                                     "snapshot hurt\nfade 0\nset sfx grit.drive 20\n\n"
                                     "event hum\nclips sounds/a.wav\nloop true\nsize 2\nmaxDistance 50\nmaxInstances 32\n";

const audio::VoiceInfo* voiceOf(const audio::Engine& engine, audio::Handle h, std::vector<audio::VoiceInfo>& voices) {
    engine.voices(voices);
    for (const audio::VoiceInfo& v : voices)
        if (v.handle.index == h.index && v.handle.generation == h.generation) return &v;
    return nullptr;
}

// The game's own recording in an event, and its VCA fader, also after the device was opened again
TEST_CASE(audio, audio_game_sound) {
    const AudioProject project("test_audio_game_sound", "vca fx 0.5\n\nmixbus sfx\nvca fx\n\nevent say\nclips sounds/a.wav\nspatial false\nloop true\n", 3);
    audio::Engine engine;
    TEST_CHECK(engine.init(withoutDevice()));
    engine.setVcaVolume("fx", 0.25f);
    const audio::Handle h = engine.play2DWith("say", project.clip("b"));
    play(engine, 0.1);
    std::vector<audio::VoiceInfo> voices;
    const audio::VoiceInfo* v = voiceOf(engine, h, voices);
    TEST_CHECK(v && v->clip == project.clip("b"));
    engine.setSurround(true);
    TEST_CHECK(engine.ready() && engine.playing(engine.play2DWith("say", project.clip("c"))));
}

// How much of a sound is hidden (5 rays), walls followed by their material, and rays that stay in the budget of a frame
TEST_CASE(audio, audio_walls) {
    physics::PhysicsWorld world;
    world.init(64, 1);
    physics::BodyDesc wall;
    wall.motion = physics::Motion::Static;
    wall.position = {0.0f, 3.0f, 5.0f};
    world.createBox({5.0f, 2.5f, 0.1f}, wall); // hides the upper of the five points only
    std::vector<audio::VoiceInfo> voices;
    {
        const AudioProject project("test_audio_walls", "event hum\nclips sounds/a.wav\nloop true\nsize 2\nmaxDistance 50\nmaxInstances 32\n", 3); // no materials
        audio::EngineDesc desc = withoutDevice();
        desc.occlusionRays = 5;
        audio::Engine engine;
        TEST_CHECK(engine.init(desc));
        engine.setListener({}, {0.0f, 0.0f, 1.0f});
        engine.setOcclusionWorld(&world);
        const audio::Handle h = engine.play("hum", {0.0f, 0.0f, 10.0f});
        play(engine, 3.0);
        const audio::VoiceInfo* v = voiceOf(engine, h, voices);
        TEST_CHECK(v && std::fabs(v->blocked - 0.2f) < 0.01f);
        engine.setOcclusionRays(1); // the middle is free
        play(engine, 3.0);
        v = voiceOf(engine, h, voices);
        TEST_CHECK(v && v->blocked < 0.01f && engine.spatialStats().rays == 1);

        engine.setOcclusionRays(5);
        for (int i = 1; i < 16; ++i) {
            engine.play("hum", {static_cast<f32>(i) - 8.0f, 0.0f, 12.0f});
            play(engine, 0.1);
        }
        u32 rays = 0;
        for (int i = 0; i < 100; ++i) {
            play(engine, 0.01);
            rays += engine.spatialStats().rays;
        }
        TEST_CHECK(rays > 400 && rays <= 100 * audio::kOcclusionRayBudget + 8);
    }

    const AudioProject project("test_audio_walls", kSpaceEvents, 3);
    audio::Engine engine;
    TEST_CHECK(engine.init(withoutDevice()));
    engine.setListener({}, {0.0f, 0.0f, 1.0f});
    physics::BodyId walls[4];
    for (int i = 0; i < 4; ++i) {
        wall.position = {0.0f, 0.0f, 20.0f + static_cast<f32>(i)};
        walls[i] = world.createBox({5.0f, 5.0f, 0.1f}, wall);
    }
    std::vector<u32> asked;
    engine.setWallMaterials([&](u32 body) {
        asked.push_back(body);
        return std::string("wood");
    });
    engine.setOcclusionWorld(&world); // every frame in a game: it leaves the materials alone
    const audio::Handle h = engine.play("hum", {0.0f, 0.0f, 30.0f});
    play(engine, 3.0);
    TEST_CHECK(asked.size() >= 3 && asked.size() % 3 == 0 && asked[0] == walls[0] && asked[1] == walls[1] && asked[2] == walls[2]);
    TEST_CHECK(std::find(asked.begin(), asked.end(), walls[3]) == asked.end()); // three walls at most
    const audio::VoiceInfo* v = voiceOf(engine, h, voices);
    TEST_CHECK(v && v->blocked > 0.99f && engine.spatialStats().rays == 3);
    asked.clear();
    engine.setOcclusionWorld(&world);
    play(engine, 0.2);
    TEST_CHECK(!asked.empty());
    engine.resetMatch(); // ends the game's own materials and the number of rays
    engine.setOcclusionWorld(&world);
    asked.clear();
    engine.play("hum", {0.0f, 0.0f, 30.0f});
    play(engine, 0.2);
    TEST_CHECK(asked.empty());
    engine.setOcclusionWorld(nullptr);

    // Only the upper point is hidden: the wall's material counts though the middle is free
    physics::PhysicsWorld half;
    half.init(64, 1);
    wall.position = {0.0f, 3.0f, 5.0f};
    half.createBox({5.0f, 2.8f, 0.1f}, wall); // from 0.2 up
    engine.setOcclusionRays(5);
    engine.setWallMaterials([&](u32 body) {
        asked.push_back(body);
        return std::string("wood");
    });
    engine.setOcclusionWorld(&half);
    play(engine, 0.2);
    TEST_CHECK(!asked.empty());
    engine.setOcclusionWorld(nullptr);
}

// Rooms are reverb zones with a room name, portals are boxes whose thinnest side is the way through
TEST_CASE(audio, audio_rooms) {
    const AudioProject project("test_audio_rooms", kSpaceEvents, 3);
    audio::Engine engine;
    TEST_CHECK(engine.init(withoutDevice()));
    scene::Scene s;
    const auto add = [&](const char* type, const char* name, Vec3 position, Vec3 size, reflect::TextFields fields) {
        scene::Entity& e = s.add(type, name);
        e.position = position;
        e.scale = size;
        e.fields = std::move(fields);
    };
    add(scene::kTypeReverbZone, "z1", {-5.0f, 0.0f, 0.0f}, {10.0f, 4.0f, 10.0f}, {{"room", "hall"}});
    add(scene::kTypeReverbZone, "z2", {5.0f, 0.0f, 0.0f}, {10.0f, 4.0f, 10.0f}, {{"room", "cellar"}});
    add(scene::kTypeReverbZone, "z3", {5.0f, 0.0f, 0.0f}, {2.0f, 2.0f, 2.0f}, {}); // reverb only
    add("sound_portal", "door", {0.0f, 0.0f, 0.0f}, {0.1f, 2.0f, 1.0f}, {{"open", "0.5"}});
    add("sound_portal", "lost", {-5.0f, 0.0f, 0.0f}, {0.1f, 2.0f, 1.0f}, {});
    add("sound_portal", "window", {-5.0f, 1.0f, 5.0f}, {2.0f, 1.0f, 0.1f}, {});
    engine.setPortalOpen("window", 0.25f); // before the scene's sounds are set: kept
    engine.setReverbZones(s);
    TEST_CHECK((engine.roomNames() == std::vector<std::string>{"hall", "cellar"}) && engine.hasRooms());
    TEST_CHECK(engine.roomAt({-1.0f, 0.0f, 0.0f}) == "hall" && engine.roomAt({5.0f, 0.0f, 0.0f}) == "cellar" && engine.roomAt({0.0f, 9.0f, 0.0f}).empty());
    std::vector<audio::PortalInfo> portals;
    engine.portals(portals);
    TEST_CHECK(portals.size() == 3 && portals[0].name == "door" && portals[0].open == 0.5f && portals[1].open == 1.0f && portals[2].open == 0.25f);
    const auto joins = [&](size_t i, const char* a, const char* b) { return (portals[i].a == a && portals[i].b == b) || (portals[i].a == b && portals[i].b == a); };
    TEST_CHECK(joins(0, "hall", "cellar") && joins(1, "hall", "hall") && joins(2, "hall", ""));

    engine.setListener({-2.0f, 0.0f, 0.0f}, {1.0f, 0.0f, 0.0f});
    const audio::Handle h = engine.play("hum", {2.0f, 0.0f, 0.0f});
    engine.setPortalOpen("door", 2.0f); // at most 1
    play(engine, 1.0);
    engine.portals(portals);
    std::vector<audio::VoiceInfo> voices;
    const audio::VoiceInfo* v = voiceOf(engine, h, voices);
    TEST_CHECK(portals[0].open == 1.0f && v && v->room == "cellar" && v->viaPortal);

    live::Server server;
    live::ServerConfig config;
    config.kind = "game";
    config.token = "tok";
    TEST_CHECK(server.start(config));
    audio::addLiveService(server, [&] { return &engine; });
    const auto has = [&](const std::string& part) { return server.handle("GET", "/tok/audio/state", "", "").body.find(part) != std::string::npos; };
    TEST_CHECK(has("\"rooms\":[\"hall\",\"cellar\"]") && has("{\"name\":\"door\",\"open\":1,\"a\":") && has("\"spatializer\":\"\",\"channels\":2}"));
    TEST_CHECK(has("\"roomBoxes\":[{\"room\":\"hall\",\"x\":-5,\"y\":0,\"z\":0,\"hx\":5,\"hy\":2,\"hz\":5,\"yaw\":") && has("\"listeners\":[{\"listener\":0,\"x\":-2,\"y\":0,"));
    TEST_CHECK(has("\"hw\":0.5,\"hh\":1,\"yaw\":"));
    TEST_CHECK(has("\"room\":\"cellar\",\"path\":\"portal\"") && has("\"listener\":0,\"blocked\":"));
    engine.resetMatch();
    TEST_CHECK(!engine.hasRooms() && has("\"rooms\":[],\"portals\":[],") && !has("\"path\":\"portal\""));
    server.stop();
}

// Other speakers open the device again. What the game and the player set is still there; an equal choice does nothing
TEST_CASE(audio, audio_surround) {
    const AudioProject project("test_audio_surround", kSpaceEvents, 3);
    audio::Engine engine;
    TEST_CHECK(engine.init(withoutDevice()) && engine.channels() == 2 && !engine.surround());
    engine.setBusVolume("sfx", 0.25f);
    engine.setSnapshot("hurt", true);
    u32 started = 0;
    const audio::Subscription all = engine.listen(audio::noticeBit(audio::NoticeKind::Started), "hum", [&](const audio::Notice&) { ++started; });
    const u32 stream = engine.openStream("sfx", 48000, false);
    const std::vector<f32> silence(480, 0.0f);
    const Vec3 near{0.0f, 0.0f, 2.0f};
    const audio::Handle old = engine.play("hum", near);
    play(engine, 0.1);
    TEST_CHECK(started == 1 && engine.playing(old) && engine.pushStream(stream, silence.data(), 480) == 480);
    engine.setSurround(false);
    TEST_CHECK(engine.playing(old));
    engine.setSurround(true);
    TEST_CHECK(engine.surround() && engine.ready() && !engine.playing(old));
    TEST_CHECK(engine.busVolume("sfx") == 0.25f && engine.snapshot("hurt") && engine.event("hum"));
    const audio::Handle now = engine.play("hum", near);
    play(engine, 0.1);
    TEST_CHECK(started == 2 && engine.playing(now) && !engine.playing(old)); // an old handle is never another sound
    TEST_CHECK(engine.pushStream(stream, silence.data(), 480) == 480);
    engine.closeStream(stream);
    TEST_CHECK(engine.pushStream(stream, silence.data(), 480) == 0);
    engine.setSurround(false);
    TEST_CHECK(engine.channels() == 2);
}

// Split screen turns several listeners on and off again: the device is opened again with what was set
TEST_CASE(audio, audio_max_listeners) {
    const AudioProject project("test_audio_max_listeners", kSpaceEvents, 3);
    audio::Engine engine;
    TEST_CHECK(engine.init(withoutDevice()) && engine.maxListeners() == 1);
    engine.setBusVolume("sfx", 0.25f);
    const std::vector<audio::ListenerPose> two{{{0.0f, 0.0f, 0.0f}}, {{50.0f, 0.0f, 0.0f}}};
    engine.setListeners(two);
    TEST_CHECK(engine.listeners().size() == 1);
    engine.setMaxListeners(2);
    engine.setListeners(two);
    TEST_CHECK(engine.ready() && engine.maxListeners() == 2 && engine.listeners().size() == 2 && engine.busVolume("sfx") == 0.25f);
    const audio::Handle far = engine.play("hum", {50.0f, 0.0f, 2.0f}); // beside the second one
    play(engine, 0.1);
    TEST_CHECK(engine.playing(far));
    engine.setMaxListeners(1);
    TEST_CHECK(engine.maxListeners() == 1 && engine.listeners().size() == 1 && engine.ready());
}

// Who listens to a sound hears that the device ended it, music goes on without a second start, and music that was stopped stays away
TEST_CASE(audio, audio_restart_music) {
    const AudioProject project("test_audio_restart", "event hum\nclips sounds/a.wav\nloop true\n\nmusic song\nstems sounds/a.wav\n");
    audio::Engine engine;
    TEST_CHECK(engine.init(withoutDevice()));
    using audio::NoticeKind;
    u32 started = 0, ended = 0;
    std::vector<audio::Notice> hum;
    const audio::Subscription music = engine.listen(audio::noticeBit(NoticeKind::MusicStarted) | audio::noticeBit(NoticeKind::MusicEnded), {},
                                                    [&](const audio::Notice& n) { ++(n.kind == NoticeKind::MusicStarted ? started : ended); });
    engine.playMusic("song");
    const audio::Handle h = engine.play2D("hum");
    const audio::Subscription one = engine.listen(h, audio::noticeBit(NoticeKind::Ended), [&](const audio::Notice& n) { hum.push_back(n); });
    const audio::Handle over = engine.play2D("hum"); // ended before the device opens again: its listener isn't told twice
    u32 told = 0;
    const audio::Subscription early = engine.listen(over, audio::noticeBit(NoticeKind::Ended), [&](const audio::Notice&) { ++told; });
    engine.stop(over);
    play(engine, 0.3);
    TEST_CHECK(started == 1 && ended == 0 && hum.empty() && told == 1);
    engine.playMusic("nothing"); // no such track: what plays stays the music that comes back
    engine.setSurround(true);
    TEST_CHECK(told == 1);
    TEST_CHECK(hum.size() == 1 && hum[0].reason == audio::EndReason::Stopped && hum[0].handle.index == h.index);
    play(engine, 0.3);
    TEST_CHECK(engine.music().track == "song" && started == 1 && ended == 0 && hum.size() == 1);
    engine.stopMusic(2.0f);
    play(engine, 0.1);
    engine.setSurround(false); // while it fades out
    play(engine, 0.1);
    TEST_CHECK(engine.music().track.empty() && started == 1 && ended == 1);
}

struct TestSpatializer : audio::HeadphoneSpatializer {
    struct Effect : mkaudio::SpatialEffect {
        void process(const float* mono, float* const* out, uint32_t frames, const mkaudio::SpatialSource&) noexcept override {
            for (uint32_t i = 0; i < frames; ++i) out[0][i] = out[1][i] = mono[i];
        }
        void reset() noexcept override {}
    };
    u32 opened = 0, loads = 0;
    State now = State::Unloaded;
    const char* name() const override { return "test"; }
    bool open(uint32_t, uint32_t, uint32_t, std::string&) override { return ++opened > 0; }
    std::unique_ptr<mkaudio::SpatialEffect> create() override { return std::make_unique<Effect>(); }
    State state() const override { return now; }
    void load() override {
        ++loads;
        now = State::Loading;
    }
};

// The spatializer isn't touched before the player wants headphones, isn't heard before it is read, and is gone after a match
TEST_CASE(audio, audio_headphones) {
    const AudioProject project("test_audio_headphones", kSpaceEvents, 3);
    audio::Engine engine;
    TEST_CHECK(engine.init(withoutDevice()) && !engine.hasSpatializer());
    const auto ears = std::make_shared<TestSpatializer>();
    engine.setSpatializer(ears);
    engine.play("hum", {3.0f, 0.0f, 0.0f});
    play(engine, 0.1);
    TEST_CHECK(engine.hasSpatializer() && ears->opened == 0 && ears->loads == 0);
    engine.setHeadphones(true);
    play(engine, 0.1);
    TEST_CHECK(ears->opened == 1 && ears->loads == 1 && engine.spatializerName().empty());
    ears->now = audio::HeadphoneSpatializer::State::Ready;
    engine.play("hum", {3.0f, 0.0f, 0.0f});
    play(engine, 0.1);
    TEST_CHECK(engine.spatializerName() == "test");
    engine.setHeadphones(false);
    play(engine, 0.1);
    TEST_CHECK(engine.spatializerName().empty() && ears->opened == 1);
    engine.setHeadphones(true);
    engine.resetMatch();
    TEST_CHECK(!engine.hasSpatializer() && engine.headphones() && ears.use_count() == 1);
    play(engine, 0.1);
    engine.setSpatializer(ears); // the next match, with headphones on: the device opens now, so what start() plays stays
    TEST_CHECK(ears->opened == 2);
    const audio::Handle first = engine.play("hum", {3.0f, 0.0f, 0.0f});
    play(engine, 0.1);
    TEST_CHECK(engine.playing(first) && ears->opened == 2);
    engine.resetMatch();

#if MEALKIT_TEST_HRTF // built with Steam Audio: a file that isn't there leaves the panning
    audio::useHrtf(engine, "hrtf/none.sofa");
    for (int i = 0; i < 50; ++i) {
        play(engine, 0.01);
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    TEST_CHECK(engine.hasSpatializer() && engine.spatializerName().empty());
    engine.resetMatch();

    std::string table; // the one in the repository is read and used
    TEST_CHECK(readTextFile(std::string(MEALKIT_ENGINE_DIR) + "/third_party/steamaudio/data/cipic_124.sofa", table));
    createDirectories(project.dir + "/assets/hrtf");
    TEST_CHECK(writeTextFile(project.dir + "/assets/" + audio::kHrtfFile, table));
    audio::useHrtf(engine);
    for (int i = 0; i < 5000 && engine.spatializerName().empty(); ++i) {
        play(engine, 0.01);
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    TEST_CHECK(engine.spatializerName() == "HRTF");
    const audio::Handle side = engine.play("hum", {3.0f, 0.0f, 0.0f});
    play(engine, 0.1);
    TEST_CHECK(engine.playing(side));
    engine.resetMatch();
#endif
}

// The same simulation with and without a tool previewing beside it: sound only looks at the world (rays)
TEST_CASE(audio, audio_preview_simulation) {
    PreviewGame g;
    const auto run = [&](bool previewing) {
        physics::PhysicsWorld world;
        world.init(256, 1);
        physics::BodyDesc ground;
        ground.motion = physics::Motion::Static;
        ground.position = {0.0f, -0.5f, 0.0f};
        world.createBox({20.0f, 0.5f, 20.0f}, ground);
        Pcg32 rng(7);
        for (int i = 0; i < 20; ++i) {
            physics::BodyDesc d;
            d.position = {rng.range(-3.0f, 3.0f), rng.range(1.0f, 10.0f), rng.range(-3.0f, 3.0f)};
            world.createBox({0.3f, 0.3f, 0.3f}, d);
        }
        std::vector<u64> hashes;
        u32 rays = 0;
        for (int tick = 0; tick < 120; ++tick) {
            world.step(1.0f / 60.0f);
            Hasher h;
            world.hashState(h);
            hashes.push_back(h.value);
            if (!previewing) continue;
            if (tick % 10 == 0) TEST_CHECK(g.send("one", std::string(kPreviewText) + "volume 0." + std::to_string(1 + tick / 20) + "\n") == 200);
            if (tick % 10 == 5) g.engine.play("fresh", {0.0f, 1.0f, 8.0f});
            g.engine.setOcclusionWorld(&world);
            g.engine.update(1.0 / 60.0);
            rays += g.engine.spatialStats().rays;
        }
        g.engine.setOcclusionWorld(nullptr);
        TEST_CHECK(!previewing || rays > 0);
        return hashes;
    };
    const std::vector<u64> plain = run(false);
    TEST_CHECK(plain.front() != plain.back() && run(true) == plain);
}
#endif

} // namespace
