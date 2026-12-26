// Vendored copy of module-editor v0.2.81; change it in that repo (tools\module.ps1 update), not here.
#include "mealkit/editor/app/StartScreen.h"

#include "mealkit/core/Log.h"
#include "mealkit/editor/ImGuiLayer.h"
#include "mealkit/editor/Strings.h"
#include "mealkit/editor/app/Preferences.h"
#include "mealkit/editor/project/Project.h"
#include "mealkit/editor/project/Tools.h"
#include "mealkit/platform/FileDialog.h"
#include "mealkit/platform/Image.h"
#include "mealkit/platform/Paths.h"
#include "mealkit/platform/Process.h"
#include "mealkit/platform/Window.h"
#include "mealkit/render/Renderer.h"

#include <mkcontract/Project.h>
#include <mkkit/Projects.h>
#include <mkkit/Style.h>

#include <map>

namespace mealkit::editor {
namespace {

class StartScreen {
public:
    StartScreen(Window& window, render::Renderer& renderer, const StartScreenOptions& options) : m_window(window), m_renderer(renderer), m_options(options) {}

    std::string run() {
        const std::string iconFont = m_options.engineDirectory + MEALKIT_SEP "third_party" MEALKIT_SEP "fluent-icons" MEALKIT_SEP "FluentSystemIcons-Regular.ttf";
        if (!m_imgui.init(m_window, m_renderer, {}, iconFont)) {
            MEALKIT_ERROR("Editor UI initialization failed");
            return {};
        }
        m_picker.icon = [this](const mkcontract::ProjectInfo& project) { return icon(project); };
        const f32 scale = loadPreferences().uiScale;
        for (u32 frame = 0; !m_done && m_window.pumpMessages(); ++frame) {
            if (m_window.consumeResize()) m_renderer.resize(m_window.width(), m_window.height());
            followLanguage();
            const bool last = m_options.frames && frame + 1 >= m_options.frames;
            m_imgui.newFrame();
            ImGui::GetStyle().FontScaleMain = scale;
            draw();
            if (last && !m_options.capturePath.empty()) m_renderer.requestCapture(m_options.capturePath.c_str());
            const bool active = !m_window.minimized() && m_renderer.beginFrame(render::FrameParams{});
            m_imgui.render(m_renderer, active);
            if (active) m_renderer.endFrame();
            if (last) break;
        }
        m_imgui.shutdown();
        return m_directory;
    }

private:
    void draw() {
        if (ImGui::BeginMainMenuBar()) {
            if (ImGui::BeginMenu(trl("File"))) {
                if (ImGui::MenuItem(tr("Open folder..."))) browse();
                ImGui::Separator();
                if (ImGui::MenuItem(tr("New project..."))) manager("--new-dialog --engine \"" + m_options.engineDirectory + "\"");
                if (ImGui::MenuItem(tr("Engines and tools..."))) manager("--engines");
                ImGui::Separator();
                if (ImGui::MenuItem(tr("Quit"))) m_done = true;
                ImGui::EndMenu();
            }
            ImGui::EndMainMenuBar();
        }
        const ImGuiViewport* view = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(view->WorkPos);
        ImGui::SetNextWindowSize(view->WorkSize);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
        ImGui::Begin("##startscreen", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus);
        ImGui::PopStyleVar(2);
        if (!m_message.empty()) {
            ImGui::PushStyleColor(ImGuiCol_Text, mkkit::warning());
            ImGui::TextWrapped("%s", m_message.c_str());
            ImGui::PopStyleColor();
        }
        const mkkit::ProjectPick pick = m_picker.startScreen("MkEditor", tr("Edit scenes, write game code and play a project."));
        ImGui::End();
        if (pick == mkkit::ProjectPick::Browse) browse();
        if (pick == mkkit::ProjectPick::Open) open(m_picker.directory());
    }

    void browse() {
        const std::string folder = pickFolderDialog(m_window.nativeHandle(), {});
        if (!folder.empty()) open(folder);
    }

    void manager(const std::string& arguments) {
        m_message = startManager(arguments) ? "" : tr("MkManager is not installed. It makes projects and installs engines and tools.");
    }

    // A project runs in the editor of its own engine: on another engine that editor opens it and this one closes
    void open(const std::string& folder) {
        mkcontract::ProjectInfo project;
        if (!mkcontract::readProject(folder, project)) {
            m_message = trf("%s has no mealkit.project", folder.c_str());
            return;
        }
        const std::string engine = mkcontract::projectEngine(project);
        if (!engine.empty() && sameProjectDirectory(engine, m_options.engineDirectory)) {
            m_directory = project.directory;
            m_done = true;
            return;
        }
        const std::string exe = mkcontract::engineEditor(engine);
        if (exe.empty()) m_message = trf("%s: its engine has no built editor on this computer. Open it in MkManager to choose or build one", project.name.c_str());
        else if (launchDetached(exe, "--project \"" + project.directory + "\"", parentDirectory(exe))) m_done = true;
        else m_message = trf("Could not start the editor for %s", project.name.c_str());
    }

    ImTextureID icon(const mkcontract::ProjectInfo& project) {
        const std::string own = mkcontract::projectIconFile(project);
        auto found = m_icons.find(own);
        if (found == m_icons.end()) {
            Image image;
            ImTextureData* texture = nullptr;
            if (loadImage(own.empty() ? m_options.engineDirectory + "/engine/res/MkEditor.png" : own, 96, image) && image.width > 0)
                texture = m_imgui.createTexture(image.rgba.data(), image.width, image.height);
            found = m_icons.emplace(own, texture).first;
        }
        return found->second && found->second->Status == ImTextureStatus_OK ? found->second->TexID : ImTextureID_Invalid;
    }

    Window& m_window;
    render::Renderer& m_renderer;
    const StartScreenOptions& m_options;
    ImGuiLayer m_imgui;
    mkkit::ProjectPicker m_picker;
    std::map<std::string, ImTextureData*> m_icons; // by picture file, "" = the default
    std::string m_message, m_directory;
    bool m_done = false;
};

} // namespace

std::string runStartScreen(Window& window, render::Renderer& renderer, const StartScreenOptions& options) {
    return StartScreen(window, renderer, options).run();
}

} // namespace mealkit::editor
