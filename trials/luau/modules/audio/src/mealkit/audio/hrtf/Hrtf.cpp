// Vendored copy of module-audio 0.1.21; change it in that repo (tools\module.ps1 update), not here.
#include "mealkit/audio/Hrtf.h"

#include <mkaudio/SteamSpatializer.h>

#include "mealkit/core/Log.h"
#include "mealkit/jobs/Jobs.h"
#include "mealkit/platform/Paths.h"

#include <atomic>
#include <utility>
#include <vector>

// Reading the table takes a few hundred ms (it is resampled to the device's rate), so it runs as a job. The engine asks state() every frame and uses
// create() only once it is Ready.
namespace mealkit::audio {
namespace {

class Hrtf final : public HeadphoneSpatializer {
public:
    explicit Hrtf(std::string file) : m_file(std::move(file)) {}
    ~Hrtf() override { finish(); }

    const char* name() const override { return "HRTF"; }

    // The device opened, maybe again. The same rate and block keep the table
    bool open(uint32_t rate, uint32_t block, uint32_t channels, std::string&) override {
        if (rate == m_rate && block == m_block && channels == m_channels) return true;
        finish();
        m_rate = rate;
        m_block = block;
        m_channels = channels;
        m_steam = nullptr;
        m_state = State::Unloaded;
        return true;
    }

    std::unique_ptr<mkaudio::SpatialEffect> create() override { return m_state == State::Ready ? m_steam->create() : nullptr; }

    State state() const override { return m_state; }

    void load() override {
        if (m_state != State::Unloaded || m_rate == 0) return;
        m_state = State::Loading;
        finish();
        m_path = findAssetFile(m_file); // main thread only
        jobs::acquire(); // the pool outlives the job
        m_pool = true;
        m_task = jobs::run([this] { m_state = read() ? State::Ready : State::Failed; });
    }

private:
    bool read() {
        std::string bytes, error;
        if (m_path.empty() || !readTextFile(m_path, bytes)) {
            MEALKIT_WARN("Audio: %s can't be read - no directions for headphones", m_file.c_str());
            return false;
        }
        m_steam = mkaudio::steamSpatializer(std::vector<uint8_t>(bytes.begin(), bytes.end()));
        if (m_steam && m_steam->open(m_rate, m_block, m_channels, error)) return true;
        MEALKIT_WARN("Audio: %s: %s - no directions for headphones", m_file.c_str(), error.c_str());
        m_steam = nullptr;
        return false;
    }

    void finish() {
        m_task.wait();
        m_task = {};
        if (std::exchange(m_pool, false)) jobs::release();
    }

    std::string m_file, m_path; // relative to assets, and where it is
    u32 m_rate = 0, m_block = 0, m_channels = 0;
    std::shared_ptr<mkaudio::Spatializer> m_steam; // written by the job, read after Ready
    std::atomic<State> m_state{State::Unloaded};
    jobs::Task m_task;
    bool m_pool = false;
};

} // namespace

void useHrtf(Engine& audio, const std::string& sofaFile) {
    if (!audio.hasSpatializer()) audio.setSpatializer(std::make_shared<Hrtf>(sofaFile));
}

} // namespace mealkit::audio
