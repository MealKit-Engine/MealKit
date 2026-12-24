// Vendored copy of module-data v0.1.26; change it in that repo (tools\module.ps1 update), not here.
#pragma once

#include "mealkit/data/Tables.h"

#include <mkcontract/Coedit.h>

#include <algorithm>
#include <map>
#include <string>
#include <vector>

// Table files as co-edit ops (MealKit-Contract "Co-edit ops", `table`): what an edit changed, as ops other editors apply with the same rules
// (mkcontract::coedit::TableDoc), and the other way round. The panel keeps its TableText snapshots; these functions sit between them and a session.
//   diffTableOps(file, before, after)   rows removed, inserted and moved, cells changed, added and removed
//   applyTableOp(table, op)             one op of someone else (s u i d m r) onto the table; false: the rules dropped it
//   openTableOp / replaceTableOp        the whole file as text (the first editor to open a file; a revert or CSV import)
// Header-only (no build file to change). Field values are text: the panel's own types decide what they mean.
namespace mealkit::data {

namespace tablecoedit_detail {
inline std::string docText(const TableText& table) {
    std::string out;
    for (size_t i = 0; i < table.ids.size() && i < table.rows.size(); ++i) {
        out += "row " + table.ids[i] + "\n";
        for (const auto& [path, value] : table.rows[i]) out += path + (value.empty() ? "" : " " + value) + "\n";
    }
    return out;
}

inline void fromDocText(const std::string& text, TableText& out) {
    out = {};
    size_t at = 0;
    while (at < text.size()) {
        size_t end = text.find('\n', at);
        if (end == std::string::npos) end = text.size();
        const std::string line = text.substr(at, end - at);
        at = end + 1;
        if (line.empty() || line[0] == '#' || line[0] == '@') continue;
        if (line.compare(0, 4, "row ") == 0) {
            out.ids.push_back(line.substr(4));
            out.rows.emplace_back();
            continue;
        }
        if (out.rows.empty()) continue; // lines outside rows (a tuning file) are not a table's
        const size_t space = line.find(' ');
        out.rows.back().emplace_back(line.substr(0, space), space == std::string::npos ? std::string() : line.substr(space + 1));
    }
}

inline mkcontract::coedit::Op makeOp(const std::string& file, char how, const std::vector<std::string>& parts) {
    mkcontract::coedit::Op op;
    op.type = mkcontract::coedit::OpType::Table;
    op.key = file;
    op.how = std::string(1, how);
    op.value = mkcontract::coedit::tableParts(parts);
    return op;
}

inline std::string linesText(const reflect::TextFields& fields) {
    std::string out;
    for (const auto& [path, value] : fields) out += (out.empty() ? "" : "\n") + path + (value.empty() ? "" : " " + value);
    return out;
}
} // namespace tablecoedit_detail

inline mkcontract::coedit::Op openTableOp(const std::string& file, const TableText& table) {
    mkcontract::coedit::Op op;
    op.type = mkcontract::coedit::OpType::Table;
    op.key = file;
    op.how = "o";
    op.value = tablecoedit_detail::docText(table);
    return op;
}

inline mkcontract::coedit::Op replaceTableOp(const std::string& file, const TableText& table) {
    mkcontract::coedit::Op op = openTableOp(file, table);
    op.how = "r";
    return op;
}

// The table as the server's file text is: what a newcomer's `table` message carries
inline bool tableFromFileText(const std::string& text, TableText& out) {
    mkcontract::coedit::TableDoc doc;
    std::string error;
    if (!doc.parse(text, error)) return false;
    tablecoedit_detail::fromDocText(doc.text(), out);
    return true;
}

inline bool applyTableOp(TableText& table, const mkcontract::coedit::Op& op) {
    using namespace mkcontract::coedit;
    if (op.type != OpType::Table || op.how.size() != 1 || op.how[0] == 'o') return false;
    TableDoc doc;
    std::string error;
    if (!doc.parse(tablecoedit_detail::docText(table), error) || !doc.apply(op)) return false;
    tablecoedit_detail::fromDocText(doc.text(), table);
    table.lines.clear();
    return true;
}

inline std::vector<mkcontract::coedit::Op> diffTableOps(const std::string& file, const TableText& before, const TableText& after) {
    using tablecoedit_detail::makeOp;
    std::vector<mkcontract::coedit::Op> ops;
    const auto find = [](const std::vector<std::string>& ids, const std::string& id) { return std::find(ids.begin(), ids.end(), id) - ids.begin(); };
    std::vector<std::string> order = before.ids; // the rows as they are while the ops are applied
    const auto rowOf = [](const TableText& t, const std::string& id) -> const reflect::TextFields* {
        for (size_t i = 0; i < t.ids.size(); ++i)
            if (t.ids[i] == id) return &t.rows[i];
        return nullptr;
    };
    for (const std::string& id : before.ids) // removed
        if (!rowOf(after, id)) {
            ops.push_back(makeOp(file, 'd', {id}));
            order.erase(order.begin() + find(order, id));
        }
    for (size_t k = 0; k < after.ids.size(); ++k) { // inserted and moved: order[0..k) is already after[0..k)
        const std::string& id = after.ids[k];
        const std::string next = k < order.size() ? order[k] : std::string();
        if (!rowOf(before, id)) {
            ops.push_back(makeOp(file, 'i', {id, next, tablecoedit_detail::linesText(after.rows[k])}));
            order.insert(order.begin() + static_cast<std::ptrdiff_t>(k), id);
        } else if (k >= order.size() || order[k] != id) {
            ops.push_back(makeOp(file, 'm', {id, next}));
            order.erase(order.begin() + find(order, id));
            order.insert(order.begin() + static_cast<std::ptrdiff_t>(k), id);
        }
    }
    for (size_t k = 0; k < after.ids.size(); ++k) { // cells of the rows that were there
        const reflect::TextFields* old = rowOf(before, after.ids[k]);
        if (!old) continue;
        for (const auto& [path, value] : after.rows[k]) {
            const auto at = std::find_if(old->begin(), old->end(), [&](const auto& l) { return l.first == path; });
            if (at == old->end() || at->second != value) ops.push_back(makeOp(file, 's', {after.ids[k], path, value}));
        }
        for (const auto& [path, value] : *old) {
            const auto at = std::find_if(after.rows[k].begin(), after.rows[k].end(), [&](const auto& l) { return l.first == path; });
            if (at == after.rows[k].end()) ops.push_back(makeOp(file, 'u', {after.ids[k], path}));
        }
    }
    return ops;
}

// ---- Tuning files (game.tuning, view.tuning): one list of "path value" lines, the table's row "" (outside any row)
inline std::string tuningDocText(const reflect::TextFields& fields) {
    std::string out;
    for (const auto& [path, value] : fields) out += path + (value.empty() ? "" : " " + value) + "\n";
    return out;
}

inline reflect::TextFields tuningFromDocText(const std::string& text) {
    reflect::TextFields fields;
    size_t at = 0;
    while (at < text.size()) {
        size_t end = text.find('\n', at);
        if (end == std::string::npos) end = text.size();
        const std::string line = text.substr(at, end - at);
        at = end + 1;
        if (line.empty() || line[0] == '#' || line[0] == '@' || line.compare(0, 4, "row ") == 0) continue;
        const size_t space = line.find(' ');
        fields.emplace_back(line.substr(0, space), space == std::string::npos ? std::string() : line.substr(space + 1));
    }
    return fields;
}

inline mkcontract::coedit::Op openTuningOp(const std::string& file, const reflect::TextFields& fields) {
    mkcontract::coedit::Op op;
    op.type = mkcontract::coedit::OpType::Table;
    op.key = file;
    op.how = "o";
    op.value = tuningDocText(fields);
    return op;
}

inline bool applyTuningOp(reflect::TextFields& fields, const mkcontract::coedit::Op& op) {
    using namespace mkcontract::coedit;
    if (op.type != OpType::Table || op.how.size() != 1 || op.how[0] == 'o') return false;
    TableDoc doc;
    std::string error;
    if (!doc.parse(tuningDocText(fields), error) || !doc.apply(op)) return false;
    fields = tuningFromDocText(doc.text());
    return true;
}

inline std::vector<mkcontract::coedit::Op> diffTuningOps(const std::string& file, const reflect::TextFields& before, const reflect::TextFields& after) {
    using tablecoedit_detail::makeOp;
    std::vector<mkcontract::coedit::Op> ops;
    const auto valueOf = [](const reflect::TextFields& f, const std::string& path) -> const std::string* {
        for (const auto& l : f)
            if (l.first == path) return &l.second;
        return nullptr;
    };
    for (const auto& [path, value] : after) {
        const std::string* old = valueOf(before, path);
        if (!old || *old != value) ops.push_back(makeOp(file, 's', {"", path, value}));
    }
    for (const auto& [path, value] : before)
        if (!valueOf(after, path)) ops.push_back(makeOp(file, 'u', {"", path}));
    return ops;
}

} // namespace mealkit::data
