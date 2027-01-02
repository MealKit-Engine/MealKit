#pragma once

#include "mealkit/core/Composition.h"
#include "mealkit/data/Tables.h"

#include <algorithm>
#include <functional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The flow rows (assets/tables/flow.table, core/Composition.h) as boxes and lines, for the [Data] Event Graph page. No window here.
// An event with the same `from` is one box whatever the number of rows; each row is the line from it to the row's own action box, through
// a condition box when the row has `also`. The table stays the source: every edit below is an edit of its text.
namespace mealkit::editor {

struct EventGraph {
    struct Event {
        std::string when, from;
        std::vector<size_t> rows; // in table order; empty: an event the user added that has no action yet
    };
    struct FollowUp { // the action of a row may be what makes an event happen
        size_t row = 0, event = 0;
    };
    std::vector<Event> events;
    std::vector<FollowUp> followUps;
};

inline std::string eventKey(const std::string& when, const std::string& from) { return "event " + when + " " + from; }
inline std::string actionKey(const std::string& row) { return "row " + row; }
inline std::string conditionKey(const std::string& row) { return "also " + row; }

// "quest.completed" -> "quest", "objects.trigger.enter" -> "objects.trigger"
inline std::string systemOf(const std::string& name) {
    const size_t dot = name.rfind('.');
    return dot == std::string::npos ? std::string() : name.substr(0, dot);
}
inline std::string lastPart(const std::string& name) { return name.substr(name.rfind('.') + 1); }

// Whether `word` stands in text with nothing of a name around it
inline bool hasWord(std::string_view text, std::string_view word) {
    const auto part = [](char c) { return c == '_' || (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); };
    for (size_t at = text.find(word); !word.empty() && at != std::string_view::npos; at = text.find(word, at + 1))
        if ((at == 0 || !part(text[at - 1])) && (at + word.size() == text.size() || !part(text[at + word.size()]))) return true;
    return false;
}

// added: events without an action yet. named(system, with, from): whether the files of the system say that the thing `with` names
// (a conversation) reports the event name `from`
inline EventGraph buildEventGraph(const std::vector<const systems::FlowRow*>& rows, const std::vector<std::pair<std::string, std::string>>& added,
                                  const std::function<bool(const std::string& system, const std::string& with, const std::string& from)>& named) {
    EventGraph graph;
    const auto eventOf = [&](const std::string& when, const std::string& from) -> EventGraph::Event& {
        for (EventGraph::Event& e : graph.events)
            if (e.when == when && e.from == from) return e;
        graph.events.push_back({when, from, {}});
        return graph.events.back();
    };
    for (size_t r = 0; r < rows.size(); ++r) eventOf(rows[r]->when, rows[r]->from).rows.push_back(r);
    for (const auto& [when, from] : added) eventOf(when, from);

    for (size_t r = 0; r < rows.size(); ++r) {
        const std::string system = systemOf(rows[r]->run), &with = rows[r]->with;
        if (system.empty() || with.empty()) continue;
        for (size_t e = 0; e < graph.events.size(); ++e) {
            const EventGraph::Event& event = graph.events[e];
            // Without a name on both sides only the system would say that they belong together, and that is often wrong: scoring for a
            // team doesn't deal the teams again
            if (event.from.empty() || systemOf(event.when) != system) continue;
            // "first_quest.1" is about "first_quest"
            const bool same = with == event.from || (with.size() > event.from.size() && with[event.from.size()] == '.' && with.starts_with(event.from));
            if (same || (named && named(system, with, event.from))) graph.followUps.push_back({r, e});
        }
    }
    return graph;
}

// ---- Edits of the table's text

inline int rowIndexOf(const data::TableText& table, const std::string& id) {
    const auto at = std::find(table.ids.begin(), table.ids.end(), id);
    return at == table.ids.end() ? -1 : static_cast<int>(at - table.ids.begin());
}

// An empty value takes the cell out (the field's default)
inline bool setCell(data::TableText& table, const std::string& id, const std::string& field, const std::string& value) {
    const int row = rowIndexOf(table, id);
    if (row < 0) return false;
    reflect::TextFields& cells = table.rows[static_cast<size_t>(row)];
    const auto cell = std::find_if(cells.begin(), cells.end(), [&](const auto& c) { return c.first == field; });
    if (cell != cells.end() && !value.empty()) cell->second = value;
    else if (cell != cells.end()) cells.erase(cell);
    else if (!value.empty()) cells.emplace_back(field, value);
    return true;
}

inline bool removeRow(data::TableText& table, const std::string& id) {
    const int row = rowIndexOf(table, id);
    if (row < 0) return false;
    table.ids.erase(table.ids.begin() + row);
    table.rows.erase(table.rows.begin() + row);
    table.lines.clear();
    return true;
}

// The id of a new row from what it says: "first_quest_start" for quest.start after an event from first_quest, "roundEnd_count" without a from
inline std::string newRowId(const data::TableText& table, const std::string& when, const std::string& from, const std::string& run) {
    std::string base;
    for (const char c : (from.empty() ? lastPart(when) : from) + "_" + lastPart(run))
        base += (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ? c : '_';
    std::string id = base;
    for (int n = 2; rowIndexOf(table, id) >= 0; ++n) id = base + "_" + std::to_string(n);
    return id;
}

// Adds a row behind the last one of the same event, so what belongs together stays together in the file too. Returns its id
inline std::string addRow(data::TableText& table, const std::string& when, const std::string& from, const std::string& run, const std::string& with) {
    const std::string id = newRowId(table, when, from, run);
    const auto cell = [](const reflect::TextFields& cells, const char* field) {
        for (const auto& [name, value] : cells)
            if (name == field) return value;
        return std::string();
    };
    size_t at = table.rows.size();
    for (size_t r = 0; r < table.rows.size(); ++r)
        if (cell(table.rows[r], "when") == when && cell(table.rows[r], "from") == from) at = r + 1;
    reflect::TextFields cells;
    for (const auto& [field, value] : {std::pair<const char*, const std::string&>{"when", when}, {"from", from}, {"run", run}, {"with", with}})
        if (!value.empty()) cells.emplace_back(field, value);
    table.ids.insert(table.ids.begin() + static_cast<std::ptrdiff_t>(at), id);
    table.rows.insert(table.rows.begin() + static_cast<std::ptrdiff_t>(at), std::move(cells));
    table.lines.clear();
    return id;
}

} // namespace mealkit::editor
