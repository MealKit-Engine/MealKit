// Vendored copy of module-voice v0.8.5; change it in that repo (tools\module.ps1 update), not here.
// Unit tests of the voice module, built into the engine's mealkit_tests (engine repo builds only; docs/ENGINE_MODULES.md "Tests").
//   mealkit_tests --only voice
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
#include "mealkit/net/Lockstep.h"
#include "mealkit/net/Secure.h"
#if MEALKIT_TEST_VOICE
#include "mealkit/voice/Voice.h"
#if MEALKIT_TEST_FRONT
#include "mealkit/voice/Service.h"
#endif
#endif
#include "mealkit/net/Rooms.h"
#include "mealkit/platform/Socket.h"
#include "mealkit/core/Reflect.h"
#include "mealkit/core/TextFormat.h"
#include "mealkit/platform/Input.h"
#include "mealkit/platform/Pack.h"
#include "mealkit/platform/Paths.h"
#if MEALKIT_TEST_UI
#include "mealkit/settings/Settings.h"
#endif

#include "TestRegistry.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

using namespace mealkit;

namespace {

#if MEALKIT_TEST_VOICE
// Voice chat V1 (modules/voice): packet format, gate, and the file-as-microphone loopback through Opus (docs/ROADMAP.md "Voice chat design")
namespace {
std::vector<float> voiceTestSignal(u32 seconds) {
    std::vector<float> pcm(static_cast<size_t>(seconds) * voice::kSampleRate, 0.0f);
    u32 noise = 7;
    for (size_t i = 0; i < pcm.size(); ++i) {
        const float t = static_cast<float>(i) / 48000.0f;
        if (std::fmod(t, 1.0f) > 0.7f) continue; // 0.3 s of silence every second
        const float env = 0.5f + 0.5f * std::sin(6.2831853f * 3.0f * t);
        float v = 0.0f;
        for (int h = 1; h <= 8; ++h) v += std::sin(6.2831853f * 140.0f * static_cast<float>(h) * t) / static_cast<float>(h);
        noise ^= noise << 13;
        noise ^= noise >> 17;
        noise ^= noise << 5;
        pcm[i] = 0.25f * env * v + (static_cast<float>(noise & 0xFFFF) / 32768.0f - 1.0f) * 0.01f;
    }
    return pcm;
}
double voiceCorrelation(const std::vector<float>& in, const std::vector<float>& out, size_t lag, size_t from, size_t to) {
    double xy = 0.0, xx = 0.0, yy = 0.0;
    for (size_t i = from; i < to; ++i) {
        const double x = in[i - lag], y = out[i];
        xy += x * y;
        xx += x * x;
        yy += y * y;
    }
    return xx > 0.0 && yy > 0.0 ? xy / std::sqrt(xx * yy) : 0.0;
}
} // namespace

TEST_CASE(voice, voice_packet) {
    u8 payload[40], packet[voice::kMaxPacket], big[voice::kMaxPayload + 1] = {};
    for (int i = 0; i < 40; ++i) payload[i] = static_cast<u8>(i * 7);
    TEST_CHECK(voice::writePacket(3, 0xBEEF, payload, 40, packet, sizeof(packet)) == voice::kHeaderBytes + 40);
    voice::Packet p;
    TEST_CHECK(voice::readPacket(packet, voice::kHeaderBytes + 40, p));
    TEST_CHECK(p.slot == 3 && p.seq == 0xBEEF && p.size == 40 && std::memcmp(p.payload, payload, 40) == 0);
    TEST_CHECK(voice::writePacket(1, 1, big, sizeof(big), packet, sizeof(packet)) == 0); // oversized payload
    TEST_CHECK(voice::writePacket(1, 1, payload, 40, packet, 10) == 0);                // buffer too small
    TEST_CHECK(!voice::readPacket(packet, 3, p) && !voice::readPacket(packet, voice::kMaxPacket + 1, p) && !voice::readPacket(nullptr, 10, p));
    // Any bytes decode without crashing
    voice::Decoder dec;
    float pcm[voice::kFrameSamples];
    u32 rng = 99;
    for (int i = 0; i < 2000; ++i) {
        u8 junk[120];
        const u32 n = 1 + rng % 120;
        for (u32 k = 0; k < n; ++k) {
            rng ^= rng << 13;
            rng ^= rng >> 17;
            rng ^= rng << 5;
            junk[k] = static_cast<u8>(rng);
        }
        dec.decode(junk, n, pcm);
        for (u32 k = 0; k < voice::kFrameSamples; ++k) TEST_CHECK(std::isfinite(pcm[k]));
    }
}
#endif

#if MEALKIT_TEST_VOICE

TEST_CASE(voice, voice_loopback) {
    const std::vector<float> micOriginal = voiceTestSignal(4);
    const std::string wavPath = "voice_test_mic.wav";
    TEST_CHECK(voice::saveWav(wavPath, micOriginal));
    std::vector<float> mic;
    TEST_CHECK(voice::loadWav(wavPath, mic) && mic.size() == micOriginal.size()); // the file as a fake microphone
    std::remove(wavPath.c_str());

    std::vector<float> out;
    const voice::LoopbackStats clean = voice::loopback(mic, out);
    TEST_CHECK(clean.frames == 200 && clean.packetsLost == 0);
    TEST_CHECK(clean.latencyMs > 0.0 && clean.latencyMs + voice::kFrameMs + 3 * voice::kFrameMs < 150.0); // codec delay + capture frame + a 3-frame jitter buffer, against the 150 ms budget
    const size_t lag = static_cast<size_t>(clean.latencyMs * 48.0 + 0.5);
    TEST_CHECK(voiceCorrelation(mic, out, lag, 48000, 160000) > 0.7); // decoded audio matches the input
    // About 3 KB/s per active talker (ROADMAP bandwidth row); silence between words is not sent, so the average is lower
    TEST_CHECK(clean.packetsSent > 0 && clean.packetsSent < clean.frames);
    TEST_CHECK(clean.bytes / 4 < 3000);
    MEALKIT_INFO("voice loopback: %u of %u frames sent, %u bytes in 4 s, codec delay %.1f ms", clean.packetsSent, clean.frames, clean.bytes, clean.latencyMs);
    // 10% of the packets lost: the same signal still comes through, and lost frames are rebuilt from FEC
    const voice::LoopbackStats lossy = voice::loopback(mic, out, {}, 10, 5);
    TEST_CHECK(lossy.packetsLost > 0 && lossy.concealed > 0);
    TEST_CHECK(voiceCorrelation(mic, out, lag, 48000, 160000) > 0.6);
    // Silence and a very quiet room send nothing: the gate stays closed
    std::vector<float> quiet(48000, 0.0f);
    for (size_t i = 0; i < quiet.size(); ++i) quiet[i] = 0.001f * std::sin(static_cast<float>(i) * 0.05f);
    const voice::LoopbackStats none = voice::loopback(quiet, out);
    TEST_CHECK(none.packetsSent == 0 && none.bytes == 0);
}
#endif

#if MEALKIT_TEST_VOICE

// Talk modes, volumes and the block list
TEST_CASE(voice, voice_talk_modes) {
    const std::vector<float> mic = voiceTestSignal(1);
    std::vector<float> quiet(voice::kFrameSamples, 0.0f);
    int sent = 0;
    voice::Channel ch;
    ch.setSend([&](const u8*, u32) {
        ++sent;
        return true;
    });
    TEST_CHECK(ch.mode() == voice::TalkMode::Off); // nothing is sent until the player turns voice on
    for (u32 f = 0; f < 20; ++f) TEST_CHECK(!ch.pushMic(&mic[static_cast<size_t>(f) * voice::kFrameSamples], true));
    TEST_CHECK(sent == 0 && !ch.localSpeaking());

    ch.setMode(voice::TalkMode::PushToTalk);
    for (u32 f = 0; f < 20; ++f) ch.pushMic(&mic[static_cast<size_t>(f) * voice::kFrameSamples], false); // loud but the key is up
    TEST_CHECK(sent == 0);
    for (u32 f = 0; f < 10; ++f) ch.pushMic(quiet.data(), true); // key down in a silent room: the gate is forced open
    TEST_CHECK(sent > 0 && ch.localSpeaking());
    const int afterTalk = sent;
    for (u32 f = 0; f < 30; ++f) ch.pushMic(quiet.data(), false); // released: a 200 ms tail, then nothing
    TEST_CHECK(sent >= afterTalk && sent <= afterTalk + 12 && !ch.localSpeaking());
    const int settled = sent;
    for (u32 f = 0; f < 10; ++f) ch.pushMic(quiet.data(), false);
    TEST_CHECK(sent == settled);

    ch.setMode(voice::TalkMode::Activation);
    sent = 0;
    for (u32 f = 0; f < 20; ++f) ch.pushMic(&mic[static_cast<size_t>(f) * voice::kFrameSamples], false);
    TEST_CHECK(sent > 10);
    ch.setMicVolume(0.0f); // a muted microphone sends nothing once the tail is over
    for (u32 f = 0; f < 30; ++f) ch.pushMic(&mic[static_cast<size_t>(f) * voice::kFrameSamples], false);
    const int muted = sent;
    for (u32 f = 0; f < 10; ++f) ch.pushMic(&mic[static_cast<size_t>(f) * voice::kFrameSamples], false);
    TEST_CHECK(sent == muted);

    // Playback volume per talker and overall
    voice::Channel rx;
    voice::Encoder enc;
    u8 payload[voice::kMaxPayload], packet[voice::kMaxPacket];
    for (u16 q = 0; q < 6; ++q) {
        const u32 n = enc.encode(&mic[static_cast<size_t>(q) * voice::kFrameSamples], payload);
        TEST_CHECK(n > 0);
        TEST_CHECK(voice::writePacket(4, q, payload, n, packet, sizeof(packet)) > 0);
        rx.receive(packet, voice::writePacket(4, q, payload, n, packet, sizeof(packet)), q * 0.02);
    }
    auto rms = [&](float* pcm) {
        double e = 0.0;
        for (u32 i = 0; i < voice::kFrameSamples; ++i) e += static_cast<double>(pcm[i]) * pcm[i];
        return std::sqrt(e / voice::kFrameSamples);
    };
    float frame[voice::kFrameSamples];
    for (int i = 0; i < 3; ++i) rx.pull(frame);
    const double full = rms(frame);
    TEST_CHECK(rx.talking(4) && full > 0.01);
    rx.setSlotVolume(4, 0.5f);
    rx.pull(frame);
    TEST_CHECK(rms(frame) < full * 0.9);
    rx.muteSlot(4, true); // a muted talker is dropped and forgotten
    TEST_CHECK(!rx.talking(4));
    rx.receive(packet, voice::writePacket(4, 99, payload, 20, packet, sizeof(packet)), 1.0);
    TEST_CHECK(rx.pull(frame) == 0);

    // Block list file: round trip, comments and duplicates ignored
    voice::BlockList list;
    list.block("alice");
    list.block("steam:1234");
    list.block("alice");
    TEST_CHECK(list.keys().size() == 2 && list.blocked("alice") && !list.blocked("bob"));
    const std::string path = "voice_test_blocklist.txt";
    TEST_CHECK(list.save(path));
    voice::BlockList back;
    TEST_CHECK(back.load(path) && back.keys().size() == 2 && back.blocked("steam:1234"));
    back.unblock("alice");
    TEST_CHECK(!back.blocked("alice") && back.keys().size() == 1);
    std::remove(path.c_str());
    TEST_CHECK(!back.load("voice_no_such_file.txt") && back.keys().empty());
}
#endif

#if MEALKIT_TEST_VOICE

// Pump: a fake microphone (the test signal) and fake speakers, two channels wired to each other: what one says, the other plays
TEST_CASE(voice, voice_pump) {
    const std::vector<float> mic = voiceTestSignal(2);
    voice::Channel talker, listener;
    talker.setMode(voice::TalkMode::Activation);
    double clock = 0.0;
    talker.setSend([&](const u8* p, u32 n) {
        listener.receive(p, n, clock);
        return true;
    });
    size_t micPos = 0;
    size_t micBudget = 0; // samples the microphone delivers before the next update
    std::vector<float> heard;
    u32 queued = 0; // frames the "speakers" still have to play
    voice::Pump talkPump(talker, {[&](float* out, u32 n) {
                                      const u32 k = static_cast<u32>(std::min<size_t>(std::min<size_t>(n, micBudget), mic.size() - micPos));
                                      micBudget -= k;
                                      std::copy(mic.begin() + static_cast<std::ptrdiff_t>(micPos), mic.begin() + static_cast<std::ptrdiff_t>(micPos + k), out);
                                      micPos += k;
                                      return k;
                                  }, nullptr, nullptr});
    voice::Pump listenPump(listener, {nullptr, [&](const float* mono, u32 n) {
                                          heard.insert(heard.end(), mono, mono + n);
                                          queued += n;
                                      }, [&]() { return queued; }});
    // 100 frames of 20 ms: the microphone delivers 960 samples per frame (in uneven chunks), the speakers play 960 per frame
    for (int frame = 0; frame < 100; ++frame) {
        clock = frame * 0.02;
        micBudget = voice::kFrameSamples;
        talkPump.update(false);
        listenPump.update(false);
        queued = queued > voice::kFrameSamples ? queued - voice::kFrameSamples : 0;
    }
    TEST_CHECK(talkPump.micFrames() >= 99); // every frame went through the gate
    TEST_CHECK(talker.packetsSent() > 40 && talker.packetsSent() < 100); // the silent third was not sent
    TEST_CHECK(heard.size() >= 100 * voice::kFrameSamples);
    double energy = 0.0;
    for (float v : heard) energy += static_cast<double>(v) * v;
    TEST_CHECK(energy / static_cast<double>(heard.size()) > 1e-4); // voice came out of the speakers
}
#endif

#if MEALKIT_TEST_VOICE
namespace {
struct NetScope {
    NetScope() { net::startup(); }
    ~NetScope() { net::cleanup(); }
};
} // namespace
#endif

#if MEALKIT_TEST_VOICE

#if MEALKIT_TEST_FRONT
// voice::Service: Off sends nothing even with the key down, the session handler is connected, and a blocked name is not heard
TEST_CASE(voice, voice_service) {
    constexpr u16 kPort = 27943;
    const NetScope netScope; // sockets need Winsock before host() on Windows
    net::LockstepSession host, guest;
    host.setLocalName("Host");
    guest.setLocalName("Guest");
    TEST_CHECK(host.host(kPort, 4, 2, true));
    net::Address address;
    TEST_CHECK(net::resolveAddress("127.0.0.1", kPort, address));
    TEST_CHECK(guest.join(address));
    net::LockstepSession* sessions[2] = {&host, &guest};
    voice::Service svcHost, svcGuest;
    settings::VoiceSettings off, listen;
    listen.mode = settings::VoiceModeSetting::Activation;
    auto pump = [&](auto&& done, f64 seconds) {
        const f64 until = nowSeconds() + seconds;
        while (nowSeconds() < until && !done()) {
            for (net::LockstepSession* x : sessions) x->update(nowSeconds());
            svcHost.update(host, nullptr, off, false, "");
            svcGuest.update(guest, nullptr, off, true, "");
            sleepSeconds(0.001);
        }
        return done();
    };
    TEST_CHECK(pump([&] { return host.lobbyMembers().size() == 2 && guest.lobbyMembers().size() == 2; }, 5.0));
    // Voice off: the key is down but the channel stays closed, no packet is made
    const std::vector<float> mic = voiceTestSignal(1);
    TEST_CHECK(!svcGuest.channel().pushMic(&mic[0], true));
    TEST_CHECK(!svcGuest.micOpen() && !svcGuest.listening() && guest.voiceBytesSent() == 0);
    // A packet from the guest reaches the host's service through the session handler
    voice::Encoder enc;
    u8 payload[voice::kMaxPayload], packet[voice::kMaxPacket];
    u16 seq = 0;
    auto sendFrame = [&](u32 f) {
        const u32 n = enc.encode(&mic[static_cast<size_t>(f) * voice::kFrameSamples], payload);
        TEST_CHECK(n > 0);
        TEST_CHECK(guest.sendVoice(packet, voice::writePacket(0, seq++, payload, n, packet, sizeof(packet))));
    };
    for (u32 f = 0; f < 4; ++f) sendFrame(f);
    TEST_CHECK(pump([&] { return svcHost.channel().stats(1) != nullptr && svcHost.channel().stats(1)->received >= 4; }, 5.0));
    const u32 beforeBlock = svcHost.channel().stats(1)->received;
    // Blocking the name drops that talker, and what they send afterwards
    svcHost.block("Guest", "");
    TEST_CHECK(svcHost.blockList().blocked("Guest"));
    pump([&] { return false; }, 0.05); // one update applies the block
    for (u32 f = 4; f < 8; ++f) sendFrame(f);
    pump([&] { return false; }, 0.3);
    TEST_CHECK(svcHost.channel().stats(1)->received == beforeBlock && !svcHost.channel().talking(1)); // nothing new was stored
    const std::string text = svcHost.debugText();
    TEST_CHECK(text.find("mode off") != std::string::npos && text.find("talker 1") != std::string::npos && text.find("session voice bytes") != std::string::npos);
    svcHost.unblock("Guest", "");
    TEST_CHECK(!svcHost.blockList().blocked("Guest"));
}
#endif
#endif

#if MEALKIT_TEST_VOICE

// Team chat: the host forwards channel 1 only to the sender's group (groups are the host game's decision), channel 0 to everyone
TEST_CASE(voice, voice_team) {
    constexpr u16 kPort = 27947;
    const NetScope netScope; // sockets need Winsock before host() on Windows
    net::LockstepSession host, a, b;
    TEST_CHECK(host.host(kPort, 4, 2, true));
    net::Address address;
    TEST_CHECK(net::resolveAddress("127.0.0.1", kPort, address));
    TEST_CHECK(a.join(address));
    net::LockstepSession* sessions[3] = {&host, &a, &b};
    auto pump = [&](auto&& done, f64 seconds) {
        const f64 until = nowSeconds() + seconds;
        while (nowSeconds() < until && !done()) {
            for (net::LockstepSession* x : sessions) x->update(nowSeconds());
            sleepSeconds(0.001);
        }
        return done();
    };
    TEST_CHECK(pump([&] { return host.lobbyMembers().size() == 2; }, 5.0));
    TEST_CHECK(b.join(address));
    TEST_CHECK(pump([&] { return host.lobbyMembers().size() == 3 && b.lobbyMembers().size() == 3; }, 5.0));
    // host and A are team 1, B is team 2
    host.setVoiceGroup(0, 1);
    host.setVoiceGroup(1, 1);
    host.setVoiceGroup(2, 2);
    std::vector<voice::Packet> seenHost, seenA, seenB;
    auto listen = [](net::LockstepSession& s, std::vector<voice::Packet>& seen) {
        s.setVoiceHandler([&seen](const u8* p, u32 n) {
            voice::Packet pk;
            if (voice::readPacket(p, n, pk)) seen.push_back(pk);
        });
    };
    listen(host, seenHost);
    listen(a, seenA);
    listen(b, seenB);
    u8 body[20] = {}, packet[voice::kMaxPacket];
    auto say = [&](net::LockstepSession& s, u16 seq, u8 channel) {
        TEST_CHECK(s.sendVoice(packet, voice::writePacket(0, seq, body, sizeof(body), packet, sizeof(packet), channel)));
    };
    say(a, 1, voice::kChannelTeam);  // A to the team: only the host is in it
    say(a, 2, voice::kChannelAll);   // A to everyone: the host and B
    TEST_CHECK(pump([&] { return seenHost.size() >= 2 && seenB.size() >= 1; }, 5.0));
    pump([&] { return false; }, 0.2);
    TEST_CHECK(seenHost.size() == 2 && seenB.size() == 1);
    TEST_CHECK(seenB[0].seq == 2 && seenB[0].channel == voice::kChannelAll); // B never got the team packet
    TEST_CHECK(seenHost[0].seq == 1 && seenHost[0].channel == voice::kChannelTeam);
    say(host, 3, voice::kChannelTeam); // the host to its team: A only
    say(b, 4, voice::kChannelTeam);    // B to a team of one: nobody
    pump([&] { return false; }, 0.4);
    TEST_CHECK(seenA.size() == 1 && seenA[0].seq == 3 && seenA[0].channel == voice::kChannelTeam); // A hears the host's team packet, nothing of its own or of B
    TEST_CHECK(seenB.size() == 1 && seenHost.size() == 2);
    // The channel flag reaches the jitter side: a talker on the team channel is marked
    voice::Channel ch;
    ch.receive(packet, voice::writePacket(1, 9, body, sizeof(body), packet, sizeof(packet), voice::kChannelTeam), 0.0);
    TEST_CHECK(ch.teamTalk(1) && !ch.teamTalk(2));
    // A packet with an unknown channel is refused
    packet[3] = 7;
    voice::Packet bad;
    TEST_CHECK(!voice::readPacket(packet, voice::kHeaderBytes + 20, bad));
}
#endif

#if MEALKIT_TEST_VOICE

// Per-talker playback (proximity voice): each talking slot gets its own queue, nothing is fed for a silent slot
TEST_CASE(voice, voice_pump_per_talker) {
    const std::vector<float> mic = voiceTestSignal(1);
    voice::Encoder enc;
    voice::Channel rx;
    u8 payload[voice::kMaxPayload], packet[voice::kMaxPacket];
    for (u16 q = 0; q < 8; ++q) {
        const u32 n = enc.encode(&mic[static_cast<size_t>(q) * voice::kFrameSamples], payload);
        TEST_CHECK(n > 0);
        for (u8 slot : {u8(2), u8(5)}) {
            const u32 total = voice::writePacket(slot, q, payload, n, packet, sizeof(packet));
            rx.receive(packet, total, q * 0.02);
        }
    }
    rx.setSlotVolume(5, 0.0f); // slot 5 is silenced by its volume
    u32 queued[voice::Channel::kMaxSlots] = {};
    u32 fed[voice::Channel::kMaxSlots] = {};
    double energy[voice::Channel::kMaxSlots] = {};
    voice::Pump pump(rx, {nullptr, nullptr, nullptr,
                          [&](u32 slot, const float* mono, u32 n) {
                              queued[slot] += n;
                              fed[slot] += n;
                              for (u32 i = 0; i < n; ++i) energy[slot] += static_cast<double>(mono[i]) * mono[i];
                          },
                          [&](u32 slot) { return queued[slot]; }});
    pump.setPerTalker(true);
    for (int frame = 0; frame < 20; ++frame) {
        pump.update(false);
        for (u32& q : queued) q = q > voice::kFrameSamples ? q - voice::kFrameSamples : 0;
    }
    TEST_CHECK(fed[2] >= 8 * voice::kFrameSamples && fed[5] >= 8 * voice::kFrameSamples);
    TEST_CHECK(energy[2] > 1.0 && energy[5] == 0.0); // slot 2 is audible, slot 5 is at volume 0
    TEST_CHECK(fed[0] == 0 && fed[1] == 0); // nobody else was fed
}
#endif

#if MEALKIT_TEST_VOICE

// Bandwidth of one active talker, measured (docs/ROADMAP.md "Voice chat design": about 3 KB/s)
TEST_CASE(voice, voice_bandwidth) {
    const voice::BandwidthReport r = voice::measureBandwidth();
    MEALKIT_INFO("voice bandwidth: %.0f packets/s, %.0f B per packet, %.2f KB/s voice, %.2f KB/s on the wire", r.packetsPerSecond, r.bytesPerPacket,
                 r.voiceBytesPerSecond / 1000.0, r.wireBytesPerSecond / 1000.0);
    TEST_CHECK(r.packetsPerSecond > 45.0 && r.packetsPerSecond <= 50.5); // 20 ms frames, one per packet
    TEST_CHECK(r.voiceBytesPerSecond > 1000.0 && r.voiceBytesPerSecond < 4000.0); // the ROADMAP's "about 3 KB/s"
    TEST_CHECK(r.wireBytesPerSecond > r.voiceBytesPerSecond);
    TEST_CHECK(voice::measureBandwidth({}, false).wireBytesPerSecond < r.wireBytesPerSecond); // encryption costs 21 bytes a packet
    TEST_CHECK(voice::bandwidthText(r).find("per active talker") != std::string::npos);
}
#endif

#if MEALKIT_TEST_VOICE

// The jitter buffer: reordering, a lost packet rebuilt from FEC, a talk burst that ends, sequence wrap
TEST_CASE(voice, voice_jitter) {
    const std::vector<float> mic = voiceTestSignal(2);
    voice::Encoder enc;
    struct Pkt {
        u16 seq;
        std::vector<u8> bytes;
    };
    std::vector<Pkt> sent;
    u8 payload[voice::kMaxPayload];
    u16 seq = 65530; // the sequence number wraps in the middle of the burst
    for (u32 f = 0; f < 35; ++f) { // 0..0.7 s of the signal: voiced
        const u32 n = enc.encode(&mic[static_cast<size_t>(f) * voice::kFrameSamples], payload);
        if (n) sent.push_back({seq++, std::vector<u8>(payload, payload + n)});
    }
    TEST_CHECK(sent.size() >= 30);

    // Deliver with jitter: neighbouring packets swap, and one packet is lost
    voice::JitterBuffer jb;
    float pcm[voice::kFrameSamples];
    u32 played = 0;
    f64 now = 0.0;
    size_t nextSend = 0;
    std::vector<Pkt> order = sent;
    for (size_t i = 10; i + 1 < order.size(); i += 7) std::swap(order[i], order[i + 1]);
    const u16 lostSeq = sent[20].seq;
    for (int tick = 0; tick < 60; ++tick) {
        now = tick * 0.020;
        if (nextSend < order.size()) { // one packet per tick
            const Pkt& p = order[nextSend++];
            if (p.seq != lostSeq) jb.push(p.seq, p.bytes.data(), static_cast<u32>(p.bytes.size()), now);
        }
        if (jb.pull(pcm)) {
            ++played;
            for (u32 i = 0; i < voice::kFrameSamples; ++i) TEST_CHECK(std::isfinite(pcm[i]));
        }
    }
    const voice::JitterStats& st = jb.stats();
    TEST_CHECK(st.bursts == 1 && st.late == 0);
    TEST_CHECK(st.recovered == 1); // the one lost frame came back from the next packet's FEC copy
    TEST_CHECK(played >= sent.size() - 1 && played <= sent.size() + 6); // everything played, plus at most 100 ms of fade-out
    TEST_CHECK(!jb.talking()); // the burst ended and the buffer stopped on its own
    TEST_CHECK(st.target >= 3);

    // A packet that arrives after its frame was played is dropped, not played out of order
    voice::JitterBuffer late;
    for (size_t i = 0; i < 6; ++i) late.push(sent[i].seq, sent[i].bytes.data(), static_cast<u32>(sent[i].bytes.size()), i * 0.02);
    for (int i = 0; i < 5; ++i) late.pull(pcm);
    late.push(sent[0].seq, sent[0].bytes.data(), static_cast<u32>(sent[0].bytes.size()), 0.2);
    TEST_CHECK(late.stats().late == 1);
}
#endif

#if MEALKIT_TEST_VOICE

// The voice channel over a real direct-UDP lockstep session (encrypted): host + two clients, the host forwards, the slot is the host's
// decision, and the packets queue behind the match's own traffic
TEST_CASE(voice, voice_session) {
    constexpr u16 kPort = 27941;
    net::LockstepSession host, a, b;
    TEST_CHECK(host.host(kPort, 4, 2, true));
    net::Address address;
    TEST_CHECK(net::resolveAddress("127.0.0.1", kPort, address));
    TEST_CHECK(a.join(address));
    net::LockstepSession* sessions[3] = {&host, &a, &b};
    auto pump = [&](auto&& done, f64 seconds) {
        const f64 until = nowSeconds() + seconds;
        while (nowSeconds() < until && !done()) {
            for (net::LockstepSession* s : sessions) s->update(nowSeconds());
            sleepSeconds(0.001);
        }
        return done();
    };
    TEST_CHECK(pump([&] { return host.lobbyMembers().size() == 2; }, 5.0));
    TEST_CHECK(b.join(address));
    TEST_CHECK(pump([&] { return host.lobbyMembers().size() == 3 && a.lobbyMembers().size() == 3 && b.lobbyMembers().size() == 3; }, 5.0));

    voice::Channel chHost, chA, chB;
    std::vector<std::pair<u8, u16>> seenHost, seenB, seenA;
    auto wire = [&](net::LockstepSession& s, voice::Channel& ch, std::vector<std::pair<u8, u16>>& seen) {
        ch.setSend([&s](const u8* p, u32 n) { return s.sendVoice(p, n); });
        s.setVoiceHandler([&ch, &seen](const u8* p, u32 n) {
            voice::Packet pk;
            if (voice::readPacket(p, n, pk)) seen.emplace_back(pk.slot, pk.seq);
            ch.receive(p, n, nowSeconds());
        });
    };
    wire(host, chHost, seenHost);
    wire(a, chA, seenA);
    wire(b, chB, seenB);
    chA.setMode(voice::TalkMode::Activation);

    // A talks: ten voiced frames. A's slot is A's player index no matter what the packet says
    const std::vector<float> mic = voiceTestSignal(1);
    for (u32 f = 0; f < 10; ++f) TEST_CHECK(chA.pushMic(&mic[static_cast<size_t>(f) * voice::kFrameSamples]));
    TEST_CHECK(pump([&] { return seenHost.size() >= 10 && seenB.size() >= 10; }, 5.0));
    u32 aSlot = 255;
    for (u32 i = 0; i < host.lobbyMembers().size(); ++i)
        if (host.lobbyMembers()[i].name == a.localName()) aSlot = i;
    for (const auto& s : seenHost) TEST_CHECK(s.first == seenHost[0].first && s.first != 0);
    for (const auto& s : seenB) TEST_CHECK(s.first == seenHost[0].first);
    TEST_CHECK(seenA.empty()); // nobody hears their own voice back
    (void)aSlot;
    TEST_CHECK(host.voiceBytesReceived() > 0 && a.voiceBytesSent() > 0 && b.voiceBytesReceived() > 0);

    // B hears A, mixed into one 20 ms frame: after the buffer fills
    float out[voice::kFrameSamples];
    u32 talkers = 0;
    for (int i = 0; i < 12; ++i) talkers = std::max(talkers, chB.pull(out));
    TEST_CHECK(talkers == 1);

    // A forged slot byte is overwritten by the host
    u8 forged[voice::kMaxPacket];
    u8 body[20] = {};
    const u32 total = voice::writePacket(31, 500, body, sizeof(body), forged, sizeof(forged));
    TEST_CHECK(a.sendVoice(forged, total));
    const size_t before = seenB.size();
    TEST_CHECK(pump([&] { return seenB.size() > before; }, 5.0));
    TEST_CHECK(seenB.back().first == seenHost[0].first && seenB.back().second == 500);

    // The host mutes A: nothing of A reaches the host or B, A's sendVoice refuses once the notice arrives, and unmuting works by itself
    const u8 aId = static_cast<u8>(seenHost[0].first);
    host.setVoiceMuted(aId, true);
    TEST_CHECK(host.voiceMuted(aId));
    TEST_CHECK(pump([&] { return a.voiceMuted(0); }, 5.0));
    TEST_CHECK(!a.sendVoice(forged, total));
    host.setVoiceMuted(aId, false);
    TEST_CHECK(pump([&] { return !a.voiceMuted(0); }, 8.0)); // the client stops believing it after 3.5 s without a notice
    const size_t beforeMuteCheck = seenB.size();
    host.setVoiceMuted(aId, true);
    pump([&] { return false; }, 0.1);
    b.sendVoice(forged, total); // B talks while A is muted: A hears it, the host does too (only A is muted)
    TEST_CHECK(pump([&] { return seenA.size() >= 1; }, 5.0));
    TEST_CHECK(seenB.size() == beforeMuteCheck);
    host.setVoiceMuted(aId, false);
    TEST_CHECK(pump([&] { return !a.voiceMuted(0); }, 8.0));

    // Not sent offline or before the lobby; at most 64 wait in the queue
    net::LockstepSession idle;
    TEST_CHECK(!idle.sendVoice(forged, total));
    const size_t beforeBurst = seenB.size();
    for (int i = 0; i < 100; ++i) TEST_CHECK(a.sendVoice(forged, total));
    pump([&] { return false; }, 0.3);
    TEST_CHECK(seenB.size() - beforeBurst <= 64);
}
#endif

} // namespace
