#include "mealkit/editor/app/Editor.h"
#include "mealkit/editor/builds/SharedBuild.h"
#include "mealkit/editor/app/EditorColors.h"
#include "mealkit/core/Log.h"
#include "mealkit/core/Memory.h"
#include "mealkit/core/Profile.h"
#include "mealkit/core/Version.h"
#include "mealkit/editor/play/CodeLink.h"
#include "mealkit/editor/FieldEditor.h"
#include "mealkit/editor/ImGuiLayer.h"
#include "mealkit/editor/Strings.h"
#include "mealkit/game/InputRecord.h"
#include "mealkit/game/Scenario.h"
#include "mealkit/platform/FileDialog.h"
#include "mealkit/platform/Paths.h"
#include "mealkit/platform/Process.h"
#include "mealkit/platform/System.h"
#include "mealkit/platform/Window.h"
#include "mealkit/render/Environment.h"
#include "mealkit/render/ModelDraw.h"
#include "mealkit/render/SceneLights.h"
#include "mealkit/rhi/GpuCapture.h"
#include "mealkit/render/ModelDraw.h" // asset::ModelCache + its drawing

#include <algorithm>
#include <functional>
#include <cctype>
#include <filesystem>
#include <cmath>
#include <cstring>
#include <unordered_map>
#include <imgui.h>
#include <imgui_internal.h>
#include <cstdio>
#include <cstdlib>
#include <set>

// Debug windows: state graphs, memory, problems and the log page
namespace mealkit::editor {
namespace {

using scene::Entity;

} // namespace

float graphSample(const reflect::ValueInfo& value, const void* data) {
    const std::string text = reflect::formatScalar(value, data);
    if (text == "true") return 1.0f;
    return std::strtof(text.c_str(), nullptr); // false is 0
}

void Editor::updateStateGraphs() {
    if (m_mode != Mode::Play || !m_stateView.type || !m_stateView.data) return;
    const game::Timeline t = m_simDebug ? m_simDebug->timeline() : game::Timeline{};
    if (m_simDebug && t.viewingPast) return; // the recording is replayed: those ticks are already sampled
    for (StateGraph& g : m_graphs) {
        const u32 tick = m_simDebug ? t.live : (g.sampled ? g.lastTick + 1 : 0);
        if (m_simDebug && g.sampled && tick == g.lastTick) continue; // paused, or a frame without a tick
        if (g.sampled && tick < g.lastTick) { // a new play
            g.samples.clear();
            g.ticks.clear();
            g.next = 0;
        }
        const reflect::ValueInfo* value = nullptr;
        void* data = nullptr;
        if (!reflect::resolvePath(*m_stateView.type, const_cast<void*>(m_stateView.data), g.path, value, data)) continue;
        const float sample = graphSample(*value, data);
        if (g.samples.size() < kGraphSamples) {
            g.samples.push_back(sample);
            g.ticks.push_back(tick);
        } else {
            g.samples[g.next] = sample;
            g.ticks[g.next] = tick;
        }
        g.next = (g.next + 1) % kGraphSamples;
        g.sampled = true;
        g.lastTick = tick;
    }
}

void Editor::watchStatePath(const std::string& path) {
    for (const StateGraph& g : m_graphs)
        if (g.path == path) return;
    m_graphs.push_back({path, {}, {}, 0, false, 0});
}

void Editor::drawStateGraphs() {
    if (!sectionHeader(tr("Graphs"), m_graphs.empty() ? 0 : ImGuiTreeNodeFlags_DefaultOpen)) return;
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 16.0f);
    const bool enter = ImGui::InputTextWithHint("##graphPath", tr("Field path, such as tick"), m_graphPath, sizeof(m_graphPath), ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::SameLine();
    const reflect::ValueInfo* value = nullptr;
    void* data = nullptr;
    const bool valid = reflect::resolvePath(*m_stateView.type, const_cast<void*>(m_stateView.data), m_graphPath, value, data) && !reflect::formatScalar(*value, data).empty();
    ImGui::BeginDisabled(!valid);
    if (iconButton(icon::kAdd, tr("Add Graph")) || (enter && valid)) {
        watchStatePath(m_graphPath);
        m_graphPath[0] = 0;
    }
    ImGui::EndDisabled();
    if (m_graphs.empty()) ImGui::TextDisabled("%s", tr("Or right-click a number below: Watch as Graph"));
    const game::Timeline t = m_simDebug ? m_simDebug->timeline() : game::Timeline{};
    int remove = -1;
    for (size_t i = 0; i < m_graphs.size(); ++i) {
        const StateGraph& g = m_graphs[i];
        ImGui::PushID(static_cast<int>(i));
        const size_t count = g.samples.size();
        const size_t offset = count < kGraphSamples ? 0 : g.next;
        // The value at the tick on screen: the newest one, or the one recorded at a past tick being viewed
        size_t shown = count ? (g.next + count - 1) % count : 0;
        bool marker = false;
        if (m_simDebug && t.viewingPast)
            for (size_t k = 0; k < count; ++k)
                if (g.ticks[k] == t.view) {
                    shown = k;
                    marker = true;
                }
        char overlay[64] = {};
        if (count) std::snprintf(overlay, sizeof(overlay), "%g  (tick %u)", static_cast<double>(g.samples[shown]), static_cast<unsigned>(g.ticks[shown]));
        ImGui::PlotLines("##plot", g.samples.data(), static_cast<int>(count), static_cast<int>(offset), overlay, FLT_MAX, FLT_MAX,
                         ImVec2(ImGui::GetContentRegionAvail().x * 0.7f, ImGui::GetFontSize() * 3.0f));
        if (marker && count > 1) { // where the viewed past tick is along the line
            const size_t position = (shown + count - offset) % count;
            const ImVec2 lo = ImGui::GetItemRectMin(), hi = ImGui::GetItemRectMax();
            const f32 x = lo.x + (hi.x - lo.x) * static_cast<f32>(position) / static_cast<f32>(count - 1);
            ImGui::GetWindowDrawList()->AddLine(ImVec2(x, lo.y), ImVec2(x, hi.y), ImGui::GetColorU32(color::kWarning), 1.5f);
        }
        ImGui::SameLine();
        ImGui::TextUnformatted(g.path.c_str());
        ImGui::SameLine();
        if (iconButton(icon::kRemove, tr("Remove"))) remove = static_cast<int>(i);
        ImGui::PopID();
    }
    if (remove >= 0) m_graphs.erase(m_graphs.begin() + remove);
}

void Editor::drawWatches() {
    if (!sectionHeader(tr("Watch"), ImGuiTreeNodeFlags_DefaultOpen)) return;
    if (m_watches.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
        ImGui::TextWrapped("%s", tr("Right-click a field below: Pin to Watch"));
        ImGui::PopStyleColor();
        return;
    }
    int remove = -1;
    if (ImGui::BeginTable("##watches", 3, ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable)) {
        ImGui::TableSetupColumn(tr("Name"), ImGuiTableColumnFlags_WidthStretch, 0.45f);
        ImGui::TableSetupColumn(tr("Value"), ImGuiTableColumnFlags_WidthStretch, 0.55f);
        ImGui::TableSetupColumn("##remove", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFrameHeight());
        for (size_t i = 0; i < m_watches.size(); ++i) {
            ImGui::PushID(static_cast<int>(i));
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(m_watches[i].c_str());
            if (ImGui::BeginPopupContextItem("##watchRow")) {
                if (ImGui::MenuItem(tr("Watch as Graph"))) watchStatePath(m_watches[i]);
                if (ImGui::MenuItem(tr("Remove"))) remove = static_cast<int>(i);
                ImGui::EndPopup();
            }
            ImGui::TableNextColumn();
            const reflect::ValueInfo* value = nullptr;
            void* data = nullptr;
            const bool found = reflect::resolvePath(*m_stateView.type, const_cast<void*>(m_stateView.data), m_watches[i], value, data);
            const std::string text = found ? reflect::formatScalar(*value, data) : std::string();
            if (!found) ImGui::TextDisabled("%s", tr("(not found)"));
            else if (text.empty()) ImGui::TextDisabled("%s", tr("(not a single value)"));
            else ImGui::TextUnformatted(text.c_str());
            ImGui::TableNextColumn();
            if (iconButton(icon::kRemove, tr("Remove"))) remove = static_cast<int>(i);
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    if (remove >= 0) {
        m_watches.erase(m_watches.begin() + remove);
        savePanelState();
    }
}

std::pair<bool*, int*> Editor::debugWindow(DebugPage page) {
    switch (page) {
    case DebugPage::Log: return {&m_consoleOpen, &m_consoleFront};
    case DebugPage::Build: return {&m_buildOutputOpen, &m_buildOutputFront};
    case DebugPage::Performance: return {&m_profilerOpen, &m_profilerFront};
    case DebugPage::Memory: return {&m_memoryOpen, &m_memoryFront};
    case DebugPage::Sound: return {&m_soundMonitorOpen, &m_soundMonitorFront};
    case DebugPage::State: return {&m_simStateOpen, &m_simStateFront};
    case DebugPage::Tests: return {&m_testsOpen, &m_testsFront};
    case DebugPage::Balance: return {&m_balanceOpen, &m_balanceFront};
    case DebugPage::Cost: return {&m_costOpen, &m_costFront};
    }
    return {&m_consoleOpen, &m_consoleFront};
}

void Editor::openDebugPage(DebugPage page) {
    const auto [open, front] = debugWindow(page);
    *open = true;
    *front = 3;
}

void Editor::toggleDebugPage(DebugPage page) {
    const auto [open, front] = debugWindow(page);
    if (*open) *open = false;
    else openDebugPage(page);
}

void Editor::drawDebugPageBody(DebugPage page) {
    switch (page) {
    case DebugPage::Log: drawLogPage(); break;
    case DebugPage::Build: {
        BuildKind request = BuildKind::GameCode;
        if (m_buildPanel.drawContent(m_mode == Mode::Edit, m_project, m_time, &request)) startBuild(request);
        break;
    }
    case DebugPage::Performance: {
        // Off shows the real frame cost instead of the monitor refresh interval
        bool vsync = m_renderer->vsync();
        if (checkbox(tr("Vertical Sync"), &vsync)) m_renderer->setVsync(vsync);
        // Only when RenderDoc/PIX was loaded with --gpu-capture
        if (const char* tool = rhi::gpuCaptureTool()) {
            ImGui::SameLine();
            if (iconButton(icon::kCamera, trf("GPU Capture (%s)", tool).c_str())) captureGpuFrame();
        }
        m_perfPanel.drawContent();
        break;
    }
    case DebugPage::Memory: drawMemoryPage(); break;
    case DebugPage::Sound:
        if (m_audio && m_soundPanel) m_soundPanel->drawMonitor(*m_audio);
        break;
    case DebugPage::State: drawState(); break;
    case DebugPage::Tests:
        m_testsPanel.drawContent(m_project);
        drawLookTests();
        break;
    case DebugPage::Balance: m_balancePanel.drawContent(m_project); break;
    case DebugPage::Cost:
        drawSurfaceShaders(); // first: it is short, and the run below is long
        m_costPanel.drawContent(m_project);
        break;
    }
}

// What the game and its scenes look like (tests/golden) and how fast it is (qa/performance.txt): MkQA draws, compares and approves
void Editor::drawLookTests() {
    ImGui::Separator();
    const auto qa = std::find_if(m_tools.begin(), m_tools.end(), [](const ToolInfo& t) { return t.name == "MkQA" && t.problem == ToolInfo::Problem::None; });
    ImGui::BeginDisabled(qa == m_tools.end() || m_project.directory.empty());
    if (iconButton(icon::kLaunch, tr("Picture and Performance Tests"))) launchTool(*qa, m_project.directory, {}, "--tests");
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::TextDisabled("%s", qa == m_tools.end() ? tr("MkQA runs the picture and performance tests. Get it in [Tools].") : tr("Picture and performance tests: run, compare and approve them in MkQA."));
}

// One debug window. A layout file from before it existed puts it beside the console, or beside [Assets]
void Editor::drawDebugWindow(DebugPage page, const std::string& title, bool* open, int* front) {
    if (!*open) return;
    // The simulation state goes behind the inspector (it takes that place during play), the rest beside the console
    ImGuiWindow* dock = page == DebugPage::Log ? nullptr : ImGui::FindWindowByName(page == DebugPage::State ? "Inspector###Data" : "Console###Console");
    if (!dock || !dock->DockId) dock = ImGui::FindWindowByName("Assets###Assets");
    if (dock && dock->DockId) ImGui::SetNextWindowDockID(dock->DockId, ImGuiCond_FirstUseEver);
    if (*front > 0) {
        --*front;
        ImGui::SetNextWindowFocus();
    }
    // Opened behind a maximized panel (the simulation state when play starts) it mustn't take the focus: that would bring the layout back
    const ImGuiWindowFlags flags = m_dock.maximized() ? ImGuiWindowFlags_NoFocusOnAppearing : ImGuiWindowFlags_None;
    if (ImGui::Begin(title.c_str(), open, flags)) drawDebugPageBody(page);
    ImGui::End();
}

// Build output has one home, its own window
void Editor::showBuildOutput() {
    m_buildOutputOpen = true;
    m_buildOutputFront = 3;
}

// Memory tags (core/Memory.h): bytes now and peak per engine module, allocation calls since start
void Editor::drawMemoryPage() {
    ImGui::TextDisabled("%s", tr("Memory counted by engine module tags. Process total is in the Profiler window."));
    if (!ImGui::BeginTable("##memTags", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingStretchProp)) return;
    ImGui::TableSetupColumn(tr("Tag"));
    ImGui::TableSetupColumn(tr("Now"));
    ImGui::TableSetupColumn(tr("Peak"));
    ImGui::TableSetupColumn(tr("Allocations"));
    ImGui::TableHeadersRow();
    const auto mb = [](u64 bytes) { return static_cast<double>(bytes) / 1048576.0; };
    u64 total = 0, totalPeak = 0;
    for (u32 i = 0; i < mem::tagCount(); ++i) {
        const mem::Tag tag{static_cast<u16>(i)};
        const mem::TagStats s = mem::stats(tag);
        total += s.bytes;
        totalPeak += s.peak;
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(mem::tagName(tag)); // tag names are code identifiers, not translated
        ImGui::TableNextColumn();
        ImGui::Text("%.2f MB", mb(s.bytes));
        ImGui::TableNextColumn();
        ImGui::Text("%.2f MB", mb(s.peak));
        ImGui::TableNextColumn();
        ImGui::Text("%llu", static_cast<unsigned long long>(s.allocations));
    }
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::TextUnformatted(tr("Total"));
    ImGui::TableNextColumn();
    ImGui::Text("%.2f MB", mb(total));
    ImGui::TableNextColumn();
    ImGui::Text("%.2f MB", mb(totalPeak));
    ImGui::EndTable();
}

// Gathers problems twice a second: missing models and row references in tables, tuning and scene objects
namespace {
constexpr std::string_view kSurfaceSuffix = ".surface.hlsl";

std::string surfaceName(const std::string& file) {
    const size_t slash = file.find_last_of("/\\");
    const std::string name = slash == std::string::npos ? file : file.substr(slash + 1);
    return name.size() > kSurfaceSuffix.size() ? name.substr(0, name.size() - kSurfaceSuffix.size()) : name;
}

// Which models name each surface shader: the string extra in the .glb's JSON chunk
std::map<std::string, std::vector<std::string>> surfaceUsers(const std::string& assets) {
    std::map<std::string, std::vector<std::string>> out;
    std::error_code ec;
    constexpr std::string_view key = "\"mealkit_surface\":";
    for (std::filesystem::recursive_directory_iterator it(assets + "/models", ec), end; !ec && it != end; it.increment(ec)) {
        std::string bytes;
        if ((it->path().extension() != ".glb" && it->path().extension() != ".vrm") || !readTextFile(it->path().string(), bytes)) continue;
        const std::string model = it->path().lexically_relative(assets).generic_string();
        for (size_t at = bytes.find(key); at != std::string::npos; at = bytes.find(key, at + 1)) {
            const size_t open = bytes.find('"', at + key.size());
            const size_t close = open == std::string::npos ? open : bytes.find('"', open + 1);
            if (close == std::string::npos) break;
            std::vector<std::string>& models = out[bytes.substr(open + 1, close - open - 1)];
            if (models.empty() || models.back() != model) models.push_back(model);
        }
    }
    return out;
}
} // namespace

// VS Code settings for the shader-validator extension (antaalt.shader-validator, checks with DXC): the public includes, and a
// preamble with what the engine puts before a surface shader. Both hold paths on this PC, so git ignores them
void Editor::writeShaderEditorSettings(const std::map<std::string, std::vector<render::SurfaceParam>>& byFile) {
    const std::string includes = render::surfaceIncludeDirectory();
    if (includes.empty()) return;
    std::vector<render::SurfaceParam> params;
    for (const auto& [name, own] : byFile) params.insert(params.end(), own.begin(), own.end());
    const std::filesystem::path root(m_project.directory);
    const std::string preamble = (root / "build" / "editor" / "surface_preamble.hlsl").generic_string();
    const std::string text = render::surfaceEditorPreamble(params);
    std::error_code ec;
    std::string old;
    if (!readTextFile(preamble, old) || old != text) {
        std::filesystem::create_directories(root / "build" / "editor", ec);
        writeTextFile(preamble, text);
    }
    const auto quoted = [](const std::string& path) {
        std::string out = "\"";
        for (const char c : std::filesystem::path(path).lexically_normal().generic_string()) {
            if (c == '"' || c == '\\') out += '\\';
            out += c;
        }
        return out + "\"";
    };
    const std::string marker = "// Written by the MealKit editor. Delete this line to keep your own settings\n";
    const std::string settings = marker + "{\n    \"shader-validator.includes\": [" + quoted(includes) + "],\n" +
                                 "    \"shader-validator.hlsl.preamble\": " + quoted(preamble) + ",\n" +
                                 "    \"shader-validator.hlsl.spirv\": true\n}\n";
    const std::filesystem::path folder = root / ".vscode", file = folder / "settings.json";
    old.clear();
    if (std::filesystem::exists(file, ec) && (!readTextFile(file.string(), old) || !old.starts_with(marker))) return; // the project's own
    if (old == settings) return;
    std::filesystem::create_directories(folder, ec);
    if (!std::filesystem::exists(folder / ".gitignore", ec)) writeTextFile((folder / ".gitignore").string(), ".gitignore\nsettings.json\n");
    writeTextFile(file.string(), settings);
}

void Editor::checkSurfaceShaders() {
    if (!m_renderer) return;
    const std::string root = asset::ModelCache::assetsRoot();
    std::error_code ec;
    std::map<std::string, std::vector<render::SurfaceParam>> params; // by file name, so the preamble doesn't depend on the folder's order
    for (std::filesystem::directory_iterator it(root + "/shaders", ec), end; !ec && it != end; it.increment(ec)) {
        const std::string name = it->path().filename().string();
        // The same spelling as ModelUploader's, so a shader a model uses is compiled once
        if (!name.ends_with(kSurfaceSuffix)) continue;
        m_renderer->surfaceShader(root + "/shaders/" + name);
        std::string source, error;
        std::vector<render::SurfaceParam> own;
        if (readTextFile(root + "/shaders/" + name, source) && render::parseSurfaceParams(source, name, own, error))
            params[name] = std::move(own);
    }
    if (!params.empty() && !m_project.directory.empty()) writeShaderEditorSettings(params);
    const u32 instructionBudget = m_project.settings.surfaceInstructionBudget, sampleBudget = m_project.settings.surfaceSampleBudget;
    std::string report = "# MealKit surface shader report, written by the editor for tools/blender-addon\n@format surface-report 1\n";
    for (const render::SurfaceStats& s : m_renderer->surfaceStats()) {
        const std::string name = surfaceName(s.file);
        const auto warn = [this, &s](std::string text) {
            Problem problem;
            problem.error = false;
            problem.text = std::move(text);
            problem.file = s.file;
            problem.line = 1;
            m_problems.push_back(std::move(problem));
        };
        if (instructionBudget && s.added.instructions > instructionBudget)
            warn(trf("Surface shader %s adds %u instructions (budget %u)", name.c_str(), s.added.instructions, instructionBudget));
        if (sampleBudget && s.added.samples > sampleBudget)
            warn(trf("Surface shader %s adds %u texture samples (budget %u)", name.c_str(), s.added.samples, sampleBudget));
        report += "shader " + name + " " + std::to_string(s.added.instructions) + " " + std::to_string(instructionBudget) + " " +
                  std::to_string(s.added.samples) + " " + std::to_string(sampleBudget) + "\n";
    }
    if (report == m_surfaceReport || m_project.directory.empty()) return;
    const std::filesystem::path folder = std::filesystem::path(m_project.directory) / "build" / "editor";
    std::filesystem::create_directories(folder, ec);
    if (writeTextFile((folder / "surfaces.txt").string(), report)) m_surfaceReport = std::move(report);
}

void Editor::drawSurfaceShaders() {
    if (!m_renderer) return;
    const std::vector<render::SurfaceStats> stats = m_renderer->surfaceStats();
    if (stats.empty()) return; // a project without surface shaders sees only the cost runs
    ImGui::SeparatorText(tr("Surface shaders"));
    if (const f64 now = ImGui::GetTime(); m_surfaceUsersTime < 0.0 || now - m_surfaceUsersTime > 3.0) {
        m_surfaceUsers = surfaceUsers(asset::ModelCache::assetsRoot());
        m_surfaceUsersTime = now;
    }
    if (!ImGui::BeginTable("##surfaces", 5, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) return;
    for (const char* header : {tr("Shader"), tr("Instructions"), tr("Texture samples"), tr("Pipelines"), tr("Models")}) ImGui::TableSetupColumn(header);
    ImGui::TableHeadersRow();
    const auto count = [](u32 value, u32 budget) {
        ImGui::TableNextColumn();
        if (budget && value > budget) ImGui::TextColored(color::kWarning, "%u / %u", value, budget);
        else ImGui::Text("%u", value);
    };
    for (const render::SurfaceStats& s : stats) {
        const std::string name = surfaceName(s.file);
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        if (s.broken) ImGui::TextColored(color::kDanger, "%s  %s", icon::kError, name.c_str());
        else ImGui::TextUnformatted(name.c_str());
        count(s.added.instructions, m_project.settings.surfaceInstructionBudget);
        count(s.added.samples, m_project.settings.surfaceSampleBudget);
        ImGui::TableNextColumn();
        ImGui::Text("%u", s.pipelines);
        ImGui::TableNextColumn();
        const auto users = m_surfaceUsers.find(name);
        ImGui::Text("%zu", users == m_surfaceUsers.end() ? size_t{0} : users->second.size());
        if (users != m_surfaceUsers.end() && ImGui::IsItemHovered()) {
            ImGui::BeginTooltip();
            for (const std::string& model : users->second) ImGui::TextUnformatted(model.c_str());
            ImGui::EndTooltip();
        }
    }
    ImGui::EndTable();
    ImGui::TextWrapped("%s", tr("Net change from the plain material, from DXC's output: an estimate. A loop counts once."));
    ImGui::Spacing();
}

void Editor::updateProblems(f64 dt) {
    m_problemTimer += dt;
    if (m_problemTimer < 0.5) return;
    m_problemTimer = 0.0;
    m_problems.clear();
    if (!m_buildPanel.running() && !m_buildPanel.cancelled() && !m_buildPanel.succeeded()) { // build errors stay until the next build passes
        int shown = 0;
        for (const BuildDiagnostic& diag : m_buildPanel.diagnostics()) {
            if (!diag.error || ++shown > 50) continue;
            Problem problem;
            problem.text = trf("Build: %s(%d) %s", fileName(diag.file).c_str(), diag.line, diag.message.c_str());
            problem.file = diag.file;
            problem.line = diag.line;
            m_problems.push_back(std::move(problem));
        }
    }
    if (m_renderer)
        for (const render::SurfaceProblem& s : m_renderer->surfaceProblems()) {
            Problem problem;
            problem.text = trf("Shader: %s(%d) %s", fileName(s.file).c_str(), s.line, s.message.c_str());
            problem.file = s.file;
            problem.line = s.line;
            problem.notify = true;
            m_problems.push_back(std::move(problem));
        }
    checkSurfaceShaders();
    m_badges.clear();
    m_differsFromDefault.clear();
    for (const Entity& e : m_scene.entities) { // field changes from the kind's defaults
        const reflect::TypeInfo* type = entityType(e);
        if (!type || type->fields.empty()) continue;
        const reflect::TextFields defaults = scene::defaultFields(*type);
        for (const auto& field : e.fields)
            if (std::find(defaults.begin(), defaults.end(), field) == defaults.end()) {
                m_differsFromDefault.insert(e.id);
                break;
            }
    }

    const std::string root = asset::ModelCache::assetsRoot();
    std::set<std::string> seen;
    for (const Entity& e : m_scene.entities) {
        if (e.model.empty()) continue;
        const bool first = seen.insert(e.model).second; // one list line per model, a badge on every object using it
        std::string native = e.model;
        native = nativePath(native);
        if (!fileExists(root + MEALKIT_SEP + native) && !fileExists(e.model)) {
            std::string text = trf("Missing model: %s (%s)", e.model.c_str(), e.name.c_str());
            m_badges[e.id] = {true, text};
            if (first) m_problems.push_back({true, std::move(text), DataPage::Sounds, -1, e.id});
            continue;
        }
    }

    // Required fields: tuning and scene objects
    std::vector<std::string> required;
    if (const reflect::View tuning = m_tuningPanel.tuning(); tuning.type) collectRequired(*tuning.type, tuning.data, "game.tuning: ", required);
    for (std::string& text : required) m_problems.push_back({true, std::move(text), DataPage::Tuning, 0, 0});
    for (const Entity& e : m_scene.entities) {
        const reflect::TypeInfo* type = entityType(e);
        if (!type || type->fields.empty()) continue;
        reflect::Instance instance(*type);
        reflect::fromText(*type, instance.data(), e.fields);
        required.clear();
        collectRequired(*type, instance.data(), e.name + ": ", required);
        for (std::string& text : required) {
            m_badges[e.id] = {true, text};
            m_problems.push_back({true, std::move(text), DataPage::Sounds, -1, e.id});
        }
    }

    required.clear();
    if (m_uiPanel) m_uiPanel->collectBindingProblems(m_mode == Mode::Edit ? nullptr : m_gameUi, required);
    for (const std::string& text : required) m_problems.push_back({false, trf("UI binding has no field: %s", text.c_str()), DataPage::Sounds, -1, 0});

    readComposition();
    for (const systems::Mistake& mistake : m_composition.mistakes) m_problems.push_back({true, mistake.text, DataPage::Composition, 0, 0});

    const data::TableIndexList& index = rowIndex();
    if (index.empty()) return; // no tables panel, or no tables open
    std::vector<std::pair<int, std::string>> tableProblems;
    m_tables->collectProblems(tableProblems);
    for (auto& [doc, text] : tableProblems) m_problems.push_back({true, std::move(text), DataPage::Table, doc, 0});
    std::vector<std::string> found;
    m_tuningPanel.resolveRows(index, &found);
    for (std::string& text : found) m_problems.push_back({true, std::move(text), DataPage::Tuning, 0, 0});
    for (const Entity& e : m_scene.entities) {
        const reflect::TypeInfo* type = entityType(e);
        if (!type || type->fields.empty() || !m_gameTypes) continue;
        reflect::Instance instance(*type);
        reflect::fromText(*type, instance.data(), e.fields);
        found.clear();
        data::resolveRows(*type, instance.data(), index, &found, fileName(m_scenePath) + " " + e.name + ": ");
        for (std::string& text : found) {
            m_badges[e.id] = {true, text};
            m_problems.push_back({true, std::move(text), DataPage::Sounds, -1, e.id});
        }
    }
}

// Log page: level filters, search and the lines. What is wrong right now reaches the lines too (logNewProblems), so the Warnings
// and Errors filters cover it
void Editor::drawLogPage() {
    m_logPanel.drawFilters();
    m_logPanel.drawLines();
}

void Editor::logNewProblems() {
    std::set<std::string> now;
    for (const Problem& p : m_problems) {
        now.insert(p.text);
        if (m_problemsLogged.count(p.text)) continue;
        if (p.notify) setStatus(p.text, true);
        if (p.error) MEALKIT_ERROR("%s", p.text.c_str());
        else MEALKIT_WARN("%s", p.text.c_str());
    }
    m_problemsLogged = std::move(now); // fixed and broken again later: logged again
}

void Editor::drawProblems() {
    const f32 row = ImGui::GetTextLineHeightWithSpacing();
    const f32 padding = ImGui::GetFontSize() * 0.3f;
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImGui::GetStyleColorVec4(ImGuiCol_TableRowBgAlt));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(padding, padding));
    const bool open = ImGui::BeginChild("##problems", ImVec2(0.0f, row * std::min<f32>(static_cast<f32>(m_problems.size()), 5.0f) + padding * 2.0f), ImGuiChildFlags_AlwaysUseWindowPadding | ImGuiChildFlags_ResizeY);
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
    if (open) {
        for (size_t i = 0; i < m_problems.size(); ++i) {
            const Problem& p = m_problems[i];
            ImGui::PushID(static_cast<int>(i));
            ImGui::PushStyleColor(ImGuiCol_Text, p.error ? color::kDanger : color::kWarning);
            const bool clicked = ImGui::Selectable((std::string(p.error ? icon::kError : icon::kWarning) + "  " + p.text).c_str());
            ImGui::PopStyleColor();
            if (clicked) { // copied first: opening a page must not depend on the list staying the same
                const u32 entity = p.entity;
                const DataPage page = p.page;
                const int doc = p.doc;
                if (!p.file.empty()) {
                    const bool absolute = isAbsolutePath(p.file) || p.file[0] == '\\';
                    openInCodeEditor(m_buildPanel.codeEditor(), absolute ? p.file : m_buildPanel.projectDirectory() + MEALKIT_SEP + p.file, p.line);
                } else if (entity != 0) {
                    m_selected = entity; // the object is fixed in MkRender
                } else if (doc >= 0) {
                    openDataPage(page, doc);
                }
            }
            ImGui::PopID();
        }
    }
    ImGui::EndChild();
}

} // namespace mealkit::editor
