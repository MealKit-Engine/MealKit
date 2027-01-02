#pragma once

#include "mealkit/core/Reflect.h"
#include "mealkit/editor/project/Project.h"

#include <string>

// Editor [Project Settings] window (mealkit.project): edits engine items (game::ProjectSettings) and items added by the game (GameModule::projectSettingsType).
// The editor holds the values saved on disk (ProjectInfo); this window holds only values being edited. Saving changes the ProjectInfo passed in.
namespace mealkit::editor {

class ProjectSettingsPanel {
public:
    // Project settings type added by the game (nullptr before unloading the DLL). Values are kept as text.
    void setGameType(const reflect::TypeInfo* type);
    // Reverts edited values to the disk values (also when a project opens)
    void revert(const game::ProjectFile& project);
    // The project file as Save would write it now (crash recovery), and a recovered one as unsaved edits
    ProjectInfo edited(const ProjectInfo& project) const;
    void recover(const game::ProjectFile& file) {
        revert(file);
        m_dirty = true;
    }
    bool save(ProjectInfo& project); // false on failure (status text via takeStatus)
    // Changes only the start scene and saves immediately (a scene's right-click menu in [Assets]). Other values being edited in the window aren't saved
    bool setStartScene(ProjectInfo& project, const std::string& scene);
    // Re-receives only the tool-managed values (engine, engineVersion) (after an upgrade)
    void setToolValues(const game::ProjectSettings& from) {
        m_edit.engine = from.engine;
        m_edit.engineVersion = from.engineVersion;
    }

    bool dirty() const { return m_dirty; }
    void drawContent(ProjectInfo& project);
    char m_search[64] = {};
    std::string takeStatus() { return std::move(m_status); }

private:
    game::ProjectSettings m_edit;   // values edited in the window
    reflect::Instance m_game;       // instance of the game DLL's project settings type
    reflect::TextFields m_gameText; // keeps values when there's no game type (when swapping the DLL)
    bool m_dirty = false;
    std::string m_status;
};

} // namespace mealkit::editor
