// Vendored copy of module-editor v0.2.80; change it in that repo (tools\module.ps1 update), not here.
#pragma once

// The parts module demos share (docs/MODULES.md "Demos"): what the module does, a clock to run, pause and step the module's real
// functions, an event list, and the code a game writes. Header only: it is compiled into the game library with the module's editor/
// folder.
//
//   MEALKIT_MODULE_DEMO(cooldown_demo, "cooldown", "Use a skill and watch it come back") {
//       static mealkit::editor::ModuleDemo demo(10.0f);
//       static Skill skill;
//       const mealkit::u32 steps = demo.begin(window, "Counts ticks until an action may be used again.");
//       if (demo.restarted()) skill = {};
//       for (mealkit::u32 i = 0; i < steps; ++i) step(skill, demo.nextTick());
//       demo.section("Try it");  ... widgets ...
//       demo.lookFor({{"Use it twice quickly", "The second one is refused."}});
//       demo.events();
//       demo.code("if (cooldown::ready(...)) ...");
//   }
#include "mealkit/core/Reflect.h"
#include "mealkit/editor/ImGuiLayer.h"
#include "mealkit/game/ModuleWindow.h"

#include <imgui.h>
#include <mkkit/Controls.h>
#include <mkkit/Style.h>

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <initializer_list>
#include <string>
#include <utility>
#include <vector>

namespace mealkit::editor {

class ModuleDemo {
public:
    // ticksPerSecond 0: nothing runs by itself, the demo has no clock
    explicit ModuleDemo(f32 ticksPerSecond = 0.0f) : m_rate(ticksPerSecond), m_normalRate(ticksPerSecond) {}

    // The project's own tick rate, so seconds in the demo are seconds in the game
    static ModuleDemo atGameRate() { return ModuleDemo(static_cast<f32>(reflect::tickRate())); }

    // Draws the top of the window. Returns how many ticks to step in this frame; take each one's number with nextTick()
    u32 begin(const game::ModuleWindowContext& window, const char* about) {
        m_restarted = !m_begun;
        m_begun = true;
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextUnformatted(about);
        ImGui::PopTextWrapPos();
        ImGui::Spacing();
        u32 steps = 0;
        if (m_normalRate > 0.0f) {
            if (mkkit::iconButton(m_running ? icon::kPause : icon::kPlay, m_running ? "Pause" : "Run")) m_running = !m_running;
            ImGui::SameLine();
            if (mkkit::iconButton(icon::kStep, "One tick")) {
                m_running = false;
                steps = 1;
            }
            ImGui::SameLine();
        }
        if (mkkit::iconButton(icon::kReset, "Start over")) restart();
        if (m_normalRate > 0.0f) {
            ImGui::SameLine();
            ImGui::SetNextItemWidth(ImGui::GetFontSize() * 9.0f);
            ImGui::SliderFloat("##rate", &m_rate, 1.0f, m_normalRate * 4.0f, "%.0f ticks/s", ImGuiSliderFlags_AlwaysClamp);
            ImGui::SameLine();
            ImGui::TextDisabled("tick %u", m_tick);
            if (m_running) {
                m_rest += std::min(window.dt, 0.25) * static_cast<f64>(m_rate);
                steps = static_cast<u32>(m_rest);
                m_rest -= steps;
            }
        }
        return steps;
    }

    bool restarted() const { return m_restarted; } // true in the first frame and after [Start over]: set the demo's state up
    u32 tick() const { return m_tick; }
    u32 nextTick() { return ++m_tick; }
    void restart() {
        m_tick = 0;
        m_rest = 0.0;
        m_events.clear();
        m_restarted = true;
    }

    void section(const char* title) const {
        ImGui::Spacing();
        ImGui::SeparatorText(title);
    }

    // ---- Events: what the module reported, newest first
    void event(const char* format, ...) IM_FMTARGS(2) {
        char text[256];
        va_list args;
        va_start(args, format);
        std::vsnprintf(text, sizeof(text), format, args);
        va_end(args);
        m_events.insert(m_events.begin(), std::to_string(m_tick) + "  " + text);
        if (m_events.size() > 100) m_events.pop_back();
    }
    void events(f32 lines = 6.0f) const {
        section("What happened");
        if (ImGui::BeginChild("##events", ImVec2(0.0f, ImGui::GetTextLineHeightWithSpacing() * lines), ImGuiChildFlags_Borders)) {
            if (m_events.empty()) ImGui::TextDisabled("Nothing yet");
            for (const std::string& line : m_events) ImGui::TextUnformatted(line.c_str());
        }
        ImGui::EndChild();
    }

    // What to do in the demo and what it shows, one pair a feature
    void lookFor(std::initializer_list<std::pair<const char*, const char*>> pairs) const {
        section("Look for");
        ImGui::PushTextWrapPos(0.0f);
        for (const auto& [tryThis, shows] : pairs) {
            ImGui::BulletText("%s", tryThis);
            const f32 under = ImGui::GetTreeNodeToLabelSpacing();
            ImGui::Indent(under);
            ImGui::TextDisabled("%s", shows);
            ImGui::Unindent(under);
        }
        ImGui::PopTextWrapPos();
    }

    // Two columns: beginMain() what the demo shows endMain(), beginSide() its settings endSide()
    static void beginMain() {
        const f32 side = ImGui::GetFontSize() * 18.0f;
        ImGui::BeginChild("##main", ImVec2(std::max(ImGui::GetContentRegionAvail().x - side, side), 0.0f), ImGuiChildFlags_AutoResizeY);
    }
    static void endMain() { ImGui::EndChild(); }
    static void beginSide() {
        ImGui::SameLine();
        ImGui::BeginGroup();
    }
    static void endSide() { ImGui::EndGroup(); }

    // An action of the demo. Filled, unlike the editor's own buttons: it is what there is to press
    static bool button(const char* label, f32 width = 0.0f) {
        ImGui::PushStyleColor(ImGuiCol_Button, mkkit::gray(5));
        const bool pressed = ImGui::Button(label, ImVec2(width, 0.0f));
        ImGui::PopStyleColor();
        return pressed;
    }
    static void choice(const char* label, int* value, int mine) {
        if (mkkit::radioButton(label, *value == mine)) *value = mine;
    }
    // A value from 0 to 1 with a word on it
    static void bar(f32 fraction, const char* text, f32 height = 0.0f) {
        const ImVec2 at = ImGui::GetCursorScreenPos();
        ImVec4 fill = mkkit::accent();
        fill.w = 0.55f;
        ImGui::PushStyleColor(ImGuiCol_PlotHistogram, fill);
        ImGui::ProgressBar(std::clamp(fraction, 0.0f, 1.0f), ImVec2(-FLT_MIN, height), "");
        ImGui::PopStyleColor();
        const ImVec2 size = ImGui::GetItemRectSize(), words = ImGui::CalcTextSize(text);
        ImGui::GetWindowDrawList()->AddText(ImVec2(at.x + (size.x - words.x) * 0.5f, at.y + (size.y - words.y) * 0.5f), ImGui::GetColorU32(ImGuiCol_Text), text);
    }

    // The lines a game writes to do the same, with a copy button. Closed until asked for
    void code(const char* text) const {
        ImGui::Spacing();
        if (!ImGui::CollapsingHeader("In the game's code")) return;
        ImGui::PushID(text);
        if (mkkit::iconButton(icon::kCopy, "Copy")) ImGui::SetClipboardText(text);
        ImGui::Indent();
        ImGui::TextUnformatted(text);
        ImGui::Unindent();
        ImGui::PopID();
    }

    // ---- Drawing: a canvas with the origin at its top left, for demos that show places
    struct Canvas {
        ImDrawList* draw = nullptr;
        ImVec2 at, size;
        bool hovered = false, clicked = false, held = false;
        ImVec2 mouse; // from the top left
        ImVec2 operator()(f32 x, f32 y) const { return ImVec2(at.x + x, at.y + y); }
    };
    // End it with endCanvas(). width 0: the rest of the row
    static Canvas canvas(const char* id, f32 width, f32 height) {
        Canvas c;
        c.size = ImVec2(width > 0.0f ? width : std::max(ImGui::GetContentRegionAvail().x, 32.0f), height);
        c.at = ImGui::GetCursorScreenPos();
        ImGui::InvisibleButton(id, c.size);
        c.hovered = ImGui::IsItemHovered();
        c.clicked = ImGui::IsItemClicked();
        c.held = ImGui::IsItemActive();
        const ImVec2 m = ImGui::GetIO().MousePos;
        c.mouse = ImVec2(m.x - c.at.x, m.y - c.at.y);
        c.draw = ImGui::GetWindowDrawList();
        const ImVec2 end(c.at.x + c.size.x, c.at.y + c.size.y);
        c.draw->AddRectFilled(c.at, end, ImGui::GetColorU32(ImGuiCol_FrameBg), ImGui::GetStyle().FrameRounding);
        c.draw->PushClipRect(c.at, end, true);
        return c;
    }
    static ImU32 solid() { return ImGui::GetColorU32(mkkit::gray(8)); } // walls, boxes: what stands out from the canvas
    static void endCanvas(const Canvas& c) { c.draw->PopClipRect(); }

private:
    f32 m_rate, m_normalRate;
    f64 m_rest = 0.0;
    u32 m_tick = 0;
    bool m_running = true, m_begun = false, m_restarted = false;
    std::vector<std::string> m_events;
};

} // namespace mealkit::editor
