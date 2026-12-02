// Vendored copy of module-voice v0.4.0; change it in that repo (tools\module.ps1 update), not here.
#include "mealkit/voice/Device.h"

#include "mealkit/audio/Audio.h"
#include "mealkit/core/Log.h"

#include <mkaudio/Capture.h>

namespace mealkit::voice {

struct Device::Impl {
    mkaudio::Capture capture;
    audio::Engine* audio = nullptr;
    u32 stream = 0;
    std::unique_ptr<Pump> pump;
};

Device::Device() : m(new Impl()) {}
Device::~Device() { stop(); }

bool Device::start(audio::Engine& audio, Channel& channel, const std::string& inputDevice) {
    stop();
    mkaudio::CaptureDesc desc;
    desc.device = inputDevice;
    desc.log = [](mkaudio::LogLevel, const std::string& text) { MEALKIT_WARN("Voice: %s", text.c_str()); };
    if (!m->capture.open(desc)) return false;
    m->stream = audio.openStream("voice", kSampleRate);
    if (m->stream == 0) {
        m->capture.close();
        MEALKIT_WARN("Voice: cannot open the voice output");
        return false;
    }
    m->audio = &audio;
    Impl* impl = m.get();
    m->pump = std::make_unique<Pump>(channel, Pump::Io{
        [impl](float* out, u32 n) { return impl->capture.read(out, n); },
        [impl](const float* mono, u32 n) { impl->audio->pushStream(impl->stream, mono, n); },
        [impl]() { return impl->audio->streamBuffered(impl->stream); }});
    return true;
}

void Device::stop() {
    if (!m) return;
    m->pump.reset();
    m->capture.close();
    if (m->audio && m->stream) m->audio->closeStream(m->stream);
    m->audio = nullptr;
    m->stream = 0;
}

bool Device::running() const { return m->pump != nullptr; }
void Device::update(bool talkHeld) {
    if (m->pump) m->pump->update(talkHeld);
}
std::vector<std::string> Device::inputDevices() { return mkaudio::Capture::devices(); }

}  // namespace mealkit::voice
