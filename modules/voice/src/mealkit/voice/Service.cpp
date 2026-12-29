// Vendored copy of module-voice v0.8.6; change it in that repo (tools\module.ps1 update), not here.
#include "mealkit/voice/Service.h"

#include "mealkit/net/Lockstep.h"

#include <cstdio>

namespace mealkit::voice {

Service::Service() = default;
Service::~Service() = default;

void Service::update(net::LockstepSession& session, audio::Engine* audio, const settings::VoiceSettings& settings, bool talkHeld,
                     const std::string& userFolder, bool teamHeld) {
    m_clock += 1.0 / 60.0; // only spaces out retries of a microphone that would not open
    if (m_userFolder != userFolder) {
        m_userFolder = userFolder;
        m_blocked.load(userFolder.empty() ? std::string() : userFolder + "/" + kBlockListFile);
    }
    if (m_bound != &session) { // a new session (host, join, leave): connect the channel to it
        m_bound = &session;
        m_channel.setSend([&session](const u8* packet, u32 size) { return session.sendVoice(packet, size); });
        session.setVoiceHandler([this](const u8* packet, u32 size) { m_channel.receive(packet, size, m_clock); });
    }

    const bool wanted = settings.mode != settings::VoiceModeSetting::Off;
    m_channel.setMode(static_cast<TalkMode>(settings.mode));
    m_channel.setMicVolume(settings.micVolume);
    if (m_mode != settings.mode || m_openedDevice != settings.inputDevice) { // the player changed the choice: reopen
        m_device.stop();
        m_mode = settings.mode;
        m_openedDevice = settings.inputDevice;
        m_nextOpenTry = 0.0;
    }
    if (wanted && audio && !m_device.running() && m_clock >= m_nextOpenTry) {
        if (!m_device.start(*audio, m_channel, settings.inputDevice)) m_nextOpenTry = m_clock + 5.0; // no microphone: try again later
    }
    if (!wanted) m_device.stop();
    // Speakers still run with voice off, so everyone else can be heard only if the player chose to talk too: nothing opens without a choice
    if (m_device.running()) m_device.update(talkHeld, teamHeld);

    // People the player blocked, by name (the lobby list in player index order)
    const auto& members = session.lobbyMembers();
    for (const auto& member : members) m_channel.muteSlot(member.player, m_blocked.blocked(member.name) || (member.player < 32 && (m_blockedPlayers & (1u << member.player)) != 0));
}

std::string Service::debugText() const {
    static const char* const kModes[] = {"off", "push to talk", "voice activation"};
    char line[256];
    std::string out;
    std::snprintf(line, sizeof(line), "mode %s | microphone %s | speakers %s\n", kModes[static_cast<u32>(m_mode) % 3],
                  m_device.micOpen() ? "open" : "closed", m_device.running() ? "open" : "closed");
    out += line;
    std::snprintf(line, sizeof(line), "input level %.3f%s | sent %u packets, %u bytes\n", m_channel.encoder().level(),
                  m_channel.localSpeaking() ? " (speaking)" : "", m_channel.packetsSent(), m_channel.bytesSent());
    out += line;
    if (m_bound) {
        std::snprintf(line, sizeof(line), "session voice bytes: %llu sent, %llu received%s\n",
                      static_cast<unsigned long long>(m_bound->voiceBytesSent()), static_cast<unsigned long long>(m_bound->voiceBytesReceived()),
                      m_bound->voiceMuted(0) && !m_bound->isHost() ? " | MUTED BY HOST" : "");
        out += line;
    }
    for (u32 slot = 0; slot < Channel::kMaxSlots; ++slot) {
        const JitterStats* st = m_channel.stats(slot);
        if (!st) continue;
        std::snprintf(line, sizeof(line), "talker %u%s: %u received, %u late, %u from FEC, %u concealed, buffer %u/%u frames\n", slot,
                      m_channel.talking(slot) ? " (talking)" : "", st->received, st->late, st->recovered, st->concealed, st->buffered, st->target);
        out += line;
    }
    return out;
}

void Service::block(const std::string& name, const std::string& userFolder) {
    m_blocked.block(name);
    if (!userFolder.empty()) m_blocked.save(userFolder + "/" + kBlockListFile);
}

void Service::unblock(const std::string& name, const std::string& userFolder) {
    m_blocked.unblock(name);
    if (!userFolder.empty()) m_blocked.save(userFolder + "/" + kBlockListFile);
}

}  // namespace mealkit::voice
