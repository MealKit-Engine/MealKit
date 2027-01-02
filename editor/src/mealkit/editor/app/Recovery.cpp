// Unsaved work kept for a crash, and offered again at the next start with the project, as MkRender and the other suite tools do
// (mkkit/Recovery.h). Scenes aren't edited here: MkRender keeps its own.
#include "mealkit/editor/app/Editor.h"

#include "mealkit/core/Log.h"
#include "mealkit/editor/ImGuiLayer.h"
#include "mealkit/editor/RecoveryWork.h"
#include "mealkit/editor/Strings.h"

#include <mkkit/Dialogs.h>

#include <imgui.h>

#include <algorithm>

namespace mealkit::editor {
namespace {

constexpr std::string_view kAssets = "assets/";

} // namespace

std::string Editor::tableFile(int which) const { return assetFilePath(m_tables->docName(which)); }

std::vector<mkkit::RecoveryFile> Editor::unsavedWork() {
    std::vector<mkkit::RecoveryFile> files;
    const std::string& root = m_project.directory;
    for (int i = 0; i < 2; ++i) {
        std::string text;
        if (m_tuningPanel.unsavedText(i, text)) files.push_back({kRecoveryTuningFiles[i], std::move(text)});
    }
    for (int i = 0; m_tables && i < m_tables->docCount(); ++i) {
        std::string file, changed; // a text table (tables.txt)
        if (m_tables->unsavedText(i, file, changed)) {
            std::string relative = relativeTo(root, file);
            if (!relative.empty()) files.push_back({std::move(relative), std::move(changed)});
            continue;
        }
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
    const auto fullPath = [&](const std::string& path) { return nativePath(m_project.directory + "/" + path); };
    RecoveryPages pages;
    pages.tuning = [&](int which, const std::string& text) { return m_tuningPanel.recoverText(which, text); };
    pages.projectSettings = [&](const std::string& text) {
        const std::string scratch = recoveryScratchFile(m_project.directory);
        game::ProjectFile read;
        if (!writeTextFile(scratch, text) || !game::loadProjectFile(scratch, read)) return false;
        m_projectPanel.recover(read);
        return true;
    };
    pages.textTable = [&](const std::string& path, const std::string& text) { return m_tables && m_tables->recoverText(fullPath(path), text); };
    pages.table = [&](const std::string& path, const std::string& text) {
        for (int i = 0; m_tables && i < m_tables->docCount(); ++i) {
            if (!m_tables->tableData(i) || tableFile(i) != path) continue;
            const std::string scratch = recoveryScratchFile(m_project.directory);
            data::TableText read;
            return writeTextFile(scratch, text) && data::readTableText(scratch, read) && m_tables->changeTable(i, [&](data::TableText& now) {
                now = read;
                return true;
            });
        }
        return false;
    };
    // Texts, and anything no page can take: into the [Text] window
    pages.textEditor = [&](const std::string& path, const std::string& text) {
        m_textEditor.restore(fullPath(path), path.starts_with(kAssets) ? path.substr(kAssets.size()) : path, text);
    };
    const bool gameCode = m_tableList != nullptr; // until then, tuning and tables have no types to read with
    restoreRecovered(m_recovered, gameCode, pages);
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
