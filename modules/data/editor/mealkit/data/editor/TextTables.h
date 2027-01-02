// Vendored copy of module-data v0.1.27; change it in that repo (tools\module.ps1 update), not here.
#pragma once

#include "mealkit/data/SnapshotUndo.h"
#include "mealkit/data/TextTable.h"

#include <string>
#include <utility>
#include <vector>

// The table pages of the tab separated tables a game reads itself (data/TextTable.h): the ones named in <project>/<folder>/tables.txt, with the names,
// units and descriptions of their columns. Rows a person wrote (<folder>/hand/) stand out from the ones a tool made, and an edit of a made row goes there.
// TablesPanel lists them behind the game's tables.
namespace mealkit::editor {

class TextTables {
public:
    void setProjectDirectory(const std::string& directory);
    int count() const { return static_cast<int>(m_docs.size()); }
    std::string name(int which) const { return at(which).name; } // "content/icons.txt"
    bool dirty(int which) const { return at(which).table.dirty(); }
    bool dirty() const;
    const std::vector<std::string>& ids(int which) const { return at(which).ids; } // each row's key cells
    void selectRow(int which, int row);
    bool canStep(int which, bool back) const { return at(which).undo.canStep(back); }
    void step(int which, bool back);
    bool save(int which);
    bool saveAll(std::string* status);
    void revert(int which); // undoable
    // Crash recovery: the file a save would write and its text (false: nothing unsaved), and that text put back as one
    // undoable unsaved edit (false: no table writes that file)
    bool unsavedText(int which, std::string& path, std::string& text) const;
    bool recoverText(const std::string& path, const std::string& text);
    void draw(int which, bool rowPane);
    bool drawSelectedRow(int which);
    void collectProblems(int firstIndex, std::vector<std::pair<int, std::string>>& out) const;

private:
    struct Doc {
        std::string name, folder; // folder: full path
        data::TextTable table;
        std::string problem;      // it could not be read
        std::string status;
        std::vector<std::string> ids;
        std::vector<int> shown;   // rows the kind and the filter leave
        std::string shownFor;
        data::SnapshotUndo<std::string> undo;
        int selected = -1, scrollTo = -1;
        int kind = -1;            // of info().kinds, -1 = all
        f64 nextLook = 0.0;       // when to look at the files again
    };
    const Doc& at(int which) const { return m_docs[static_cast<size_t>(which)]; }
    Doc& at(int which) { return m_docs[static_cast<size_t>(which)]; }
    void open(Doc& doc, data::TextTableInfo info);
    void changed(Doc& doc);
    void rebuild(Doc& doc);
    void settle(Doc& doc);
    void drawToolbar(Doc& doc);
    void drawCells(Doc& doc, f32 height);

    std::string m_projectDir;
    std::vector<Doc> m_docs;
    std::vector<std::string> m_problems; // of the tables.txt files
    char m_filter[64] = {};
};

} // namespace mealkit::editor
