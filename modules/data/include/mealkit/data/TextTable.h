// Vendored copy of module-data v0.1.26; change it in that repo (tools\module.ps1 update), not here.
#pragma once

#include "mealkit/core/Types.h"

#include <cstddef>
#include <string>
#include <utility>
#include <vector>

// Tab separated text tables a game reads itself ("content/icons.txt": one row a line, '#' lines are comments), for tables that
// tools write or whose rows have several shapes. Tables of one reflected row type are MEALKIT_TABLE (Tables.h).
//
// Rows a person writes or corrects go to <folder>/hand/<the same name>, which no tool writes, so running the tool again keeps
// them. A hand row takes the place of the made rows that start with the same key cells, or stands at the end when there are
// none; "<key cells> <tab> -" only takes them out. "key <tab> <n>" in the hand file says how many cells the key is (1 without
// it), "key <tab> <first cell> <tab> <n>" for the rows that start with that cell.
//
// <folder>/tables.txt describes the tables for people; the editor lists the ones it names ([Tables]). Tab separated:
//   @format text-tables 1
//   table <file> <the tool that writes it, or -> <what it is for>
//   rows <first cell, or * for every row> <key cells>      the columns below are for these rows
//   column <name> <unit, or -> <what it says>              one a cell, in order
namespace mealkit::data {

using TextCells = std::vector<std::string>;

TextCells textCells(const std::string& line); // a line's cells, the empty ones too

// Which rows count, in order: hand = from the hand rows, else from the made ones. `hand` holds its "key" lines too
struct MergedRow {
    bool hand = false;
    size_t index = 0;
};
std::vector<MergedRow> mergeHandRows(const std::vector<TextCells>& made, const std::vector<TextCells>& hand);

struct TextColumn {
    std::string name, unit, about; // unit "" when it has none
};
struct TextRowKind {
    std::string first; // the first cell these rows start with, "" = every row
    size_t keys = 1;
    std::vector<TextColumn> columns;
};
struct TextTableInfo {
    std::string file;   // "icons.txt"
    std::string madeBy; // the tool that writes it, "" = written by hand
    std::string about;
    std::vector<TextRowKind> kinds;
    const TextRowKind* kindOf(const TextCells& cells) const; // nullptr when no kind fits
};
// tables.txt; a line that can't be read is told in errors ("<line>: <what>") and left out
std::vector<TextTableInfo> readTextTableInfos(const std::string& text, std::string* errors = nullptr);

// One table open for editing. What changes is one file: the hand file of a table a tool writes (or that has one already), else
// the table itself. Comments and the other lines stay as they are
class TextTable {
public:
    struct Row {
        TextCells cells;
        bool hand = false;    // from the hand file
        bool covers = false;  // a hand row standing in for made ones: restore() brings those back
        size_t line = 0;      // in the file it is from (0 = the first)
    };

    // folder: full path ("<project>/content"). false when neither file can be read
    bool open(const std::string& folder, TextTableInfo info);
    const TextTableInfo& info() const { return m_info; }
    const std::vector<Row>& rows() const { return m_rows; }
    const std::string& path() const { return m_path; } // the file that changes
    bool corrects() const { return m_corrects; }       // it is the hand file

    size_t keysOf(const TextCells& cells) const;
    // A made row's key cells can't change (it would be another row); correcting one of several made rows with the same key takes
    // all of them into the hand file. false = nothing changed. Tabs and line ends in a cell become spaces
    bool canSet(size_t row, size_t column) const;
    bool set(size_t row, size_t column, const std::string& value);
    bool setCells(size_t row, const TextCells& cells); // several cells at once, the key cells the same
    bool insert(size_t after, TextCells cells);        // after = rows().size(): at the end
    bool remove(size_t row);                           // a made row: the hand file says to leave it out
    bool restore(size_t row);                          // takes the hand rows with this row's key out
    size_t removedCount() const { return m_removed.size(); } // made rows the hand file leaves out
    bool restoreRemoved();                                   // all of them back

    // The whole changing file, for undo; setText reads it back
    std::string text() const;
    void setText(const std::string& text);
    bool dirty() const { return m_dirty; }
    bool save();
    // Another program wrote one of the two files since they were read or saved
    bool changedOnDisk() const;
    bool reload() { return open(m_folder, m_info); }

private:
    struct Line {
        std::string text; // a comment, an empty line or a "key" line as it is
        TextCells cells;  // a row's (or a key line's) cells
    };
    void merge();
    void takeOver(size_t row); // a made row, with every made row of its key, goes into the hand file
    void declareKey(const TextCells& cells);
    static std::vector<Line> parse(const std::string& text);

    std::string m_folder, m_path, m_madePath;
    TextTableInfo m_info;
    std::vector<Line> m_made, m_lines; // m_lines: the file that changes; m_made is empty when that is the table itself
    std::vector<Row> m_rows;
    std::vector<size_t> m_removed; // lines of m_lines
    std::string m_eol = "\n";
    bool m_corrects = false, m_dirty = false;
    unsigned long long m_time = 0, m_madeTime = 0;
};

} // namespace mealkit::data
