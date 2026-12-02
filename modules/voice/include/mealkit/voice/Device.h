// Vendored copy of module-voice v0.8.1; change it in that repo (tools\module.ps1 update), not here.
#pragma once

// The real microphone and speakers for a Channel: mkaudio::Capture in, the audio engine's "voice" bus out (music ducks under it through the
// bus settings). Needs the front end (audio); a headless game uses Pump with its own functions or none at all.
#include "mealkit/core/Math.h"
#include "mealkit/voice/Voice.h"

#include <memory>
#include <string>

namespace mealkit::audio {
class Engine;
}

namespace mealkit::voice {

class Device {
public:
    Device();
    ~Device();
    Device(const Device&) = delete;
    Device& operator=(const Device&) = delete;
    // Opens the microphone (inputDevice from inputDevices(); empty = the default one) and a stream on the voice bus.
    // Call it only when the player turned voice on. false if the voice output failed; a missing microphone only means listen-only (micOpen()). On Android the first start shows the microphone permission prompt and update() tries again once a second until they answer
    bool start(audio::Engine& audio, Channel& channel, const std::string& inputDevice = {});
    void stop();
    bool running() const;
    bool micOpen() const;
    // Proximity voice: every talker plays from their own place in the world (heard through the audio engine's listener, so call
    // audio.setListener every frame), quieter and panned with distance, silent beyond maxDistance. Off = one flat mix. Set before update
    void setProximity(bool on, float maxDistance = 25.0f);
    void setSpeakerPosition(u32 slot, Vec3 position);  // where the player in that slot stands (world position, like audio events)
    void update(bool talkHeld, bool teamHeld = false);  // once per frame
    static std::vector<std::string> inputDevices();

private:
    struct Impl;
    std::unique_ptr<Impl> m;
};

}  // namespace mealkit::voice
