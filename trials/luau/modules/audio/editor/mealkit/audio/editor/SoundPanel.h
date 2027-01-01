// Vendored copy of module-audio 0.1.21; change it in that repo (tools\module.ps1 update), not here.
#pragma once

#include "mealkit/editor/Panel.h"
#include "mealkit/audio/Audio.h"

#include <map>
#include <string>
#include <vector>

// Editor [Sound] panel: sound event preview with parameter sliders, real/virtual voice list, dialogue lines, banks, culled sounds and reasons, bus levels and volumes.
// The events themselves are edited in assets/sounds.events by the authoring tool MkAudio ([Tools] menu) (saving makes audio reread them, so they're heard immediately even during play).
namespace mealkit::editor {

class SoundPanel : public SoundApi {
public:
    void drawPreview(audio::Engine& audio) override; // [Data] page: try sound events
    void drawMonitor(audio::Engine& audio) override; // [Debug] page: buses, voices, dialogue lines, banks, culled plays

private:
    void drawInside(audio::Engine& audio, audio::Handle handle); // what plays and moves in one sound
    void drawParams(audio::Engine& audio, const audio::EventDef& def); // a row per parameter the game can give the event

    std::string m_event;
    std::map<std::string, f32> m_params; // given by hand, of m_paramsFor
    std::string m_paramsFor;
    audio::Handle m_preview;
    std::string m_previewOf; // the event m_preview plays (another may be selected by now)
    std::vector<audio::ValueInfo> m_values;
    std::vector<audio::PartInfo> m_parts;
    std::vector<audio::VoiceInfo> m_voices;
    std::vector<audio::BusInfo> m_buses;
    std::vector<audio::LineInfo> m_lines;
    std::vector<audio::BankInfo> m_banks;
};

} // namespace mealkit::editor
