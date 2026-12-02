// Vendored copy of module-voice v0.8.1; change it in that repo (tools\module.ps1 update), not here.
#include "mealkit/voice/Device.h"

#include "mealkit/audio/Audio.h"
#include "mealkit/core/Log.h"

namespace mealkit::voice {

struct Device::Impl {
    audio::Engine* audio = nullptr;
    u32 stream = 0;
    bool micOpen = false;
    u32 micWait = 0; // updates until the next try while the Android permission prompt is open
    bool proximity = false;
    float maxDistance = 25.0f;
    u32 slotStream[Channel::kMaxSlots] = {};
    Vec3 slotPosition[Channel::kMaxSlots];
    bool slotPlaced[Channel::kMaxSlots] = {};
    std::string inputDevice;
    std::unique_ptr<Pump> pump;
};

Device::Device() : m(new Impl()) {}
Device::~Device() { stop(); }

bool Device::start(audio::Engine& audio, Channel& channel, const std::string& inputDevice) {
    stop();
    m->inputDevice = inputDevice;
    m->micOpen = audio.openCapture(inputDevice); // without a microphone the player can still listen
    m->micWait = 60;
    m->stream = audio.openStream("voice", kSampleRate);
    if (m->stream == 0) {
        audio.closeCapture();
        MEALKIT_WARN("Voice: cannot open the voice output");
        return false;
    }
    m->audio = &audio;
    Impl* impl = m.get();
    m->pump = std::make_unique<Pump>(channel, Pump::Io{
        [impl](float* out, u32 n) { return impl->micOpen ? impl->audio->readCapture(out, n) : 0u; },
        [impl](const float* mono, u32 n) { impl->audio->pushStream(impl->stream, mono, n); },
        [impl]() { return impl->audio->streamBuffered(impl->stream); },
        [impl](u32 slot, const float* mono, u32 n) { // a talker's own spatial stream, opened when they first speak
            if (slot >= Channel::kMaxSlots) return;
            if (impl->slotStream[slot] == 0) impl->slotStream[slot] = impl->audio->openStream("voice", kSampleRate, true);
            if (impl->slotStream[slot] != 0) impl->audio->pushStream(impl->slotStream[slot], mono, n);
        },
        [impl](u32 slot) { return slot < Channel::kMaxSlots && impl->slotStream[slot] ? impl->audio->streamBuffered(impl->slotStream[slot]) : 0u; }});
    return true;
}

void Device::stop() {
    if (!m) return;
    m->pump.reset();
    if (m->audio) m->audio->closeCapture();
    if (m->audio && m->stream) m->audio->closeStream(m->stream);
    for (u32& id : m->slotStream) {
        if (m->audio && id) m->audio->closeStream(id);
        id = 0;
    }
    m->audio = nullptr;
    m->stream = 0;
}

bool Device::running() const { return m->pump != nullptr; }
bool Device::micOpen() const { return m->pump != nullptr && m->micOpen; }
void Device::setProximity(bool on, float maxDistance) {
    m->proximity = on;
    m->maxDistance = maxDistance;
}
void Device::setSpeakerPosition(u32 slot, Vec3 position) {
    if (slot >= Channel::kMaxSlots) return;
    m->slotPosition[slot] = position;
    m->slotPlaced[slot] = true;
}
void Device::update(bool talkHeld, bool teamHeld) {
    if (!m->pump) return;
    if (!m->micOpen && m->audio->microphonePending() && m->micWait-- == 0) { // the person has the permission prompt open
        m->micOpen = m->audio->openCapture(m->inputDevice);
        m->micWait = 60;
    }
    m->pump->setPerTalker(m->proximity);
    m->pump->update(talkHeld, teamHeld);
    if (m->proximity)
        for (u32 slot = 0; slot < Channel::kMaxSlots; ++slot)
            if (m->slotStream[slot] && m->slotPlaced[slot]) m->audio->setStreamPosition(m->slotStream[slot], m->slotPosition[slot], 1.0f, m->maxDistance);
}
std::vector<std::string> Device::inputDevices() { return audio::Engine::captureDevices(); }

}  // namespace mealkit::voice
