#include "mealkit/editor/app/Preferences.h"

#include "mealkit/editor/FieldEditor.h"
#include "mealkit/editor/ImGuiLayer.h"
#include "mealkit/editor/project/Project.h"
#include "mealkit/editor/Strings.h"
#include "mealkit/platform/Paths.h"

#include "mealkit/editor/app/EditorColors.h"

#include <imgui.h>
#include <mkkit/Language.h>
#include <mkkit/Settings.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace mealkit::editor {
namespace {

std::string settingsPath() { return editorUserDirectory() + MEALKIT_SEP "editor_settings.txt"; }

const char* const kKeys[] = {"cameraSpeed", "autosaveSeconds", "externalEditor",
                             "projectLayout", "textInCodeEditor", "snapMove", "snapRotate", "snapScale", "compact", "colorPickerSize", "gameAspect", "playMenus", "playRewind",
                             "playLagMs", "playJitterMs", "playLossPercent",
                             "window", "openWith"};

bool ownKey(const std::string& key) {
    for (const char* k : kKeys)
        if (key == k) return true;
    return false;
}

} // namespace

Preferences loadPreferences() {
    Preferences p;
    std::string text;
    if (!readTextFile(settingsPath(), text)) return p;
    size_t pos = 0;
    while (pos < text.size()) {
        size_t end = text.find('\n', pos);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(pos, end - pos);
        pos = end + 1;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const size_t space = line.find(' ');
        if (space == std::string::npos) continue;
        const std::string key = line.substr(0, space), value = line.substr(space + 1);
        if (key == "cameraSpeed") p.cameraSpeed = std::clamp(static_cast<f32>(atof(value.c_str())), 1.0f, 400.0f);
        else if (key == "autosaveSeconds") p.autosaveSeconds = static_cast<u32>(strtoul(value.c_str(), nullptr, 10));
        else if (key == "externalEditor") p.externalEditor = value;
        else if (key == "textInCodeEditor") p.textInCodeEditor = value != "0";
        else if (key == "projectLayout") p.projectLayout = value != "0";
        else if (key == "compact") p.compact = value != "0";
        else if (key == "snapMove") p.snapMove = std::clamp(static_cast<f32>(atof(value.c_str())), 0.01f, 100.0f);
        else if (key == "snapRotate") p.snapRotate = std::clamp(static_cast<f32>(atof(value.c_str())), 0.1f, 180.0f);
        else if (key == "snapScale") p.snapScale = std::clamp(static_cast<f32>(atof(value.c_str())), 0.001f, 10.0f);
        else if (key == "gameAspect") p.gameAspect = static_cast<u32>(strtoul(value.c_str(), nullptr, 10));
        else if (key == "playMenus") p.playMenus = atoi(value.c_str()) != 0;
        else if (key == "playRewind") p.playRewind = atoi(value.c_str()) != 0;
        else if (key == "playLagMs") p.playLagMs = std::clamp(static_cast<f32>(atof(value.c_str())), 0.0f, 1000.0f);
        else if (key == "playJitterMs") p.playJitterMs = std::clamp(static_cast<f32>(atof(value.c_str())), 0.0f, 500.0f);
        else if (key == "playLossPercent") p.playLossPercent = std::clamp(static_cast<f32>(atof(value.c_str())), 0.0f, 50.0f);
        else if (key == "colorPickerSize") p.colorPickerSize = std::clamp(static_cast<f32>(atof(value.c_str())), 9.0f, 24.0f);
        else if (key == "openWith") { // ".txt=system .ui=mkui"
            size_t at = 0;
            while (at < value.size()) {
                size_t end = value.find(' ', at);
                if (end == std::string::npos) end = value.size();
                const std::string pair = value.substr(at, end - at);
                const size_t eq = pair.find('=');
                if (eq != std::string::npos && eq > 0) p.openWith[pair.substr(0, eq)] = pair.substr(eq + 1);
                at = end + 1;
            }
        } else if (key == "window") {
            int x = 0, y = 0, w = 0, h = 0, maximized = 0;
            if (std::sscanf(value.c_str(), "%d %d %d %d %d", &x, &y, &w, &h, &maximized) == 5) p.window = {x, y, w, h, maximized != 0};
        }
    }
    return p;
}

bool savePreferences(const Preferences& p) {
    std::string old, out;
    readTextFile(settingsPath(), old);
    size_t pos = 0;
    while (pos < old.size()) { // lines of other features (language, theme, uiScale, toolPath) stay as is
        size_t end = old.find('\n', pos);
        if (end == std::string::npos) end = old.size();
        const std::string line = old.substr(pos, end - pos);
        pos = end + 1;
        if (!line.empty() && !ownKey(line.substr(0, line.find(' ')))) out += line + "\n";
    }
    char buf[512];
    snprintf(buf, sizeof(buf),
             "cameraSpeed %g\nautosaveSeconds %u\nexternalEditor %s\nprojectLayout %d\nsnapMove %g\ntextInCodeEditor %d\n"
             "snapRotate %g\nsnapScale %g\ncompact %d\ncolorPickerSize %g\ngameAspect %u\nplayMenus %d\nplayRewind %d\n"
             "playLagMs %g\nplayJitterMs %g\nplayLossPercent %g\n",
             p.cameraSpeed, p.autosaveSeconds, p.externalEditor.c_str(), p.projectLayout ? 1 : 0, p.snapMove, p.textInCodeEditor ? 1 : 0,
             p.snapRotate, p.snapScale, p.compact ? 1 : 0, p.colorPickerSize, p.gameAspect, p.playMenus ? 1 : 0, p.playRewind ? 1 : 0,
             p.playLagMs, p.playJitterMs, p.playLossPercent);
    out += buf;
    if (!p.openWith.empty()) {
        std::string line = "openWith";
        for (const auto& [ext, opener] : p.openWith) line += " " + ext + "=" + opener;
        out += line + "\n";
    }
    if (p.window.width > 0) {
        snprintf(buf, sizeof(buf), "window %d %d %d %d %d\n", p.window.x, p.window.y, p.window.width, p.window.height, p.window.maximized ? 1 : 0);
        out += buf;
    }
    createDirectories(editorUserDirectory());
    return writeTextFile(settingsPath(), out);
}

bool drawSnapSettings(Preferences& p) {
    bool changed = false;
    const auto number = [](const char* label) {
        std::string hidden = propertyRow(label);
        limitNextWidth(12.0f);
        return hidden;
    };
    changed |= ImGui::InputFloat(number(tr("Move snap (m)")).c_str(), &p.snapMove, 0.25f, 1.0f, "%.2f");
    changed |= ImGui::InputFloat(number(tr("Rotate snap (degrees)")).c_str(), &p.snapRotate, 5.0f, 15.0f, "%.1f");
    changed |= ImGui::InputFloat(number(tr("Scale snap")).c_str(), &p.snapScale, 0.05f, 0.25f, "%.2f");
    p.snapMove = std::clamp(p.snapMove, 0.01f, 100.0f);
    p.snapRotate = std::clamp(p.snapRotate, 0.1f, 180.0f);
    p.snapScale = std::clamp(p.snapScale, 0.001f, 10.0f);
    return changed;
}

bool PreferencesPanel::drawContent(Preferences& p) {
    bool changed = false;
    const auto slider = [](const char* label) {
        std::string hidden = propertyRow(label);
        limitNextWidth(16.0f);
        return hidden;
    };
    ImGui::SeparatorText(tr("Viewport"));
    changed |= ImGui::SliderFloat(slider(tr("Camera speed")).c_str(), &p.cameraSpeed, 1.0f, 100.0f, "%.0f", ImGuiSliderFlags_Logarithmic);
    changed |= drawSnapSettings(p);
    ImGui::SeparatorText(tr("Interface"));
    // Language, theme and sizes are the whole suite's (MkKit Settings.h), each change is written at once
    if (const mkkit::SettingChange shared = mkkit::sharedSettings(); shared != mkkit::SettingChange::None) {
        m_sharedFailed = shared == mkkit::SettingChange::NotSaved;
        if (std::strcmp(mkkit::language(), currentLanguage()) != 0) setLanguage(mkkit::language());
    }
    if (m_sharedFailed) ImGui::TextColored(color::kWarning, "%s", mkkit::settingsWriteProblem());
    changed |= checkbox(propertyRow(tr("Compact rows")).c_str(), &p.compact);
    changed |= checkbox(propertyRow(tr("Save the window layout per project"), tr("Takes effect the next time a project opens")).c_str(), &p.projectLayout);
    ImGui::SeparatorText(tr("Files"));
    int seconds = static_cast<int>(p.autosaveSeconds);
    const std::string autosave = propertyRow(tr("Autosave every (seconds, 0: off)"));
    limitNextWidth(12.0f);
    if (ImGui::InputInt(autosave.c_str(), &seconds, 30)) {
        p.autosaveSeconds = static_cast<u32>(std::clamp(seconds, 0, 3600));
        changed = true;
    }
    if (ImGui::IsWindowAppearing()) snprintf(m_editor, sizeof(m_editor), "%s", p.externalEditor.c_str());
    ImGui::InputText(propertyRow(tr("Code editor"), tr("The program that opens code files at a line: code, devenv (Visual Studio), rider, clion, zed, subl, kate or notepad++, by name or full path. Set the same one for build errors and the log")).c_str(), m_editor, sizeof(m_editor));
    if (ImGui::IsItemDeactivatedAfterEdit()) {
        p.externalEditor = m_editor;
        changed = true;
    }
    changed |= checkbox(propertyRow(tr("Open text assets in the code editor"), tr("Double-clicking a text file in [Assets] opens it in the code editor above instead of the system's default app")).c_str(), &p.textInCodeEditor);
    // Per file type: what a double-click in [Assets] opens (also set from a file's right-click > Open With)
    if (sectionHeader(tr("Open files with"), ImGuiTreeNodeFlags_DefaultOpen)) {
        static const std::pair<const char*, const char*> kOpeners[] = {{"editor", "Editor"}, {"mkrender", "MkRender"}, {"mkui", "MkUI"},
                                                                      {"ide", "Code Editor"}, {"system", "System Default App"}};
        const auto openerName = [](const std::string& id) -> std::string {
            if (id == "editor") return tr("This Editor");
            if (id == "ide") return tr("Code Editor");
            if (id == "system") return tr("System Default App");
            for (const auto& [key, name] : kOpeners)
                if (id == key) return name; // the tools' own names
            return id;
        };
        std::string removeExt;
        for (auto& [ext, opener] : p.openWith) {
            ImGui::PushID(ext.c_str());
            const std::string label = propertyRow(ext.c_str());
            limitNextWidth(12.0f);
            if (beginCombo(label.c_str(), openerName(opener).c_str())) {
                for (const auto& [key, name] : kOpeners)
                    if (ImGui::Selectable(openerName(key).c_str(), opener == key)) {
                        opener = key;
                        changed = true;
                    }
                ImGui::EndCombo();
            }
            ImGui::SameLine();
            if (iconButton(icon::kClose, tr("Automatic"))) removeExt = ext;
            ImGui::PopID();
        }
        if (!removeExt.empty()) {
            p.openWith.erase(removeExt);
            changed = true;
        }
        {
            const std::string label = propertyRow(tr("Add a file type"), tr("An extension such as .txt; it starts with the system's default app"));
            limitNextWidth(8.0f);
            if (ImGui::InputTextWithHint(label.c_str(), ".txt", m_newExt, sizeof(m_newExt), ImGuiInputTextFlags_EnterReturnsTrue) && m_newExt[0]) {
                std::string ext = m_newExt;
                if (ext[0] != '.') ext = "." + ext;
                for (char& c : ext) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
                p.openWith.emplace(ext, "system");
                m_newExt[0] = 0;
                changed = true;
            }
        }
    }
    if (changed) savePreferences(p);
    return changed;
}

} // namespace mealkit::editor
