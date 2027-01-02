// Vendored copy of module-data v0.1.28; change it in that repo (tools\module.ps1 update), not here.
#pragma once

#include "mealkit/editor/Panel.h"
#include "mealkit/core/Reflect.h"
#include "mealkit/data/Tables.h"
#include "TableUndo.h"
#include "TextTables.h"
#include "mealkit/data/TableCoeditPort.h"

#include <functional>
#include <string>
#include <utility>
#include <vector>

// Table pages of the editor [Data] window: edits definition data tables registered by the game with MEALKIT_TABLE (assets/tables/*.table) like a spreadsheet.
// Add/duplicate/delete/reorder rows, field widgets per cell (dropdowns for row references), missing id reference warnings, CSV import/export, save/reload,
// a clicked cell range (shift+click extends) copied and pasted as tab-separated text with Excel and Google Sheets (Ctrl+C / Ctrl+V).
// Table value instances are of the game DLL's types, so they're kept as text before unloading the DLL and rebuilt with the new type (same as tuning).
namespace mealkit::editor {

class TablesPanel : public TablesApi {
public:
    // Tables that were already opened (engine tables come before the project) are read again from the project's files.
    void setProjectDirectory(const std::string& directory) override;
    // Table list of the game DLL (nullptr before unloading the DLL). Read from files when first received.
    void setTables(const reflect::TableList* tables) override;
    // Tables registered by the engine (sound events etc.). Shown together with game tables.
    void setEngineTables(const reflect::TableList& tables) override;

    // owner: window for file dialogs (Window::nativeHandle)
    void drawContent(int which, void* owner, bool editing) override;
    bool drawSelectedRow(int which, bool editing) override;
    void setRowPaneShown(bool shown) override { m_rowPane = shown; }
    // The game's text tables (TextTables.h) come behind the reflected ones
    int docCount() const override { return static_cast<int>(m_docs.size()) + m_texts.count(); }
    std::string docName(int which) const override { return isText(which) ? m_texts.name(textOf(which)) : m_docs[static_cast<size_t>(which)].name; }
    bool docDirty(int which) const override { return isText(which) ? m_texts.dirty(textOf(which)) : m_docs[static_cast<size_t>(which)].dirty; }
    const std::vector<std::string>& docIds(int which) const override { return isText(which) ? m_texts.ids(textOf(which)) : m_docs[static_cast<size_t>(which)].data.ids; }
    void selectRow(int which, int row) override {
        if (isText(which)) return m_texts.selectRow(textOf(which), row);
        m_docs[static_cast<size_t>(which)].selected = row;
        m_scrollToRow = row;
    }
    int current() const override { return m_current; }
    void setCurrent(int which) override { m_current = which; }
    bool canStep(int which, bool back) const override {
        if (which < 0 || which >= docCount()) return false;
        return isText(which) ? m_texts.canStep(textOf(which), back) : m_docs[static_cast<size_t>(which)].undo.canStep(back);
    }
    void step(int which, bool back) override;
    void saveDoc(int which) override {
        if (isText(which)) m_texts.save(textOf(which));
        else save(m_docs[static_cast<size_t>(which)]);
    }
    void revertDoc(int which) override; // undoable
    const data::TableData* tableData(int which) const override;
    bool changeTable(int which, const std::function<bool(data::TableText&)>& change) override;
    bool unsavedText(int which, std::string& path, std::string& text) const override {
        return which >= 0 && which < docCount() && isText(which) && m_texts.unsavedText(textOf(which), path, text);
    }
    bool recoverText(const std::string& path, const std::string& text) override { return m_texts.recoverText(path, text); }
    // Saves all edited tables (before play starts: the game reads the files). false on failure.
    bool saveAll(std::string* status) override;
    bool dirty() const override;
    // true once if any view-only table (kTableView) was edited (saved so it's reread immediately during play)
    bool takeViewTableChanged() override;

    // For row reference dropdowns and checks: row ids of the currently open tables
    const data::TableIndexList& index() const override { return m_index; }
    // Missing row references inside the tables: document index and "<table> <row>: <path> -> <id> (table)" ([Problems] window)
    void collectProblems(std::vector<std::pair<int, std::string>>& out) override;

    // Co-edit: the session (nullptr = none). Every table is opened in it once (the server's version, or mine if nobody has it), then each
    // settled edit goes out as ops and the others' ops come in through coeditEvent
    void setCoedit(data::TableCoeditPort* port) override;
    void coeditUpdate() override;
    void coeditBefore(const std::string& file) override;
    void coeditEvent(const std::string& file, const mkcontract::coedit::Op* remote) override;

private:
    struct Doc {
        reflect::TableInfo info{}; // info.path points into the game DLL, so it dangles while the DLL is unloaded: use name
        std::string name;          // copy of info.path
        std::string path; // absolute path
        data::TableData data;
        data::TableText backup; // when swapping the DLL
        std::vector<std::string> columns; // cell paths (toText order of the default row)
        bool dirty = false;
        bool viewChanged = false;
        int selected = -1;
        int anchorRow = -1, anchorCol = 0, focusRow = -1, focusCol = 0; // cell range for copy and paste (col 0 = id, then doc.columns)
        std::string status;
        std::string csvPath;        // file whose import preview is open
        data::CsvPreview csv;
        bool csvOpen = false;       // open the preview window this frame
        TableUndo undo;
        bool sessionOpen = false; // the co-edit session knows this table
    };

    bool isText(int which) const { return which >= static_cast<int>(m_docs.size()); }
    int textOf(int which) const { return which - static_cast<int>(m_docs.size()); }
    void syncDocs(const std::vector<reflect::TableInfo>& infos);
    void load(Doc& doc);
    bool save(Doc& doc);
    void rebuildIndex();
    Doc* docOf(const std::string& file);
    void coeditOpen(Doc& doc);
    void coeditFlush(Doc& doc);
    void coeditAdopt(Doc& doc, const std::string& text, const mkcontract::coedit::Op* remote);
    data::TableCoeditPort* m_coedit = nullptr;
    void drawDoc(Doc& doc, void* owner, bool editing);
    void drawImportPreview(Doc& doc);
    // The CSV last imported or exported per table (<project>/build/editor/table_csv.txt, per user and out of git): inside the project as a relative path
    std::string csvPathOf(const Doc& doc) const;
    void rememberCsvPath(const Doc& doc, const std::string& path);
    void loadCsvPaths();
    std::string uniqueId(const Doc& doc, const std::string& base) const;

    std::string m_projectDir;
    reflect::TableList m_engineTables;
    std::vector<Doc> m_docs;
    TextTables m_texts;
    std::vector<std::pair<std::string, std::string>> m_csvPaths; // table asset path -> file
    int m_current = 0;
    data::TableIndexList m_index;
    char m_idBuffer[128] = {};
    int m_idRow = -1;
    int m_scrollToRow = -1;
    char m_rowFilter[64] = {};
    f32 m_scalePercent = 10.0f;     // [Scale %]: change of the selected number cells in percent (+10 = 10% more, -20 = 20% less)
    bool m_scaleRequested = false;  // applied while drawing the cells, where the selected range is known
    bool m_sorted = false;
    bool m_rowPane = true; // the chosen row's fields under the cells (off while the editor's inspector shows them)
};

} // namespace mealkit::editor
