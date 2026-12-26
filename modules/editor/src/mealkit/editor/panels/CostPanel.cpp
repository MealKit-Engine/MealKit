// Vendored copy of module-editor v0.2.82; change it in that repo (tools\module.ps1 update), not here.
#include "mealkit/editor/panels/CostPanel.h"

#include "mealkit/editor/FieldEditor.h"
#include "mealkit/editor/ImGuiLayer.h"
#include "mealkit/editor/play/GameModuleHost.h"
#include "mealkit/editor/builds/SharedBuild.h"
#include "mealkit/editor/Strings.h"
#include "mealkit/platform/Paths.h"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace mealkit::editor {
namespace {

// The game itself (a window is needed for GPU times), built with the Release tree like the bot-match program
std::string gameExe(const ProjectInfo& project) { return buildTreeDirectory(project.buildRoot(), "Release") + "/bin/" + project.name() + exeSuffix(); }
std::string reportPath(const ProjectInfo& project, int side) { return buildTreeDirectory(project.buildRoot(), "Release") + (side == 0 ? "/cost_a.txt" : "/cost_b.txt"); }

} // namespace

bool CostPanel::parseReport(const std::string& text, Report& out) {
    out = Report{};
    bool inPasses = false;
    size_t pos = 0;
    while (pos < text.size()) {
        size_t end = text.find('\n', pos);
        if (end == std::string::npos) end = text.size();
        const std::string line = text.substr(pos, end - pos);
        pos = end + 1;
        const char* s = line.c_str();
        double a = 0.0, b = 0.0;
        if (line.rfind("gpu         ", 0) == 0) { // "gpu         <adapter> | driver ... | <api> | ..."
            const size_t bar = line.find(" | ", 12);
            out.adapter = line.substr(12, bar == std::string::npos ? std::string::npos : bar - 12);
            const size_t apiStart = line.find(" | ", bar == std::string::npos ? line.size() : bar + 3);
            if (apiStart != std::string::npos) {
                const size_t apiEnd = line.find(" | ", apiStart + 3);
                out.api = line.substr(apiStart + 3, apiEnd == std::string::npos ? std::string::npos : apiEnd - apiStart - 3);
            }
        } else if (line.rfind("frame       ", 0) == 0 && std::sscanf(s + 12, "%lf ms avg (%*f fps) | 1%% worst %lf ms", &a, &b) == 2) {
            out.rows.push_back({"Frame (average)", "ms", a, 0});
            out.rows.push_back({"Frame (1% worst)", "ms", b, 0});
        } else if (line.rfind("simulation  ", 0) == 0 && std::sscanf(s + 12, "%lf ms/tick", &a) == 1) {
            out.rows.push_back({"Simulation per tick", "ms", a, 0});
        } else if (line.rfind("draws       ", 0) == 0 && std::sscanf(s + 12, "%lf draw calls, %lf instances", &a, &b) == 2) {
            out.rows.push_back({"Draw calls", "", a, 0});
            out.rows.push_back({"Instances", "", b, 0});
        } else if (line.rfind("gpu time    ", 0) == 0 && std::sscanf(s + 12, "%lf ms frame", &a) == 1) {
            out.rows.push_back({"GPU frame", "ms", a, 0});
            inPasses = true;
        } else if (inPasses && line.rfind("  ", 0) == 0) {
            char name[64];
            if (std::sscanf(s, " %63s %lf %lf", name, &a, &b) == 3 && std::string(name) != "pass" && std::string(name) != "total")
                out.rows.push_back({name, "ms", a, 1});
        }
    }
    return !out.rows.empty();
}

void CostPanel::run(const ProjectInfo& project) {
    if (running() || project.directory.empty()) return;
    m_have[0] = m_have[1] = false;
    m_status.clear();
    m_output.clear();
    const std::string exe = gameExe(project);
    const bool compiler = hasCompiler();
    if (fileExists(exe) && (!compiler || !GameModuleHost::olderThanSources(exe, project.directory))) {
        m_stage = Stage::RunA;
        startRun(project);
    } else if (!compiler) {
        m_status = tr("No game program: ask a programmer to publish a Release build.");
    } else if (m_process.start(buildCommand(project.buildRoot(), ""), project.buildRoot())) {
        m_stage = Stage::Building;
        m_status = tr("Building the game...");
    } else {
        m_status = tr("Could not start the build.");
    }
}

void CostPanel::startRun(const ProjectInfo& project) {
    const int side = m_stage == Stage::RunA ? 0 : 1;
    std::string command = "\"" + nativePath(gameExe(project)) + "\" --benchmark " + std::to_string(static_cast<int>(m_seconds)) +
                          " --mute --hidden --no-focus --benchmark-out \"" + nativePath(reportPath(project, side)) + "\"";
    if (!m_options[side].empty()) command += " " + m_options[side];
    m_output.clear();
    if (!m_process.start(command, project.directory)) {
        m_status = tr("Could not start the game.");
        m_stage = Stage::Idle;
    }
}

void CostPanel::finishRun(const ProjectInfo& project) {
    const int side = m_stage == Stage::RunA ? 0 : 1;
    std::string text;
    if (m_process.exitCode() != 0 || !readTextFile(reportPath(project, side), text) || !parseReport(text, m_report[side])) {
        m_status = trf("Run %s failed: %s", side == 0 ? "A" : "B", m_output.size() > 400 ? m_output.substr(m_output.size() - 400).c_str() : m_output.c_str());
        m_stage = Stage::Idle;
        return;
    }
    m_have[side] = true;
    if (side == 0) {
        m_stage = Stage::RunB;
        startRun(project);
    } else {
        m_stage = Stage::Idle;
    }
}

void CostPanel::poll(const ProjectInfo& project) {
    if (m_stage == Stage::Idle || m_process.poll(m_output)) return;
    if (m_stage == Stage::Building) {
        if (m_process.exitCode() != 0) {
            m_status = tr("The game didn't build: the game code needs fixing. See the output below.");
            m_stage = Stage::Idle;
            return;
        }
        m_status.clear();
        m_stage = Stage::RunA;
        startRun(project);
    } else {
        finishRun(project);
    }
}

void CostPanel::drawContent(const ProjectInfo& project) {
    ImGui::BeginDisabled(running());
    ImGui::DragFloat(propertyRow(tr("Run length (s)")).c_str(), &m_seconds, 1.0f, 3.0f, 300.0f, "%.0f");
    inputString(propertyRow(tr("A: options")).c_str(), m_options[0]);
    inputString(propertyRow(tr("B: options")).c_str(), m_options[1]);
    const std::string compareTip = std::string(tr("Compare A and B")) + "\n" + tr("Same seed and bot input in both runs. Options: --project-set <key> <value>, --scene <file>, --render-scale <s>.");
    if (iconButton(icon::kPlay, compareTip.c_str())) run(project);
    ImGui::EndDisabled();
    if (m_stage == Stage::RunA || m_stage == Stage::RunB) {
        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(m_stage == Stage::RunA ? "A..." : "B...");
    }
    if (!m_status.empty()) ImGui::TextWrapped("%s", m_status.c_str());
    if (m_stage == Stage::Building) ImGui::TextWrapped("%s", m_output.c_str());
    if (!m_have[0] || !m_have[1]) return;

    const Report& a = m_report[0];
    const Report& b = m_report[1];
    ImGui::TextWrapped("%s", trf("GPU: %s (%s)", a.adapter.c_str(), a.api.c_str()).c_str());
    if (a.adapter != b.adapter)
        ImGui::TextColored(ImVec4(1.0f, 0.38f, 0.38f, 1.0f), "%s", trf("Run B used a different GPU: %s", b.adapter.c_str()).c_str());
    if (!ImGui::BeginTable("##cost", 5, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_ScrollY)) return;
    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableSetupColumn(tr("Value"));
    ImGui::TableSetupColumn("A");
    ImGui::TableSetupColumn("B");
    ImGui::TableSetupColumn(tr("Difference"));
    ImGui::TableSetupColumn("%");
    ImGui::TableHeadersRow();
    int lastGroup = -1;
    for (const Report::Row& row : a.rows) {
        const Report::Row* other = nullptr;
        for (const Report::Row& r : b.rows)
            if (r.name == row.name) other = &r;
        if (!other) continue;
        if (row.group != lastGroup && row.group == 1) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextDisabled("%s", tr("GPU passes"));
        }
        lastGroup = row.group;
        const f64 diff = other->value - row.value;
        // Lower is better for every row here: green when B is cheaper, red when it costs more
        const ImVec4 color = std::fabs(diff) < 0.005 ? ImVec4(0.7f, 0.7f, 0.7f, 1.0f) : diff < 0 ? ImVec4(0.4f, 0.85f, 0.4f, 1.0f) : ImVec4(1.0f, 0.38f, 0.38f, 1.0f);
        const char* fmt = row.unit.empty() ? "%.0f" : "%.2f";
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(row.name.c_str());
        ImGui::TableNextColumn();
        ImGui::Text(fmt, row.value);
        ImGui::TableNextColumn();
        ImGui::Text(fmt, other->value);
        ImGui::TableNextColumn();
        ImGui::TextColored(color, row.unit.empty() ? "%+.0f" : "%+.2f", diff);
        ImGui::TableNextColumn();
        if (row.value > 0.0) ImGui::TextColored(color, "%+.1f%%", diff / row.value * 100.0);
    }
    ImGui::EndTable();
}

} // namespace mealkit::editor
