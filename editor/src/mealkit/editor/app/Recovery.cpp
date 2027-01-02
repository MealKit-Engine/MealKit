// Unsaved work kept for a crash, and offered again at the next start with the project, as MkRender and the other suite tools do
// (mkkit/Recovery.h). Scenes aren't edited here: MkRender keeps its own.
#include "mealkit/editor/app/Editor.h"

#include "mealkit/core/Log.h"
#include "mealkit/editor/app/SavedText.h"
#include "mealkit/editor/ImGuiLayer.h"
#include "mealkit/editor/Strings.h"

#include <mkkit/Dialogs.h>

#include <imgui.h>

#include <algorithm>

namespace mealkit::editor {
namespace {

constexpr const char* kTuningFiles[] = {"assets/game.tuning", "assets/view.tuning"};
constexpr std::string_view kAssets = "assets/";

} // namespace

std::string Editor::tableFile(int which) const { return assetFilePath(m_tables->docName(which)); }

std::vector<mkkit::RecoveryFile> Editor::unsavedWork() {
    std::vector<mkkit::RecoveryFile> files;
    const std::string& root = m_project.directory;
    for (int i = 0; i < 2; ++i) {
        std::string text;
        if (m_tuningPanel.unsavedText(i, text)) files.push_back({kTuningFiles[i], std::move(text)});
    }
    for (int i = 0; m_tables && i < m_tables->docCount(); ++i) {
        const data::TableData* table = m_tables->docDirty(i) ? m_tables->tableData(i) : nullptr;
        if (!table) continue;
        const std::string relative = tableFile(i);
        std::string text;
        if (textAfterSave(root, root + "/" + relative, text, [&](const std::string& path) { return data::saveTableData(*table, path); }))
            files.push_back({relative, std::move(text)});
    }
    if (m_projectPanel.dirty()) {
        std::string text;
        const ProjectInfo next = m_projectPanel.edited(m_project);
        if (textAfterSave(root, m_project.filePath(), text, [&](const std::string& path) { return game::saveProjectFile(path, next); }))
            files.push_back({kProjectFileName, std::move(text)});
    }
    for (auto& [path, text] : m_textEditor.unsaved()) {
        std::string relative = relativeTo(root, path);
        if (!relative.empty()) files.push_back({std::move(relative), std::move(text)});
    }
    files.insert(files.end(), m_recovered.begin(), m_recovered.end());
    return files;
}

void Editor::applyRecovered() {
    const bool gameCode = m_tableList != nullptr; // until then, tuning and tables have no types to read with
    std::erase_if(m_recovered, [&](const mkkit::RecoveryFile& file) {
        const std::string path = m_project.directory + "/" + file.path;
        for (int i = 0; i < 2; ++i)
            if (file.path == kTuningFiles[i]) {
                if (m_tuningPanel.recoverText(i, file.text)) return true;
                if (!gameCode) return false;
            }
        if (file.path == kProjectFileName) {
            const std::string scratch = recoveryScratchFile(m_project.directory);
            game::ProjectFile read;
            if (writeTextFile(scratch, file.text) && game::loadProjectFile(scratch, read)) {
                m_projectPanel.recover(read);
                return true;
            }
        }
        if (file.path.ends_with(".table")) {
            for (int i = 0; m_tables && i < m_tables->docCount(); ++i) {
                const data::TableData* table = m_tables->tableData(i);
                if (!table || tableFile(i) != file.path) continue;
                const std::string scratch = recoveryScratchFile(m_project.directory);
                data::TableText read;
                if (!writeTextFile(scratch, file.text) || !data::readTableText(scratch, read)) break;
                if (!m_tables->changeTable(i, [&](data::TableText& text) {
                        text = read;
                        return true;
                    }))
                    break;
                return true;
            }
            if (!gameCode) return false;
        }
        // Texts, and anything no page can take: into the [Text] window, so nothing is dropped
        m_textEditor.restore(nativePath(path), file.path.starts_with(kAssets) ? file.path.substr(kAssets.size()) : file.path, file.text);
        return true;
    });
}

void Editor::updateRecovery() {
    if (!m_recovery.update(m_time, [this] { return unsavedWork(); })) setStatus(mkkit::recoveryWriteProblem(), true);
    if (!m_recovered.empty()) applyRecovered();
    // After the other questions: opening a second popup would close theirs
    const bool other = ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopup) && !ImGui::IsPopupOpen("###mkkit_recovery");
    if (other || !m_message.empty()) return;
    if (mkkit::recoveryDialog(m_recovery, true) == mkkit::RecoveryAnswer::Recover) {
        m_recovered = m_recovery.take();
        for (const mkkit::RecoveryFile& file : m_recovered) MEALKIT_INFO("Recovering unsaved work: %s", file.path.c_str());
    }
}

} // namespace mealkit::editor
