// Vendored copy of module-voice v0.6.1; change it in that repo (tools\module.ps1 update), not here.
#pragma once

// The real microphone and speakers for a Channel: mkaudio::Capture in, the audio engine's "voice" bus out (music ducks under it through the
// bus settings). Needs the front end (audio); a headless game uses Pump with its own functions or none at all.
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
    // Call it only when the player turned voice on. false if the voice output failed; a missing microphone only means listen-only (micOpen())
    bool start(audio::Engine& audio, Channel& channel, const std::string& inputDevice = {});
    void stop();
    bool running() const;
    bool micOpen() const;
    void update(bool talkHeld);  // once per frame
    static std::vector<std::string> inputDevices();

private:
    struct Impl;
    std::unique_ptr<Impl> m;
};

}  // namespace mealkit::voice
