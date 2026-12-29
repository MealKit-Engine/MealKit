// Vendored copy of module-voice v0.8.6; change it in that repo (tools\module.ps1 update), not here.
#pragma once

// What a game holds for voice chat: one object, updated once per frame, that joins the session, the settings, the microphone and the audio
// engine. Voice stays off (no microphone, no packets) until settings.voice.mode is turned on.
//
//   voice::Service m_voice;                                  // in the game's session class
//   m_voice.update(ctx.match.network(), &ctx.audio, ctx.settings.values().voice, ctx.actions.down("voice_talk"), ctx.userFolder);
//   m_voice.speaking(playerIndex)                           // for a speaking icon next to a name
#include "mealkit/core/Types.h"
#include "mealkit/settings/Settings.h"
#include "mealkit/voice/Device.h"
#include "mealkit/voice/Voice.h"

#include <string>

namespace mealkit::net {
class LockstepSession;
}

namespace mealkit::voice {

inline constexpr const char* kBlockListFile = "voice_blocked.txt"; // in the user folder

class Service {
public:
    Service();
    ~Service();
    Service(const Service&) = delete;
    Service& operator=(const Service&) = delete;

    // Once per frame. audio may be null (no sound device: nothing is captured). userFolder holds the block list ("" = none)
    // teamHeld = the team talk action: the same microphone, sent on the team channel (the host forwards it to the sender's group only)
    void update(net::LockstepSession& session, audio::Engine* audio, const settings::VoiceSettings& settings, bool talkHeld,
                const std::string& userFolder, bool teamHeld = false);
    // Proximity voice: talkers are heard from where they stand. Give each speaker's world position every frame (setSpeakerPosition); the
    // listener is the audio engine's. maxDistance = silent beyond it
    void setProximity(bool on, float maxDistance = 25.0f) { m_device.setProximity(on, maxDistance); }
    void setSpeakerPosition(u32 player, Vec3 position) { m_device.setSpeakerPosition(player, position); }
    bool teamTalk(u32 player) const { return m_channel.teamTalk(player); }  // that player is speaking on the team channel
    bool speaking(u32 player) const { return m_channel.talking(player); }   // someone else is talking: play their icon
    bool localSpeaking() const { return m_channel.localSpeaking(); }
    bool micOpen() const { return m_device.micOpen(); }
    bool listening() const { return m_device.running(); }
    Channel& channel() { return m_channel; }
    const Channel& channel() const { return m_channel; }
    // Per-player controls (the player list UI): the name is what the block list stores
    void setPlayerVolume(u32 player, float volume) { m_channel.setSlotVolume(player, volume); }
    void block(const std::string& name, const std::string& userFolder);
    void unblock(const std::string& name, const std::string& userFolder);
    const BlockList& blockList() const { return m_blocked; }
    // Players not to hear besides those (bit = player index), every frame: game::Moderation::blockedMask, which knows people by more than a name
    void setBlockedPlayers(u32 mask) { m_blockedPlayers = mask; }
    // Several lines for a debug window: mode, microphone, level, packets and bytes, and per talker the jitter buffer numbers (loss, late, FEC)
    std::string debugText() const;

private:
    Channel m_channel;
    Device m_device;
    BlockList m_blocked;
    u32 m_blockedPlayers = 0;
    net::LockstepSession* m_bound = nullptr;
    settings::VoiceModeSetting m_mode = settings::VoiceModeSetting::Off;
    std::string m_openedDevice;
    std::string m_userFolder;
    f64 m_nextOpenTry = 0.0;
    f64 m_clock = 0.0;
};

}  // namespace mealkit::voice
