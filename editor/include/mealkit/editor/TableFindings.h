#pragma once

// What is wrong with the new text of a definition table before MkEditor --write puts it into a project (mkcontract/Write.h). No window, no
// ImGui: the unit tests use it too.
#include "mealkit/core/Reflect.h"
#include "mealkit/data/Tables.h"
#include "mealkit/platform/Paths.h"

#include <mkcontract/Write.h>

#include <algorithm>
#include <cstdlib>
#include <string>
#include <vector>

namespace mealkit::editor {

// A table of the project, with the rows its file has now
struct ProjectTable {
    reflect::TableInfo info;
    data::TableText text;
};

inline std::vector<ProjectTable> readProjectTables(const reflect::TableList& tables, const std::string& projectDirectory) {
    std::vector<ProjectTable> out;
    for (const reflect::TableInfo& info : tables) {
        out.push_back({info, {}});
        data::readTableText(projectDirectory + "/" + assetFilePath(info.path), out.back().text);
    }
    return out;
}

// Lines of a table that can't be read: known without the game's code too. warnings: what data::readTableText said, one "line N: ..." each
inline std::vector<mkcontract::Finding> tableLineFindings(const std::string& warnings) {
    std::vector<mkcontract::Finding> out;
    for (size_t start = 0; start < warnings.size();) {
        const size_t end = std::min(warnings.find("; line ", start), warnings.size());
        const std::string one = warnings.substr(start, end - start);
        const size_t colon = one.find(": ");
        if (one.rfind("line ", 0) == 0 && colon != std::string::npos) out.push_back({true, std::atoi(one.c_str() + 5), one.substr(colon + 2)});
        else out.push_back({true, 0, one});
        start = end + 2;
    }
    return out;
}

// The rows of `table` (one of `tables`, by its place) with the text `next`: fields and values the game can't read, numbers outside their range
// (a warning, as in the game), and row references that lead nowhere, also those of the other tables to rows that are gone
inline std::vector<mkcontract::Finding> tableRowFindings(const std::vector<ProjectTable>& tables, size_t table, const data::TableText& next) {
    std::vector<mkcontract::Finding> out;
    data::TableIndexList index;
    for (size_t i = 0; i < tables.size(); ++i) index.push_back({tables[i].info.rowType, i == table ? &next.ids : &tables[i].text.ids});
    for (size_t t = 0; t < tables.size(); ++t) {
        const reflect::TypeInfo& type = *tables[t].info.rowType;
        const data::TableText& text = t == table ? next : tables[t].text;
        for (size_t i = 0; i < text.rows.size(); ++i) {
            const int line = t == table && i < text.lines.size() ? text.lines[i] : 0;
            const std::string where = (t == table ? "" : std::string(tables[t].info.path) + " ") + "row " + text.ids[i] + ": ";
            reflect::Instance row(type);
            std::string unknown;
            reflect::fromText(type, row.data(), text.rows[i], &unknown);
            if (t == table) {
                if (!unknown.empty()) out.push_back({true, line, where + unknown});
                if (const std::string range = data::rowRangeWarnings(type, row.data(), text.ids[i]); !range.empty()) out.push_back({false, line, "row " + range});
            }
            std::vector<std::string> missing;
            data::resolveRows(type, row.data(), index, &missing);
            for (const std::string& m : missing) out.push_back({true, line, where + "no such row: " + m});
        }
    }
    return out;
}

} // namespace mealkit::editor
