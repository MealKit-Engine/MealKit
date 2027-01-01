// Vendored copy of module-audio 0.1.21; change it in that repo (tools\module.ps1 update), not here.
#include "mealkit/audio/editor/SoundPanel.h"
#include "mealkit/editor/FieldEditor.h"

#include "mealkit/editor/Strings.h"

#include <mkaudio/Events.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>

#include <imgui.h>

namespace mealkit::editor {
namespace {

constexpr const char* kSoundsWindow = "Sounds###Sounds";

// audio::CullInfo::reason (English word from the engine) → display text
const char* reasonText(const char* r) {
    const std::string s = r;
    if (s == "cooldown") return tr("cooldown");
    if (s == "same frame") return tr("same frame");
    if (s == "max instances") return tr("max instances");
    if (s == "max instances (stolen)") return tr("max instances (stolen)");
    if (s == "voice limit") return tr("voice limit");
    if (s == "inaudible") return tr("inaudible");
    if (s == "missing event") return tr("missing event");
    if (s == "missing clip") return tr("missing clip");
    if (s == "chance") return tr("chance");
    if (s == "nothing picked") return tr("nothing picked");
    if (s == "missing music") return tr("missing music");
    if (s == "missing fill") return tr("missing fill");
    if (s == "line waited too long") return tr("line waited too long");
    if (s == "line interrupted") return tr("line interrupted");
    return r;
}

// Everything the game can tell this event: what it declares, and what it or a group only uses by name
std::vector<audio::ParamDef> paramsOf(const audio::EventDef& def) {
    std::vector<audio::ParamDef> out = def.params;
    const auto used = [&](const std::string& name, f32 min, f32 max) {
        if (name.empty() || std::any_of(out.begin(), out.end(), [&](const audio::ParamDef& p) { return p.name == name; })) return;
        audio::ParamDef p;
        p.name = name;
        p.min = min;
        p.max = max;
        out.push_back(std::move(p));
    };
    used(def.param, def.paramMin, def.paramMax);
    for (const mkaudio::NodeDef& n : def.nodes)
        if (n.container == mkaudio::Container::Switch || n.container == mkaudio::Container::Blend) {
            f32 max = 1.0f; // as far as its children go
            for (const mkaudio::NodeDef& c : def.nodes)
                if (c.in == n.id) max = std::max(max, static_cast<f32>(std::atof(c.when.c_str())));
            used(n.param, 0.0f, max);
        }
    return out;
}

} // namespace

void SoundPanel::drawParams(audio::Engine& audio, const audio::EventDef& def) {
    if (m_paramsFor != def.name) {
        m_paramsFor = def.name;
        m_params.clear();
    }
    ImGui::PushID("params");
    for (const audio::ParamDef& p : paramsOf(def)) {
        ImGui::PushID(p.name.c_str());
        const f32 lo = std::min(p.min, p.max), hi = std::max(p.min, p.max);
        const bool measured = p.source != mkaudio::ParamSource::Game; // distance, angle, speed: the mixer knows it, unless it is given here
        bool given = !measured || m_params.contains(p.name);
        const auto at = m_params.find(p.name);
        f32 value = std::clamp(at != m_params.end() ? at->second : p.hasInitial ? p.initial : lo, lo, hi);
        bool changed = false;
        if (measured) {
            if (ImGui::Checkbox("##given", &given)) {
                if (given) changed = true;
                else m_params.erase(p.name); // the sound that plays keeps it, the next one measures again
            }
            ImGui::SetItemTooltip("%s", tr("Measured by the game (distance, angle or speed). Turn on to give it a value here."));
            ImGui::SameLine();
        }
        ImGui::BeginDisabled(!given);
        ImGui::SetNextItemWidth(220.0f - (measured ? ImGui::GetFrameHeight() + ImGui::GetStyle().ItemSpacing.x : 0.0f));
        if (!p.states.empty()) {
            const auto now = std::find_if(p.states.begin(), p.states.end(), [&](const mkaudio::ParamState& s) { return s.value == value; });
            if (beginCombo(p.name.c_str(), now == p.states.end() ? "-" : now->name.c_str())) { // "-": a value without a name
                for (const mkaudio::ParamState& s : p.states)
                    if (ImGui::Selectable(s.name.c_str(), now != p.states.end() && &s == &*now)) {
                        value = s.value;
                        changed = true;
                    }
                ImGui::EndCombo();
            }
        } else if (ImGui::SliderFloat(p.name.c_str(), &value, lo, hi)) {
            changed = true;
        }
        ImGui::EndDisabled();
        if (changed) {
            m_params[p.name] = value;
            if (m_previewOf == def.name) audio.setParam(m_preview, p.name, value);
        }
        ImGui::PopID();
    }
    ImGui::PopID();
}

void SoundPanel::drawInside(audio::Engine& audio, audio::Handle handle) {
    // Parameters (one with a speed is on its way) and modulators
    audio.values(handle, m_values);
    std::string now;
    for (const audio::ValueInfo& v : m_values) {
        char text[32];
        std::snprintf(text, sizeof(text), " %.3g", v.value);
        now += (now.empty() ? "" : ", ") + v.name + text;
    }
    if (!now.empty()) ImGui::TextDisabled("%s", trf("Now: %s", now.c_str()).c_str());
    const audio::Playhead head = audio.playhead(handle);
    if (head.timeline) {
        const char* part = head.part == mkaudio::Part::Start ? tr("start") : head.part == mkaudio::Part::End ? tr("end") : "";
        ImGui::TextDisabled("%s %s", trf("Timeline: %.2f / %.2f s", head.seconds, head.length).c_str(), part);
    }
    audio.parts(handle, m_parts);
    for (const audio::PartInfo& p : m_parts) {
        std::string name = p.track.empty() ? "" : p.track + " / ";
        name += p.node.empty() ? p.clip : p.node + ": " + p.clip;
        if (p.waiting) ImGui::TextDisabled("%s", trf("%s  waits", name.c_str()).c_str());
        else ImGui::TextDisabled("%s", trf("%s  %.2f / %.2f s", name.c_str(), p.seconds, p.length).c_str());
    }
}

void SoundPanel::drawPreview(audio::Engine& audio) {
    if (!audio.ready()) {
        ImGui::TextDisabled("%s", tr("No audio output device."));
        return;
    }
    if (!audio.preview().session.empty()) ImGui::TextWrapped("%s", tr("MkAudio previews unsaved changes: these are not the sounds of the file."));
    // ---- Preview
    ImGui::SeparatorText(tr("Preview"));
    const std::vector<std::string> names = audio.eventNames();
    if (m_event.empty() && !names.empty()) m_event = names[0];
    ImGui::SetNextItemWidth(220.0f);
    if (beginCombo("##event", m_event.c_str())) {
        for (const std::string& n : names)
            if (ImGui::Selectable(n.c_str(), n == m_event)) m_event = n;
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    const audio::EventDef* def = audio.event(m_event);
    if (ImGui::Button(tr("Play")) && def) {
        audio.stop(m_preview);
        m_previewOf = m_event;
        m_preview = audio.play2D(m_event); // starts in the next update(), with the values given here
        for (const audio::ParamDef& p : paramsOf(*def)) {
            const auto at = m_paramsFor == m_event ? m_params.find(p.name) : m_params.end();
            if (at != m_params.end()) audio.setParam(m_preview, p.name, at->second);
            else if (p.source == mkaudio::ParamSource::Game) audio.setParam(m_preview, p.name, p.hasInitial ? p.initial : p.min);
        }
    }
    ImGui::SameLine();
    if (ImGui::Button(tr("Stop"))) audio.stop(m_preview, 0.2f);
    if (def) {
        drawParams(audio, *def);
        if (m_previewOf == def->name) drawInside(audio, m_preview);
        std::string clips;
        mkaudio::forEachClip(*def, [&](const mkaudio::ClipRef& c) { clips += (clips.empty() ? "" : " ") + c.name; });
        ImGui::TextDisabled("%s", trf("%s | bus %s%s", clips.c_str(), def->bus.c_str(), def->loop ? " | loop" : "").c_str());
    }
    ImGui::TextDisabled("%s", tr("Edit sound events in MkAudio (Tools menu)."));
}

void SoundPanel::drawMonitor(audio::Engine& audio) {
    if (!audio.ready()) {
        ImGui::TextDisabled("%s", tr("No audio output device."));
        return;
    }
    const audio::Stats& st = audio.stats();
    ImGui::Text("%s", trf("Voices: %u mixed, %u virtual | %.3f ms per frame", st.realVoices, st.virtualVoices, st.updateMs).c_str());

    // ---- Buses
    ImGui::SeparatorText(tr("Buses"));
    audio.buses(m_buses);
    for (const audio::BusInfo& b : m_buses) {
        ImGui::PushID(b.name.c_str());
        f32 volume = b.volume;
        ImGui::SetNextItemWidth(160.0f);
        if (ImGui::SliderFloat(b.name.c_str(), &volume, 0.0f, 1.5f, "%.2f")) audio.setBusVolume(b.name, volume);
        if ((!b.effects.empty() || !b.sends.empty()) && ImGui::BeginItemTooltip()) {
            for (const audio::EffectInfo& e : b.effects) {
                const std::string text = trf("Effect %s (%s)", e.id.c_str(), mkaudio::effectName(e.kind));
                if (e.on) ImGui::TextUnformatted(text.c_str());
                else ImGui::TextDisabled("%s", trf("%s, off", text.c_str()).c_str());
            }
            for (const mkaudio::SendDef& s : b.sends) ImGui::TextUnformatted(trf("Send to %s: %.2f", s.bus.c_str(), s.amount).c_str());
            ImGui::EndTooltip();
        }
        ImGui::SameLine(260.0f);
        char overlay[32];
        std::snprintf(overlay, sizeof(overlay), "%.2f", b.peak);
        ImGui::ProgressBar(std::min(b.peak, 1.0f), ImVec2(-FLT_MIN, 0.0f), overlay);
        ImGui::PopID();
    }

    const std::vector<std::string> outputs = audio.outputs();
    if (!outputs.empty()) { // what the player would choose in the options
        ImGui::SetNextItemWidth(160.0f);
        if (beginCombo(tr("Output preset"), audio.output().empty() ? tr("(none)") : audio.output().c_str())) {
            if (ImGui::Selectable(tr("(none)"), audio.output().empty())) audio.setOutput("");
            for (const std::string& name : outputs)
                if (ImGui::Selectable(name.c_str(), name == audio.output())) audio.setOutput(name);
            ImGui::EndCombo();
        }
    }

    if (const audio::MusicInfo music = audio.music(); !music.track.empty()) {
        ImGui::SeparatorText(tr("Music"));
        std::string line = music.playlist.empty() ? music.track : music.playlist + " / " + music.track;
        if (!music.section.empty()) line += " / " + music.section;
        ImGui::TextUnformatted(trf("%s  bar %u, beat %u, %.0f BPM", line.c_str(), music.bar + 1, static_cast<u32>(music.beat) + 1, music.bpm).c_str());
        if (!music.nextSection.empty()) ImGui::TextDisabled("%s", trf("Next section: %s in %.1f s", music.nextSection.c_str(), music.nextIn).c_str());
        if (!music.next.empty()) ImGui::TextDisabled("%s", trf("Next track: %s", music.next.c_str()).c_str());
    }

    // ---- Voices
    ImGui::SeparatorText(tr("Voices"));
    audio.voices(m_voices);
    std::sort(m_voices.begin(), m_voices.end(), [](const audio::VoiceInfo& a, const audio::VoiceInfo& b) {
        if (a.virtualVoice != b.virtualVoice) return !a.virtualVoice;
        return a.audibility > b.audibility;
    });
    const ImGuiTableFlags flags = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_ScrollY;
    const bool rooms = audio.hasRooms();
    if (ImGui::BeginTable("##voices", rooms ? 7 : 5, flags, ImVec2(0.0f, 180.0f))) {
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableSetupColumn(tr("Event"));
        ImGui::TableSetupColumn(tr("State"));
        ImGui::TableSetupColumn(tr("Audibility"));
        ImGui::TableSetupColumn(tr("Distance"));
        ImGui::TableSetupColumn(tr("Blocked"));
        if (rooms) {
            ImGui::TableSetupColumn(tr("Room"));
            ImGui::TableSetupColumn(tr("Path"));
        }
        ImGui::TableHeadersRow();
        for (const audio::VoiceInfo& v : m_voices) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(v.event.c_str());
            if (ImGui::BeginItemTooltip()) { // only for the one under the mouse
                ImGui::TextUnformatted(v.event.c_str());
                drawInside(audio, v.handle);
                ImGui::EndTooltip();
            }
            ImGui::TableNextColumn();
            if (v.virtualVoice) ImGui::TextDisabled("%s", tr("virtual"));
            else ImGui::TextUnformatted(v.loop ? tr("loop") : tr("one-shot"));
            ImGui::TableNextColumn();
            ImGui::Text("%.3f", v.audibility);
            ImGui::TableNextColumn();
            ImGui::Text("%.1f m", v.distance);
            ImGui::TableNextColumn();
            if (v.blocked > 0.0f) ImGui::Text("%.0f %%", v.blocked * 100.0f);
            if (rooms) {
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(v.room.empty() ? tr("(outside)") : v.room.c_str());
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(v.viaPortal ? tr("portal") : tr("direct"));
            }
        }
        ImGui::EndTable();
    }

    // ---- Rooms and portals, only in scenes that have them
    std::vector<audio::PortalInfo> portals;
    audio.portals(portals);
    if (rooms || !portals.empty()) {
        ImGui::SeparatorText(tr("Rooms and portals"));
        std::string names;
        for (const std::string& r : audio.roomNames()) names += (names.empty() ? "" : ", ") + r;
        ImGui::TextWrapped("%s", names.c_str());
        const std::string_view here = audio.roomAt(audio.listener());
        ImGui::TextDisabled("%s", trf("Listener: %s", here.empty() ? tr("(outside)") : std::string(here).c_str()).c_str());
        for (const audio::PortalInfo& p : portals) {
            const std::string line = trf("%s: %s - %s, open %.0f %%", p.name.c_str(), p.a.empty() ? tr("(outside)") : p.a.c_str(), p.b.empty() ? tr("(outside)") : p.b.c_str(), p.open * 100.0f);
            if (p.a != p.b) ImGui::TextUnformatted(line.c_str());
            else {
                ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.35f, 1.0f), "%s", line.c_str());
                ImGui::SetItemTooltip("%s", tr("The same room on both sides: this portal does nothing. Its thinnest side must point from one room to the other."));
            }
        }
    }

    // ---- Dialogue lines and banks, only in games that use them
    audio.lines(m_lines);
    if (!m_lines.empty()) {
        ImGui::SeparatorText(tr("Lines"));
        for (const audio::LineInfo& l : m_lines) {
            if (l.playing) ImGui::Text("%s", trf("%s  playing, priority %u", l.event.c_str(), l.priority).c_str());
            else ImGui::TextDisabled("%s", trf("%s  waiting %.1f s, priority %u", l.event.c_str(), l.waited, l.priority).c_str());
        }
    }
    audio.banks(m_banks);
    if (std::any_of(m_banks.begin(), m_banks.end(), [](const audio::BankInfo& b) { return !b.name.empty(); })) {
        ImGui::SeparatorText(tr("Banks"));
        for (const audio::BankInfo& b : m_banks) {
            const char* name = b.name.empty() ? tr("(no bank)") : b.name.c_str();
            const f64 mb = static_cast<f64>(b.bytes) / (1024.0 * 1024.0);
            if (b.loaded) ImGui::Text("%s", trf("%s  %u event(s), %.2f MB", name, b.events, mb).c_str());
            else ImGui::TextDisabled("%s", trf("%s  not loaded, %u event(s)", name, b.events).c_str());
        }
    }

    // ---- Culled sounds
    ImGui::SeparatorText(tr("Culled (newest first)"));
    const std::deque<audio::CullInfo>& culls = audio.culls();
    if (ImGui::BeginChild("##culls", ImVec2(0.0f, std::max(ImGui::GetContentRegionAvail().y, 120.0f)))) { // a short window scrolls
        for (auto it = culls.rbegin(); it != culls.rend(); ++it)
            ImGui::TextDisabled("%s  %s", it->event.c_str(), reasonText(it->reason));
    }
    ImGui::EndChild();
}

} // namespace mealkit::editor
