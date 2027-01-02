#include <mkkit/AssetDrag.h>
#include <mkkit/Dialogs.h>
#include <mkkit/Style.h>
#include "mealkit/editor/RecoveryWork.h"
#include "mealkit/editor/StartScene.h"
#include "mealkit/editor/app/Editor.h"
#include "../assets/FileImport.h"
#include "mealkit/editor/app/Look.h"
#include "mealkit/editor/builds/SharedBuild.h"
#include "mealkit/editor/app/EditorColors.h"
#include "mealkit/core/Composition.h"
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
#include "mealkit/editor/app/EditorShared.h"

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
#include <ImGuizmo.h>

// Editor lifetime, per-frame update, play mode and project modules
namespace mealkit::editor {
namespace {

using scene::Entity;

} // namespace

// Path relative to root ('/' separated) if the file is inside the root folder, empty string if outside
std::string relativeTo(const std::string& root, const std::string& path) {
    auto lower = [](std::string s) {
        std::transform(s.begin(), s.end(), s.begin(),
                       [](char c) { return static_cast<char>(std::tolower(static_cast<unsigned char>(c))); });
        return s;
    };
    const std::string prefix = root + MEALKIT_SEP;
    if (lower(path).rfind(lower(prefix), 0) != 0) return {};
    std::string relative = path.substr(prefix.size());
    std::replace(relative.begin(), relative.end(), '\\', '/');
    return relative;
}

u32 Editor::pictureIndex(const std::string& image) const { return m_sprites ? m_sprites->get(image).index : ~0u; }

void Editor::setFeedback(feedback::Player* player) {
    m_feedback = player;
    if (player) player->setDecalTextures([this](const std::string& image) { return m_sprites->get(image).index; }); // pictures of particles too
}

bool Editor::init(Window& window, render::Renderer& renderer, const std::string& scenePath, asset::ModelCache& models) {
    buildCommands();
    m_prefs = loadPreferences();
    m_cameraSpeed = m_prefs.cameraSpeed;
    colorPickerSize() = m_prefs.colorPickerSize;
    m_window = &window;
    m_fileImport = std::make_shared<FileImport>();
    m_renderer = &renderer;
    m_sprites = std::make_unique<render::SpriteTextures>(renderer);
    m_models = &models;
    const std::string iconFont = m_engineDirectory + MEALKIT_SEP "third_party" MEALKIT_SEP "fluent-icons" MEALKIT_SEP "FluentSystemIcons-Regular.ttf";
    if (!m_imgui.init(window, renderer, executableDirectory() + MEALKIT_SEP "mealkit_editor.ini", iconFont)) {
        MEALKIT_ERROR("Editor UI initialization failed");
        return false;
    }
    const StartScene start = openStartScene(scenePath, [&](const std::string& path) { return loadScene(path); });
    if (start == StartScene::Broken) {
        m_scene = scene::makeDefault();
        m_scenePath.clear(); // don't overwrite a broken file
    } else if (start == StartScene::Missing) {
        // Said, not replaced: nothing is written, and the file is read as soon as it is back (hot reload)
        m_scene = scene::makeDefault();
        m_scenePath = scenePath;
        m_sceneTime = 0;
        MEALKIT_ERROR("Scene file is missing: %s", scenePath.c_str());
        showMessage(trf("The scene file is missing:\n%s\n\nThe viewport shows a placeholder until the file is back. Choose another start scene in Project Settings, or restore it.",
                        scenePath.c_str()));
    }
    return true;
}

std::string Editor::missingSceneRefusal() const {
    return missingScene(m_scenePath) ? trf("The scene file is missing: %s", m_scenePath.c_str()) : std::string();
}

void Editor::shutdown() {
    // Only a clean end with the user's word on every change removes what was kept (a recovery not applied yet stays too)
    if (mayRemoveRecovery(!m_recovered.empty(), m_discarded, anyUnsaved())) m_recovery.close();
    if (!m_automated) {
        if (m_window) {
            m_prefs.window = m_window->placement();
            savePreferences(m_prefs);
        }
        savePanelState();
    }
    m_imgui.shutdown();
}

// Which panels are open, next to the project's layout.ini. ImGui saves where windows are docked but not these flags: a closed flag removes the tab
void Editor::loadPanelState() {
    m_watches.clear();
    std::string text;
    if (m_automated || m_panelStatePath.empty() || !readTextFile(m_panelStatePath, text)) return;
    const std::pair<const char*, bool*> panels[] = {{"scene", &m_sceneOpen}, {"assets", &m_assetsOpen},
                                                    {"data", &m_dataOpen},   {"modules", &m_modulesOpen},
                                                    {"console", &m_consoleOpen}, {"buildOutput", &m_buildOutputOpen}, {"profiler", &m_profilerOpen}, {"simState", &m_simStateOpen},
                                                    {"memory", &m_memoryOpen}, {"soundMonitor", &m_soundMonitorOpen}, {"tests", &m_testsOpen}, {"balance", &m_balanceOpen}, {"cost", &m_costOpen}};
    bool oldDebug = false; // "debug 1" from before the [Debug] window was split: its log page is the console
    size_t start = 0;
    for (size_t end = text.find('\n'); end != std::string::npos; start = end + 1, end = text.find('\n', start)) {
        const std::string line = text.substr(start, end - start);
        const size_t space = line.find(' ');
        if (space == std::string::npos) continue;
        const std::string key = line.substr(0, space);
        const int value = std::atoi(line.c_str() + space + 1);
        for (const auto& [name, flag] : panels)
            if (key == name) *flag = value != 0;
        if (key == "debug") oldDebug = value != 0;
        if (key == "buildProfile") m_buildPanel.setActiveProfileId(line.substr(space + 1));
        if (key == "watch") m_watches.push_back(line.substr(space + 1));
        if (key == "moduleWindow") openModuleWindow(line.substr(space + 1), 0);
        if (key == "previewPage" && value >= 0 && value <= static_cast<int>(PreviewPage::Cutscene)) m_previewPage = static_cast<PreviewPage>(value);
    }
    if (oldDebug) m_consoleOpen = true;
}

void Editor::savePanelState() const {
    if (m_panelStatePath.empty()) return;
    std::string text;
    const auto add = [&text](const char* name, int value) { text += std::string(name) + " " + std::to_string(value) + "\n"; };
    add("scene", m_sceneOpen);
    add("assets", m_assetsOpen);
    add("data", m_dataOpen);
    add("modules", m_modulesOpen);
    add("console", m_consoleOpen);
    add("buildOutput", m_buildOutputOpen);
    add("profiler", m_profilerOpen);
    add("simState", m_simStateOpen);
    add("memory", m_memoryOpen);
    add("soundMonitor", m_soundMonitorOpen);
    add("tests", m_testsOpen);
    add("balance", m_balanceOpen);
    add("cost", m_costOpen);
    add("previewPage", static_cast<int>(m_previewPage));
    if (!m_buildPanel.activeProfileId().empty()) text += "buildProfile " + m_buildPanel.activeProfileId() + "\n";
    for (const std::string& w : m_watches) text += "watch " + w + "\n";
    for (const OpenModuleWindow& w : m_openModuleWindows) text += "moduleWindow " + w.key + "\n";
    writeTextFile(m_panelStatePath, text);
}

void Editor::followLook() {
    if (updateLook(*m_window)) m_compactApplied = false;
}

// An asset dragged here from another tool of the suite: into the field under the mouse when it takes that file, else it is shown in [Assets]
void Editor::takeToolDrop() {
    const bool inside = ImGui::IsMousePosValid();
    if (inside && !m_mouseInside) mkkit::expectAssetDrop();
    m_mouseInside = inside;
    std::string& dropped = droppedAsset();
    if (!dropped.empty()) { // last frame's: no field took it
        m_assetsOpen = true;
        m_assetSelected = std::exchange(dropped, std::string());
        m_inspect = Inspect::Asset;
    }
    for (std::string file : mkkit::takeAssetDrop()) {
        std::replace(file.begin(), file.end(), '/', MEALKIT_SEP[0]);
        dropped = relativeTo(asset::ModelCache::assetsRoot(), file);
        if (dropped.empty()) setStatus(trf("%s is not in this project", fileName(file).c_str()), true);
    }
}

void Editor::update(f64 dt) {
    m_animTime += dt;
    MEALKIT_ZONE("Editor UI");
    if (followLanguage()) MEALKIT_INFO("Language changed by another suite program: %s", currentLanguage());
    mem::endFrame(); // the previous frame is drawn, so its frame arena allocations are done
    m_time += dt;
    if (m_perf.update(dt, {m_renderer})) {
        if (m_live.listening("stats")) m_live.publish("stats", m_perf.json());
        game::FrameSample sample = m_perf.sample();
        if (m_mode == Mode::Play) { // simulation/network belong to the play session
            const game::FrameSample& p = m_playSample;
            sample.hasGame = p.hasGame;
            sample.simMsPerTick = p.simMsPerTick;
            sample.tick = p.tick;
            sample.hasSession = p.hasSession;
            sample.sentBytesPerSec = p.sentBytesPerSec;
            sample.recvBytesPerSec = p.recvBytesPerSec;
            sample.rttMs = p.rttMs;
        }
        m_perfPanel.push(sample);
    }

    m_live.update();
    if (m_tables && !m_coeditWired) {
        m_tables->setCoedit(&m_coedit);
        m_tuningPanel.setCoedit(&m_coedit);
        m_coeditFan.a = m_tables;
        m_coeditFan.b = &m_tuningPanel;
        m_coeditWired = true;
    }
    if (m_coeditWired && (m_coeditAutoHost > 0 || !m_coeditAutoJoin.empty())) { // --coedit-host / --coedit-join
        std::string error;
        const bool ok = m_coeditAutoHost > 0 ? m_coedit.host(static_cast<uint16_t>(m_coeditAutoHost), false, {}, error) : m_coedit.join(m_coeditAutoJoin, {}, error);
        std::printf("COEDIT %s %s\n", ok ? "ready" : "failed", error.c_str());
        std::fflush(stdout);
        m_coeditAutoHost = 0;
        m_coeditAutoJoin.clear();
    }
    if (m_coedit.mode() != TableCoeditHub::Mode::Off) m_coedit.poll(&m_coeditFan);
    if (m_coeditWired) m_coeditFan.coeditUpdate(); // also when the session just ended: the panels let go of it
    for (std::string note = m_coedit.takeNotice(); !note.empty(); note = m_coedit.takeNotice()) setStatus(note);
    updateHotReload(dt);

    if (!m_layoutLoad.empty()) { // only between frames
        m_dock.reset();
        ImGui::LoadIniSettingsFromDisk(m_layoutLoad.c_str());
        m_layoutLoad.clear();
    }
    followLook();
    m_imgui.newFrame([this] { runTestInput(); });
    mkkit::updateAssetDrag();
    takeToolDrop();
    takeFileDrops();
    ImGuizmo::BeginFrame();

    if (m_prefs.compact != m_compactApplied) { // spacing from the normal style, so turning it off restores it exactly
        ImGuiStyle& style = ImGui::GetStyle();
        const f32 scale = m_prefs.compact ? 0.5f : 2.0f;
        style.FramePadding.y *= scale;
        style.ItemSpacing.y *= scale;
        style.CellPadding.y *= scale;
        m_compactApplied = m_prefs.compact;
    }
    if (colorPickerSize() != m_prefs.colorPickerSize && !ImGui::IsMouseDown(ImGuiMouseButton_Left)) { // after the drag ends
        m_prefs.colorPickerSize = colorPickerSize();
        savePreferences(m_prefs);
    }
    m_buildPanel.setCodeEditor(m_prefs.externalEditor);
    m_logPanel.setCodeEditor(m_prefs.externalEditor);
    if (m_selected != m_multiOwner) {
        m_multi.clear();
        m_multiOwner = m_selected;
    }
    drawMenuBar();
    nextHintFrame();
    drawStatusBar();

    const ImGuiID dockId = ImGui::GetID("MealKitDockSpace");
    if (m_layoutReset || !ImGui::DockBuilderGetNode(dockId)) {
        m_dock.reset();
        setupDefaultLayout(dockId, m_layoutPreset);
        m_layoutReset = false;
    }
    const ImGuiDockNodeFlags dockFlags = m_dock.begin(dockId); // a maximized panel (MkKit Dock.h): this dock space keeps its panels but shows none
    {
        // Own host window, not DockSpaceOverViewport: with the passthrough flag ImGui fills an occupied center node, which would cover the 3D picture
        const ImGuiViewport* main = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(main->WorkPos);
        ImGui::SetNextWindowSize(main->WorkSize);
        ImGui::SetNextWindowViewport(main->ID);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
        ImGui::Begin("##DockHost", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoBringToFrontOnFocus |
                                                ImGuiWindowFlags_NoNavFocus | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoSavedSettings);
        ImGui::PopStyleVar(2);
        // The gaps between docked panels are painted in WindowBg: make them the dark gutter so panels read as separate without lines
        ImGui::PushStyleColor(ImGuiCol_WindowBg, ImGui::GetStyleColorVec4(ImGuiCol_MenuBarBg));
        ImGui::DockSpace(dockId, ImVec2(0.0f, 0.0f), dockFlags);
        ImGui::PopStyleColor();
        ImGui::End();
    }
    m_dock.end();
    drawSceneWindow(dockId);
    drawUiWorkspace();
    if (m_textEditor.openCount() > 0) // a tab beside the viewport, like [UI], the first time
        if (const ImGuiWindow* scene = ImGui::FindWindowByName(kSceneWindow); scene && scene->DockId)
            ImGui::SetNextWindowDockID(scene->DockId, ImGuiCond_FirstUseEver);
    m_textEditor.draw(m_buildPanel.codeEditor());

    if (m_sceneOpen) updateCamera(dt);
    const f32 aspect = m_viewport.width / std::max(m_viewport.height, 1.0f);
    m_proj = projection(aspect);
    m_view = lookAtLH(m_cameraPos, m_cameraPos + cameraForward(), {0, 1, 0});
    updateCameraPreview(dt, aspect); // looking through a virtual camera / cutscene: replaces m_view and m_proj

    const bool editing = m_mode == Mode::Edit;
    drawDataHub(dt, editing);
    drawDebugWindow(DebugPage::Log, std::string(tr("Console")) + "###Console", &m_consoleOpen, &m_consoleFront);
    drawDebugWindow(DebugPage::Build, std::string() + (m_buildPanel.running() ? std::string(tr("Build Output")) + " ..." : std::string(tr("Build Output"))) + "###BuildOutput", &m_buildOutputOpen, &m_buildOutputFront);
    drawDebugWindow(DebugPage::Performance, std::string() + tr("Profiler") + "###Profiler", &m_profilerOpen, &m_profilerFront);
    drawDebugWindow(DebugPage::Memory, std::string() + tr("Memory") + "###Memory", &m_memoryOpen, &m_memoryFront);
    if (m_audio && projectHas("audio"))
        drawDebugWindow(DebugPage::Sound, std::string() + tr("Sound Monitor") + "###SoundMonitor", &m_soundMonitorOpen, &m_soundMonitorFront);
    if (projectHas("sim")) drawDebugWindow(DebugPage::State, std::string() + tr("Simulation State") + "###SimState", &m_simStateOpen, &m_simStateFront);
    const u32 failedTests = m_testsPanel.failedCount();
    drawDebugWindow(DebugPage::Tests, std::string() + (failedTests ? trf("Tests (%u failed)", failedTests) : std::string(tr("Tests"))) + "###Tests", &m_testsOpen, &m_testsFront);
    drawDebugWindow(DebugPage::Balance, std::string() + tr("Balance") + "###Balance", &m_balanceOpen, &m_balanceFront);
    drawDebugWindow(DebugPage::Cost, std::string() + tr("Cost") + "###Cost", &m_costOpen, &m_costFront);
    drawPreviewHub();
    // Editing the sound event table (view-only) saves it so changes are heard immediately (audio rereads the file)
    m_viewTableDirty |= m_tables && m_tables->takeViewTableChanged();
    m_viewTableTimer += dt;
    if (m_viewTableDirty && m_viewTableTimer >= 0.3) {
        std::string status;
        m_tables->saveAll(&status);
        m_viewTableDirty = false;
        m_viewTableTimer = 0.0;
    }
    updateLiveRules(dt);
    updateProblems(dt);
    logNewProblems();
    m_testsPanel.poll(m_project, dt);
    m_balancePanel.poll(m_project);
    pollNavMeshBake();
    m_costPanel.poll(m_project);
    updateStateGraphs();
    m_modulesPanel.update();
    drawSettingsHub();
    m_modulesPanel.draw(m_project, m_engineDirectory, m_mode == Mode::Edit, &m_modulesOpen);
    if (const std::string key = m_modulesPanel.takeOpenWindow(); !key.empty()) openModuleWindow(key);
    drawModuleWindows(dt);
    // Module sim/ and view/ are game code: adding or changing them rebuilds the game DLL
    if (m_modulesPanel.takeKitAdded()) compositionFilesChanged();
    if (m_modulesPanel.takeChanged()) {
        readProjectModules(); // menus and pages follow the new selection
        startBuild(BuildKind::GameCode);
    }
    closePanelsOfMissingModules();
    pollBuild();
    pollLayoutCheck();
    drawBuildLog();
    updateCodeStale(dt);
    if (m_buildSettingsOpen) drawBuildProfiles();
    takePanelStatus();
    drawNotices();
    drawAssetBrowser();
    drawAssetRename();
    drawQuitQuestion();
    drawPlayFrame();
    drawEmptyViewport();
    if (ImGui::IsKeyPressed(ImGuiKey_F11, false) && rhi::gpuCaptureTool()) captureGpuFrame(); // both edit and play

    runShortcuts();
    drawCommandPalette();
    if (editing && !m_sceneVisible) {
        // Another tab covers the scene view: no gizmo, toolbar or picking
    } else if (editing) {
        drawViewportToolbar(); // read-only preview: camera, view modes; the scene is edited in MkRender
        drawPixelInspector();
    } else if (ImGui::IsKeyPressed(ImGuiKey_F5, false)) { // F5 (Shift+F5 too) stops; Esc belongs to the game (pause menus)
        m_stopRequest = true;
    } else if (m_simDebug && m_canPause) {
        if (ImGui::IsKeyPressed(ImGuiKey_F6, false)) m_simDebug->setPaused(!m_simDebug->timeline().paused);
        if (ImGui::IsKeyPressed(ImGuiKey_F7)) m_simDebug->stepOnce();
    }
    reportSimProblems();

    drawPopups();
    updateRecovery();
    drawEngineRestartPrompt();
    updateTitle();
}

void Editor::setSimDebug(game::SimDebug* debug, bool canPause) {
    if (!debug) m_shadowReported = m_replayReported = false;
    m_simDebug = debug;
    m_canPause = canPause;
}

// Menu bar during play: pause, single tick, timeline (recorded range), shadow simulation status
void Editor::drawPlayControls() {
    if (!m_simDebug) return;
    const game::Timeline t = m_simDebug->timeline();
    ImGui::TextDisabled("|");
    if (m_canPause) {
        if (iconButton(t.paused ? icon::kPlay : icon::kPause, t.paused ? tr("Resume (F6)") : tr("Pause (F6)"))) m_simDebug->setPaused(!t.paused);
        ImGui::BeginDisabled(!t.paused);
        if (iconButton(icon::kStep, tr("Step (F7)"))) m_simDebug->stepOnce();
        ImGui::EndDisabled();
        // The same setting as in the play options: turned on during play, rewinding reaches back to this tick
        if (iconButton(icon::kHistory, t.recording ? tr("Stop recording for rewind") : tr("Record for rewind (from this tick on)"), t.recording)) {
            m_simDebug->setRecording(!t.recording);
            m_prefs.playRewind = !t.recording;
            savePreferences(m_prefs);
        }
    }
    if (m_canPause && !t.recording) ImGui::TextDisabled(tr("Tick %d"), static_cast<int>(t.live));
    if (t.recording && m_canPause) {
        ImGui::BeginDisabled(!t.paused);
        int view = static_cast<int>(t.view);
        // The timeline gives way so [Save Scenario] and the shadow status stay on the bar in a narrow window
        const ImGuiStyle& style = ImGui::GetStyle();
        const f32 font = ImGui::GetFontSize();
        const f32 after = ImGui::GetFrameHeight() + style.ItemSpacing.x * 2.0f +
                          (m_simDebug->shadow().enabled ? font * 10.0f : 0.0f);
        ImGui::SetNextItemWidth(std::clamp(ImGui::GetWindowWidth() - ImGui::GetCursorPosX() - after, font * 4.0f, font * 14.0f));
        if (ImGui::SliderInt("##timeline", &view, static_cast<int>(t.first), static_cast<int>(t.live),
                             t.viewingPast ? tr("Past tick %d") : tr("Tick %d")))
            m_simDebug->seek(static_cast<u32>(view));
        ImGui::EndDisabled();
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
            ImGui::SetTooltip(
                tr("Drag while paused to rewind to that tick (ticks %u-%u, record %.1f MB).\nResume returns to the present."),
                t.first, t.live, static_cast<f64>(t.memoryBytes) / (1024.0 * 1024.0));
    }
    // Solo play writes the input recording as it goes (user folder replays/current.rec): it becomes a scenario test
    const bool canSaveScenario = !t.viewingPast && m_stateView.type && m_stateView.data && t.live > 0 &&
                                 fileExists(game::replayRecordingPath(game::userFolder(m_project.settings)));
    ImGui::BeginDisabled(!canSaveScenario);
    if (iconButton(icon::kSave, iconTip(tr("Save Scenario"), tr("Saves the inputs so far and the current state values as a scenario test in tests/ "
                                                                "(solo play with replays kept, not while viewing the past).\n"
                                                                "Keep the checks that state the rule and delete the rest.")).c_str())) saveScenario(t.live - 1);
    ImGui::EndDisabled();
    const game::ShadowStatus& shadow = m_simDebug->shadow();
    if (shadow.enabled) {
        if (shadow.desynced)
            ImGui::TextColored(color::kDanger, tr("Shadow: diverged at tick %u"), shadow.tick);
        else ImGui::TextColored(color::kGood, "%s", tr("Shadow: in sync"));
    }
}

void Editor::reportSimProblems() {
    if (!m_simDebug) return;
    const game::ShadowStatus& shadow = m_simDebug->shadow();
    if (shadow.desynced && !m_shadowReported) {
        m_shadowReported = true;
        std::string text = trf("The shadow simulation diverged at tick %u. Same inputs gave different results "
                               "(uninitialized values, global state, pointer order, reading real time, ...).",
                               shadow.tick) +
                           "\n\n";
        if (shadow.diff.empty()) text += tr("State fields match; only the physics state differs.");
        for (const std::string& line : shadow.diff) text += line + "\n";
        text += std::string("\n") + tr("The simulation stopped at that tick. See the values in the [State] panel.");
        showMessage(text);
    }
    if (!m_simDebug->replayError().empty() && !m_replayReported) {
        m_replayReported = true;
        showMessage(m_simDebug->replayError());
    }
}

void Editor::focusPanel(const char* window) {
    m_focusPanel = window;
    m_focusFrames = 3; // focus doesn't take on the first frame when the docking node doesn't exist yet, so request it for a few frames
}

// The MkUI Designer from the [Tools] list (the tool whose manifest opens .ui), with the project and optionally one screen
bool Editor::openInDesigner(const std::string& uiFile) {
    for (const ToolInfo& t : m_tools)
        if (t.problem == ToolInfo::Problem::None && std::find(t.opens.begin(), t.opens.end(), ".ui") != t.opens.end())
            return launchTool(t, m_project.directory, uiFile);
    return false;
}

static const ToolInfo* findSceneTool(const std::vector<ToolInfo>& tools) {
    for (const ToolInfo& t : tools)
        if (t.problem == ToolInfo::Problem::None && std::find(t.opens.begin(), t.opens.end(), ".scene") != t.opens.end()) return &t;
    return nullptr;
}

bool Editor::hasSceneTool() const { return findSceneTool(m_tools) != nullptr; }

bool Editor::openInSceneTool(const std::string& sceneFile) {
    const ToolInfo* t = findSceneTool(m_tools);
    return t && launchTool(*t, m_project.directory, sceneFile);
}

bool Editor::openSceneInMkRender() {
    const std::string assets = m_project.directory + MEALKIT_SEP "assets" MEALKIT_SEP;
    return openInSceneTool(m_scenePath.rfind(assets, 0) == 0 ? m_scenePath.substr(assets.size()) : m_scenePath);
}

void Editor::focusPanelNow() {
    ImGui::SetNextWindowFocus();
    if (--m_focusFrames <= 0) m_focusPanel = nullptr;
}

// Asset hot reload: rereads models exported by external tools (Blender etc.) and scenes edited outside. Not done during play
// (a model's collision hull touches the simulation, so changing it mid-match would split peers). Changes are read when play ends
void Editor::updateHotReload(f64 dt) {
    constexpr f64 kHotReloadSeconds = 0.5; // interval for checking file times
    m_hotReloadTimer -= dt;
    if (m_hotReloadTimer > 0.0) return;
    m_hotReloadTimer = kHotReloadSeconds;
    m_tuningPanel.reloadChanged(m_mode == Mode::Edit); // view.tuning also during play: it is outside the simulation
    if (m_mode != Mode::Edit) return;

    // Lighting model/toon ramp changed in the project settings window, and ramp images edited outside
    applyRenderStyle(m_project.settings);

    // Per-kind cull sizes changed in the project settings window (saving changes m_project)
    asset::ModelKindSettings kinds[asset::kModelKindCount];
    game::modelKindSettings(m_project.settings, kinds);
    m_models->setKindSettings(kinds);
    m_models->setProbeLimit(m_project.settings.probeMaxCount);

    for (const std::string& path : m_models->reloadChanged()) {
        MEALKIT_INFO("Hot reload: model %s", path.c_str());
        setStatus(trf("Reloaded model: %s", path.c_str()));
    }

    if (m_scenePath.empty()) return;
    const unsigned long long time = fileWriteTime(m_scenePath);
    if (time == m_sceneTime || time == 0) return;
    const u32 selected = m_selected;
    if (loadScene(m_scenePath)) {
        if (m_scene.find(selected)) m_selected = selected; // keep the selection if the same id exists
        MEALKIT_INFO("Hot reload: scene %s", m_scenePath.c_str());
        setStatus(trf("Reloaded scene: %s", fileName(m_scenePath).c_str()));
    }
}

void Editor::drawCoeditMenu() {
    if (!ImGui::BeginMenu(tr("Table Co-edit"), m_tables != nullptr)) return;
    if (m_coedit.mode() == TableCoeditHub::Mode::Off) {
        std::string error;
        if (ImGui::MenuItem(tr("Host on This Computer"))) {
            if (!m_coedit.host(7777, false, {}, error)) setStatus(error, true);
            else setStatus(trf("Table co-edit: hosting on port %d", m_coedit.port()));
        }
        if (ImGui::MenuItem(tr("Host for the Network (LAN)"))) {
            if (!m_coedit.host(7777, true, {}, error)) setStatus(error, true);
            else setStatus(trf("Table co-edit: hosting on port %d, token %s", m_coedit.port(), m_coedit.token().c_str()));
        }
        if (ImGui::MenuItem(tr("Join..."))) m_coeditJoinOpen = true;
    } else {
        ImGui::TextDisabled("%s", m_coedit.mode() == TableCoeditHub::Mode::Host
                                      ? trf("Hosting :%d, %zu editor(s)", m_coedit.port(), m_coedit.participants()).c_str()
                                      : (m_coedit.reconnecting() ? tr("Connecting again...") : trf("Joined, %zu editor(s)", m_coedit.participants()).c_str()));
        if (m_coedit.mode() == TableCoeditHub::Mode::Host && m_coedit.lan()) ImGui::TextDisabled("%s", trf("Token: %s", m_coedit.token().c_str()).c_str());
        if (ImGui::MenuItem(tr("Leave"))) {
            m_coedit.stop();
            m_tables->setCoedit(&m_coedit);
            m_tuningPanel.setCoedit(&m_coedit);
            setStatus(tr("Table co-edit ended"));
        }
    }
    ImGui::EndMenu();
}

void Editor::drawCoeditJoin() {
    if (m_coeditJoinOpen) {
        ImGui::OpenPopup(trl("Join Table Co-edit###coeditJoin"));
        m_coeditJoinOpen = false;
    }
    if (!ImGui::BeginPopupModal(trl("Join Table Co-edit###coeditJoin"), nullptr, ImGuiWindowFlags_AlwaysAutoResize)) return;
    ImGui::InputText(tr("Host (address:port)"), m_coeditAddress, sizeof(m_coeditAddress));
    ImGui::InputText(tr("Token (LAN)"), m_coeditToken, sizeof(m_coeditToken));
    bool close = false;
    if (ImGui::Button(tr("Join"), ImVec2(120, 0))) {
        std::string error;
        if (m_coedit.join(m_coeditAddress, m_coeditToken, error)) setStatus(tr("Table co-edit: joined"));
        else setStatus(error, true);
        close = true;
    }
    ImGui::SameLine();
    if (ImGui::Button(tr("Cancel"), ImVec2(120, 0))) close = true;
    if (close) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

void Editor::drawPopups() {
    drawCoeditJoin();
    drawFileImport();
    if (!m_message.empty() && !ImGui::IsPopupOpen(trl("Notice###Message"))) ImGui::OpenPopup(trl("Notice###Message"));
    if (ImGui::BeginPopupModal(trl("Notice###Message"), nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        selectableText("##text", m_message, ImGui::GetFontSize() * 36.0f);
        if (ImGui::Button(tr("OK"), ImVec2(120, 0)) || ImGui::IsKeyPressed(ImGuiKey_Enter)) {
            m_message.clear();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    if (m_playChanges > 0 && m_message.empty() && !ImGui::IsPopupOpen(trl("Play Changes###PlayChanges"))) ImGui::OpenPopup(trl("Play Changes###PlayChanges"));
    if (ImGui::BeginPopupModal(trl("Play Changes###PlayChanges"), nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        selectableText("##count", trf("Values changed during play: %d", m_playChanges), ImGui::GetFontSize() * 36.0f);
        selectableText("##help", tr("Save keeps them in the files. Revert puts the values back as they were when play started. Keep leaves them unsaved."), ImGui::GetFontSize() * 36.0f, true);
        bool done = false;
        if (ImGui::Button(tr("Save"), ImVec2(120, 0))) {
            m_tuningPanel.saveDirty();
            done = true;
        }
        ImGui::SameLine();
        if (ImGui::Button(tr("Revert"), ImVec2(120, 0))) {
            m_tuningPanel.revertPlayChanges();
            done = true;
        }
        ImGui::SameLine();
        if (ImGui::Button(tr("Keep"), ImVec2(120, 0))) done = true;
        if (done) {
            m_playChanges = 0;
            m_tuningPanel.endPlay();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    if (m_upgradeOffer && m_message.empty() && !ImGui::IsPopupOpen(trl("Project Upgrade###Upgrade")))
        ImGui::OpenPopup(trl("Project Upgrade###Upgrade"));
    if (ImGui::BeginPopupModal(trl("Project Upgrade###Upgrade"), nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        const f32 width = ImGui::GetFontSize() * 40.0f;
        selectableText("##made", trf("This project's build files were made from the engine %s template (engine is now %s).",
                                     m_project.settings.engineVersion.empty() ? tr("0.3 or older") : m_project.settings.engineVersion.c_str(),
                                     kEngineVersion), width);
        selectableText("##replace", tr("Replace the template files (build.bat, CMakeLists.txt, CLAUDE.md, .vscode, .clang-format, ...) with the new version?"), width);
        selectableText("##kept", tr("Files you edited are not overwritten; the new content is left as <file>.new. Old files are backed up in .upgrade_backup."), width, true);
        selectableText("##code", tr("source/ and assets/ are unchanged. If the game code no longer fits the engine API, fix it using the build log."), width, true);
        if (ImGui::Button(tr("Upgrade"), ImVec2(140, 0))) {
            m_upgradeRequested = true;
            m_upgradeOffer = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button(tr("Later"), ImVec2(140, 0))) {
            m_upgradeOffer = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    if (m_upgradeRequested && !m_buildPanel.running()) {
        m_upgradeRequested = false;
        startBuild(BuildKind::Upgrade);
    }

}

void Editor::captureGpuFrame() {
    if (rhi::captureNextGpuFrame()) setStatus(trf("GPU capture: next frame -> %s", rhi::gpuCaptureFolder().c_str()));
}

void Editor::setMode(Mode mode) {
    m_gameUi = nullptr; // set again by the play session's first update
    if (mode == Mode::Play && m_playFromHere && m_playPlayers == 1) moveSpawnsHere();
    m_playFromHere = false;
    if (mode == Mode::Edit && !m_spawnBackup.empty()) { // play from here: restore spawn points (scene file unchanged)
        for (const auto& [id, world] : m_spawnBackup)
            if (Entity* e = m_scene.find(id)) scene::setWorldTransform(m_scene, *e, world);
        m_spawnBackup.clear();
    }
    const Mode previous = m_mode;
    m_mode = mode;
    m_looking = false;
    m_window->setCursorCaptured(false);
    if (mode == Mode::Edit) m_playStatus.clear();
    if (mode == Mode::Play && previous != Mode::Play) m_tuningPanel.beginPlay();
    if (mode == Mode::Edit && previous == Mode::Play) { // play changes stay: ask what to do with them, nothing reverts by itself
        m_playChanges = m_tuningPanel.playChangeCount();
        if (m_playChanges == 0) m_tuningPanel.endPlay();
    }
    if (mode == Mode::Play) {
        m_logPanel.onPlayStart();
        m_sceneOpen = true; // the game must be seen
        if (projectHas("sim")) openDebugPage(DebugPage::State); // the simulation state takes the inspector's place during play
        m_sceneFrontFrames = m_simStateFront + 2; // outlasts that request so the game view ends up with the keyboard
        if (m_dock.maximized()) m_simStateFront = 0; // focusing a hidden panel brings the whole layout back: the maximized view stays
    } else if (m_dataOpen) {
        m_inspectorFront = 3; // the inspector comes back in front of the simulation state
    }
}

// Temporarily moves all spawn points to the selected object if it's a spawn, otherwise to the floor under the camera (in the camera's view direction)
void Editor::moveSpawnsHere() {
    scene::Transform target;
    const Entity* picked = selected();
    if (picked && picked->is(scene::kTypeSpawn)) {
        target = scene::worldTransform(m_scene, *picked);
    } else {
        f32 t = 0.0f;
        target.position = m_cameraPos;
        if (raycast(m_cameraPos, {0.0f, -1.0f, 0.0f}, &t)) target.position.y -= t;
        else target.position.y = 0.0f;
        target.position.y += 0.1f;
        target.rotation = quatFromAxisAngle({0.0f, 1.0f, 0.0f}, m_cameraYaw);
    }
    m_spawnBackup.clear();
    for (Entity& e : m_scene.entities) {
        if (!e.is(scene::kTypeSpawn)) continue;
        scene::Transform w = scene::worldTransform(m_scene, e);
        m_spawnBackup.emplace_back(e.id, w);
        w.position = target.position;
        w.rotation = target.rotation;
        scene::setWorldTransform(m_scene, e, w);
    }
    if (m_spawnBackup.empty()) setStatus(tr("Play from here: the scene has no spawn points"), true);
}

bool Editor::takePlayRequest() {
    const bool r = m_playRequest;
    m_playRequest = false;
    return r;
}

bool Editor::takeStopRequest() {
    const bool r = m_stopRequest;
    m_stopRequest = false;
    return r;
}

// Only typing in an editor text field takes the keyboard from the game. WantCaptureKeyboard was also true whenever any editor panel had
// focus (keyboard navigation), so after pressing Play or clicking a panel the game got no keys until the game view was clicked
bool Editor::gameKeyboardAllowed() const { return m_mode == Mode::Play && !ImGui::GetIO().WantTextInput; }

bool Editor::gameMouseAllowed() const { return m_mode == Mode::Play && !sceneMouseBlocked(); }

// ---------------------------------------------------------------- Definition data tables ([Tables] panel)

void Editor::saveTablesForPlay() {
    m_textEditor.saveAll(); // the game reads these files when the match starts
    std::string status;
    if (m_tables && m_tables->dirty()) {
        if (m_tables->saveAll(&status)) setStatus(trf("Tables saved for play: %s", status.c_str()));
        else setStatus(status);
    }
    m_rulesWatch.start(m_tableList, m_systems); // what the match starts with; later saves go into it
    m_rulesSaveTimer = m_rulesPollTimer = 0.0;
    m_rulesChanged = false;
}

// Solo play: an edited table is saved as soon as the edit is finished, and saved rule files are put into the match, unless it would refuse them
void Editor::updateLiveRules(f64 dt) {
    if (!playingSolo()) return;
    if (m_tables && m_tables->dirty() && !ImGui::IsAnyItemActive()) {
        m_rulesSaveTimer += dt;
        if (m_rulesSaveTimer >= 0.4) {
            std::string status;
            const bool saved = m_tables->saveAll(&status);
            if (!saved) setStatus(status);
            m_rulesSaveTimer = saved ? 0.0 : -5.0; // a file that can't be written is tried again later
        }
    } else {
        m_rulesSaveTimer = std::min(m_rulesSaveTimer, 0.0);
    }
    m_rulesPollTimer += dt;
    if (m_rulesPollTimer < 0.25) return;
    m_rulesPollTimer = 0.0;
    if (m_rulesWatch.changed().empty()) return;
    readComposition();
    if (m_composition.present && !m_composition.mistakes.empty()) {
        setStatus(trf("Not applied to the match: %s", m_composition.mistakes.front().text.c_str()));
        return;
    }
    m_rulesChanged = true;
}

bool Editor::takeRulesChanged() {
    const bool r = m_rulesChanged;
    m_rulesChanged = false;
    return r;
}

void Editor::rulesReloaded(bool applied, const std::vector<std::string>& errors) {
    if (applied) {
        MEALKIT_INFO("Rules edited during play: applied to the match");
        setStatus(tr("The match goes on with the edited rules."));
    }
    else if (errors.empty()) setStatus(tr("Saved. This game reads its rules when a match starts."));
    else setStatus(trf("Not applied to the match: %s", errors.front().c_str()));
}

// Simulation state during play (shows the state field declarations as is)
void Editor::drawState() {
    if (m_mode != Mode::Play || !m_stateView.type || !m_stateView.data) {
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
        ImGui::TextWrapped("%s", tr("The simulation state (values declared with MEALKIT_FIELD) appears during play."));
        ImGui::PopStyleColor();
        return;
    }
    ImGui::TextDisabled(tr("%s (read-only)"), m_stateView.type->name);
    drawWatches();
    drawStateGraphs();
    if (sectionHeader(tr("All Fields"), ImGuiTreeNodeFlags_DefaultOpen))
        drawFieldsReadOnly(*m_stateView.type, m_stateView.data, [this](const std::string& path) { watchStatePath(path); },
                           [this](const std::string& path) {
                               if (std::find(m_watches.begin(), m_watches.end(), path) == m_watches.end()) m_watches.push_back(path);
                               savePanelState();
                           });
    if (!systems::flowTrace().empty() && ImGui::CollapsingHeader(tr("Flow rows run (newest first)"))) {
        const std::vector<systems::FlowTrace>& trace = systems::flowTrace();
        for (size_t i = trace.size(); i-- > 0;) ImGui::TextWrapped("%u  %s", static_cast<unsigned>(trace[i].tick), trace[i].text.c_str());
    }
}

// [Scene] > Bake Navigation Mesh, for the scene that is open
void Editor::bakeNavMesh() {
    const std::string assets = m_project.directory + MEALKIT_SEP "assets" MEALKIT_SEP;
    std::string scene = m_scenePath.rfind(assets, 0) == 0 ? m_scenePath.substr(assets.size()) : std::string();
    for (char& c : scene)
        if (c == '\\') c = '/';
    std::string status;
    if (scene.empty()) setStatus(tr("The scene isn't in the project's assets folder"), true);
    else if (m_navMeshBaker.run(m_project, scene, status)) setStatus(status.empty() ? tr("Baking the navigation mesh...") : status);
    else setStatus(status, true);
}

void Editor::pollNavMeshBake() {
    std::string status;
    bool failed = false;
    if (!m_navMeshBaker.poll(m_project, status, failed)) return;
    setStatus(status, failed);
    if (!failed) m_showNavMesh = true; // shows what was baked
}

void Editor::updateTitle() {
    std::string title = std::string("MkEditor ") + kEngineVersion + " - ";
    if (!m_project.name().empty()) title += m_project.name() + " - ";
    title += m_scenePath.empty() ? std::string(tr("Untitled")) : fileName(m_scenePath);
    if (m_tuningPanel.dirty()) title += std::string("  (") + tr("Tuning") + " *)";
    if (m_projectPanel.dirty()) title += std::string("  (") + tr("Project Settings") + " *)";
    if (m_mode == Mode::Play) title += std::string("  [") + tr("Playing") + "]";
    if (title != m_title) {
        m_window->setTitle(title.c_str());
        m_title = title;
    }
}

// ---------------------------------------------------------------- Project modules

void Editor::readProjectModules() {
    m_projectModules.clear();
    m_projectAllModules = true;
    if (m_project.directory.empty()) return;
    std::string dir = m_project.directory;
    dir = nativePath(dir);
    std::string samples = m_engineDirectory + MEALKIT_SEP "samples" MEALKIT_SEP;
    samples = nativePath(samples);
    const auto lower = [](std::string s) {
        for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return s;
    };
    if (!m_engineDirectory.empty() && lower(dir + MEALKIT_SEP).rfind(lower(samples), 0) == 0) return; // the engine's samples: every module
    m_projectAllModules = false;
    std::error_code ec;
    const std::string root = m_project.directory + "/modules";
    const std::filesystem::path modules(std::u8string(reinterpret_cast<const char8_t*>(root.data()), root.size()));
    for (std::filesystem::directory_iterator it(modules, ec), end; !ec && it != end; it.increment(ec)) {
        const std::u8string name8 = it->path().filename().u8string();
        const std::string name(reinterpret_cast<const char*>(name8.data()), name8.size());
        std::string text;
        const std::string manifest = root + "/" + name + "/module.txt";
        if (!readTextFile(manifest, text)) continue;
        if (text.find("\ntype engine") == std::string::npos && text.rfind("type engine", 0) != 0) continue;
        m_projectModules.push_back(name);
    }
    MEALKIT_INFO("Project engine modules: %s", m_projectModules.empty() ? "none (kernel only)" : [&] {
        std::string all;
        for (const std::string& m : m_projectModules) all += (all.empty() ? "" : " ") + m;
        return all;
    }().c_str());
}

// Table here, not in EditorCommands.cpp: tools\check_strings.ps1 reads that file's {"..."} pairs as UI text
void Editor::tagCommandModules() {
    // Commands of a window or page that belongs to an engine module: hidden and refused while the project doesn't have that module
    struct ModuleOf {
        const char* command;
        const char* module;
    };
    static constexpr ModuleOf kModuleOf[] = {
        {"Viewport", "scene"},
        {"Assets", "asset"},     {"Inspector", "asset"},         {"Tuning", "data"},     {"Tables", "data"},
        {"Feedback", "feedback"}, {"Effects", "feedback"}, {"Sounds", "audio"},    {"Simulation State", "sim"},
        {"Sound Monitor", "audio"},
    };
    for (mkkit::Command& c : m_commands.all())
        for (const ModuleOf& m : kModuleOf)
            if (std::strcmp(c.name, m.command) == 0) c.available = [this, module = m.module] { return projectHas(module); };
}

bool Editor::projectHas(const char* module) const {
    // A module this editor was built without a panel for counts as missing for its windows, menus and commands
    if ((!m_uiPanel && std::strcmp(module, "ui") == 0) || (!m_soundPanel && std::strcmp(module, "audio") == 0) ||
        (!m_feedbackPanel && std::strcmp(module, "feedback") == 0))
        return false;
    if (m_projectAllModules) return true;
    return std::find(m_projectModules.begin(), m_projectModules.end(), module) != m_projectModules.end();
}

void Editor::closePanelsOfMissingModules() {
    if (m_projectAllModules) return;
    if (!projectHas("scene")) m_sceneOpen = false;
    if (!projectHas("asset")) m_assetsOpen = false;
    if (!projectHas("data") && !projectHas("asset")) m_dataOpen = false;
    if (!projectHas("render")) m_previewOpen = false;
    if (!projectHas("ui")) m_uiWorkspaceOpen = false;
}

void Editor::saveAll() {
    m_tuningPanel.saveDirty();
    if (m_projectPanel.dirty()) m_projectPanel.save(m_project);
    std::string status;
    if (m_tables && m_tables->dirty()) m_tables->saveAll(&status);
}

void Editor::requestQuit() {
    // Automated runs have nobody to answer
    if (anyUnsaved() && !m_automated) m_quitAsked = true;
    else m_quit = true;
}

void Editor::drawQuitQuestion() {
    if (!m_quitAsked) return;
    std::vector<std::string> files;
    for (int i = 0; i < 2; ++i)
        if (m_tuningPanel.docDirty(i)) files.push_back(i == 0 ? "game.tuning" : "view.tuning");
    for (int i = 0; m_tables && i < m_tables->docCount(); ++i)
        if (m_tables->docDirty(i)) files.push_back(m_tables->docName(i));
    if (m_projectPanel.dirty()) files.push_back(tr("Project Settings"));
    for (std::string& label : m_textEditor.dirtyLabels()) files.push_back(std::move(label));
    switch (mkkit::unsavedDialog(files, true)) {
    case mkkit::UnsavedAnswer::Save:
        saveAll();
        m_textEditor.saveAll();
        m_quitAsked = false;
        m_quit = !anyUnsaved(); // one that couldn't be written: the editor stays and its notice says why
        break;
    case mkkit::UnsavedAnswer::Discard: m_quit = m_discarded = true; break;
    case mkkit::UnsavedAnswer::Cancel: m_quitAsked = false; break;
    case mkkit::UnsavedAnswer::None: break;
    }
}

void Editor::takePanelStatus() {
    for (std::string status : {m_tuningPanel.takeStatus(), m_projectPanel.takeStatus(), m_modulesPanel.takeStatus()})
        if (!status.empty()) setStatus(status);
    if (std::string status = m_buildPanel.takeStatus(); !status.empty())
        setStatus(status, !m_buildPanel.running() && !m_buildPanel.succeeded(), NoticeOpen::BuildLog);
}

void Editor::applyRenderStyle(const game::ProjectSettings& settings) {
    if (!m_renderer) return;
    game::applyRenderStyle(settings, *m_renderer, m_renderStyle);
    if (m_automated) {
        const render::ResolutionSettings& r = m_renderer->resolution();
        m_renderer->setDynamicResolution(false, r.minScale, r.budgetMs, r.sharpness);
    }
}

} // namespace mealkit::editor
