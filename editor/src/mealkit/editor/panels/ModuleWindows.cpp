// Windows and demos that source modules bring along (mealkit/game/ModuleWindow.h, docs/MODULES.md "Module windows"): the editor only
// gives them a dock window, a place in the menus and the running game. What is inside belongs to the module.
#include "mealkit/editor/app/Editor.h"
#include "mealkit/editor/app/EditorShared.h"

#include "mealkit/core/Log.h"
#include "mealkit/editor/Strings.h"

#include <imgui.h>
#include <imgui_internal.h>

#include <algorithm>
#include <cstring>
#include <utility>

namespace mealkit::editor {

std::string moduleWindowKey(const game::ModuleWindow& window) { return std::string(window.module) + "/" + window.title; }

void Editor::openModuleWindow(const std::string& key, int frontFrames, const std::string& focus) {
    for (OpenModuleWindow& w : m_openModuleWindows)
        if (w.key == key) {
            w.front = frontFrames;
            w.focus = focus;
            return;
        }
    m_openModuleWindows.push_back({key, frontFrames, focus});
}

void Editor::drawModuleWindows(f64 dt) {
    // A window whose module isn't in the game code now (still building, or removed) keeps its place in the list until it's back
    for (size_t i = 0; m_moduleWindows && i < m_openModuleWindows.size(); ++i) {
        OpenModuleWindow& state = m_openModuleWindows[i];
        const auto found = std::find_if(m_moduleWindows->begin(), m_moduleWindows->end(),
                                        [&](const game::ModuleWindow& w) { return moduleWindowKey(w) == state.key; });
        if (found == m_moduleWindows->end() || !found->draw) continue;
        // First opened as a tab beside the viewport; after that it stays where the user puts it
        const ImGuiWindow* dock = ImGui::FindWindowByName(kSceneWindow);
        if (!dock || !dock->DockId) dock = ImGui::FindWindowByName("Modules###Modules");
        if (dock && dock->DockId) ImGui::SetNextWindowDockID(dock->DockId, ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize(ImVec2(ImGui::GetFontSize() * 40.0f, ImGui::GetFontSize() * 36.0f), ImGuiCond_FirstUseEver);
        if (state.front > 0) {
            --state.front;
            ImGui::SetNextWindowFocus();
        }
        const std::string title = std::string(found->module) + ": " + (found->demo ? tr("Demo") : found->title) + "###ModuleWindow." + state.key;
        bool open = true;
        if (ImGui::Begin(title.c_str(), &open)) {
            game::ModuleWindowContext context;
            context.game = m_runningGame;
            context.projectFolder = m_project.directory.c_str();
            context.dt = dt;
            context.focus = std::exchange(state.focus, {});
            giveFlowRows(context);
            found->draw(context);
            if (!context.status.empty()) setStatus(context.status);
            if (!context.openFlowRow.empty()) openEventGraph(context.openFlowRow);
        }
        ImGui::End();
        if (!open) m_openModuleWindows.erase(m_openModuleWindows.begin() + static_cast<std::ptrdiff_t>(i--));
    }
}

// Window > Module Windows, one group per module
void Editor::drawModuleWindowMenu() {
    if (!m_moduleWindows || m_moduleWindows->empty() || !ImGui::BeginMenu(tr("Module Windows"))) return;
    for (size_t i = 0; i < m_moduleWindows->size();) {
        const char* module = (*m_moduleWindows)[i].module;
        const bool group = ImGui::BeginMenu(module);
        for (; i < m_moduleWindows->size() && std::strcmp((*m_moduleWindows)[i].module, module) == 0; ++i) {
            if (!group) continue;
            const game::ModuleWindow& w = (*m_moduleWindows)[i];
            const std::string key = moduleWindowKey(w);
            const auto at = std::find_if(m_openModuleWindows.begin(), m_openModuleWindows.end(), [&](const OpenModuleWindow& o) { return o.key == key; });
            const bool isOpen = at != m_openModuleWindows.end();
            if (ImGui::MenuItem(w.demo ? tr("Demo") : w.title, nullptr, isOpen)) {
                if (isOpen) m_openModuleWindows.erase(at);
                else openModuleWindow(key);
            }
            if (ImGui::IsItemHovered() && w.summary[0]) ImGui::SetTooltip("%s", w.summary);
        }
        if (group) ImGui::EndMenu();
    }
    ImGui::EndMenu();
}

} // namespace mealkit::editor
