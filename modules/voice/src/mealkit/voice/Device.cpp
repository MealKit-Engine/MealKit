// Vendored copy of module-voice v0.6.1; change it in that repo (tools\module.ps1 update), not here.
#include "mealkit/voice/Device.h"

#include "mealkit/audio/Audio.h"
#include "mealkit/core/Log.h"

namespace mealkit::voice {

struct Device::Impl {
    audio::Engine* audio = nullptr;
    u32 stream = 0;
    bool micOpen = false;
    std::unique_ptr<Pump> pump;
};

Device::Device() : m(new Impl()) {}
Device::~Device() { stop(); }

bool Device::start(audio::Engine& audio, Channel& channel, const std::string& inputDevice) {
    stop();
    m->micOpen = audio.openCapture(inputDevice); // without a microphone the player can still listen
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
        [impl]() { return impl->audio->streamBuffered(impl->stream); }});
    return true;
}

void Device::stop() {
    if (!m) return;
    m->pump.reset();
    if (m->audio) m->audio->closeCapture();
    if (m->audio && m->stream) m->audio->closeStream(m->stream);
    m->audio = nullptr;
    m->stream = 0;
}

bool Device::running() const { return m->pump != nullptr; }
bool Device::micOpen() const { return m->pump != nullptr && m->micOpen; }
void Device::update(bool talkHeld) {
    if (m->pump) m->pump->update(talkHeld);
}
std::vector<std::string> Device::inputDevices() { return audio::Engine::captureDevices(); }

}  // namespace mealkit::voice
