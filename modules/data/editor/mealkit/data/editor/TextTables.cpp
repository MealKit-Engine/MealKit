// Vendored copy of module-data v0.1.29; change it in that repo (tools\module.ps1 update), not here.
#include "mealkit/data/editor/TextTables.h"

#include "mealkit/editor/FieldEditor.h"
#include "mealkit/editor/ImGuiLayer.h"
#include "mealkit/editor/Strings.h"
#include "mealkit/platform/Paths.h"

#include <mkkit/Style.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>

#include <imgui.h>

namespace mealkit::editor {
namespace {

constexpr int kMaxColumns = 62; // const-ok: ImGui tables hold 64 with ours

// "#rrggbb" or "#rrggbbaa"
bool colourOf(const std::string& cell, f32 out[4]) {
    if ((cell.size() != 7 && cell.size() != 9) || cell[0] != '#') return false;
    out[3] = 1.0f;
    for (size_t i = 1; i < cell.size(); i += 2) {
        if (!std::isxdigit(static_cast<unsigned char>(cell[i])) || !std::isxdigit(static_cast<unsigned char>(cell[i + 1]))) return false;
        out[i / 2] = static_cast<f32>(std::strtol(cell.substr(i, 2).c_str(), nullptr, 16)) / 255.0f;
    }
    return true;
}

std::string colourText(const f32 c[4], bool alpha) {
    char text[16];
    const auto byte = [&](int i) { return static_cast<unsigned>(std::clamp(c[i], 0.0f, 1.0f) * 255.0f + 0.5f); };
    if (alpha) std::snprintf(text, sizeof(text), "#%02x%02x%02x%02x", byte(0), byte(1), byte(2), byte(3));
    else std::snprintf(text, sizeof(text), "#%02x%02x%02x", byte(0), byte(1), byte(2));
    return text;
}

// A cell's box. The new text once typing ends (Enter, Tab or a click elsewhere)
bool cellInput(const char* id, const std::string& cell, bool readOnly, std::string& out) {
    std::vector<char> text(cell.begin(), cell.end());
    text.resize(cell.size() + 512); // const-ok: room to type
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::InputText(id, text.data(), text.size(), readOnly ? ImGuiInputTextFlags_ReadOnly : ImGuiInputTextFlags_None);
    if (readOnly || !ImGui::IsItemDeactivatedAfterEdit()) return false;
    out = text.data();
    return out != cell;
}

const data::TextColumn* columnOf(const data::TextRowKind* kind, size_t column) {
    return kind && column < kind->columns.size() ? &kind->columns[column] : nullptr;
}

std::string columnTitle(const data::TextColumn* c, size_t column) {
    if (!c) return std::to_string(column + 1);
    return c->unit.empty() ? c->name : c->name + " (" + c->unit + ")";
}

void columnTip(const data::TextColumn* c, size_t column) {
    if (!c || !ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) return;
    ImGui::SetTooltip(c->about.empty() ? "%s" : "%s\n%s", columnTitle(c, column).c_str(), c->about.c_str());
}

} // namespace

void TextTables::setProjectDirectory(const std::string& directory) {
    m_projectDir = directory;
    m_docs.clear();
    m_problems.clear();
    if (directory.empty()) return;
    for (const std::string& folder : listDirectories(directory)) {
        const std::string list = directory + "/" + folder + "/tables.txt";
        std::string text, errors;
        if (folder[0] == '.' || folder == "build" || !readTextFile(nativePath(list), text) || text.rfind("@format text-tables", 0) != 0) continue;
        for (data::TextTableInfo& info : data::readTextTableInfos(text, &errors)) {
            Doc doc;
            doc.name = folder + "/" + info.file;
            doc.folder = directory + "/" + folder;
            open(doc, std::move(info));
            m_docs.push_back(std::move(doc));
        }
        if (!errors.empty()) m_problems.push_back(folder + "/tables.txt " + errors);
    }
}

void TextTables::open(Doc& doc, data::TextTableInfo info) {
    doc.problem = doc.table.open(doc.folder, std::move(info)) ? std::string() : trf("Could not read %s", doc.name.c_str());
    if (doc.kind < 0 && doc.table.info().kinds.size() > 1) doc.kind = 0; // rows of several shapes: one at a time, under their own headers
    doc.undo.reset(doc.table.text());
    rebuild(doc);
}

bool TextTables::dirty() const {
    return std::any_of(m_docs.begin(), m_docs.end(), [](const Doc& d) { return d.table.dirty(); });
}

void TextTables::rebuild(Doc& doc) {
    doc.ids.clear();
    for (const data::TextTable::Row& r : doc.table.rows()) {
        std::string id;
        const data::TextRowKind* kind = doc.table.info().kindOf(r.cells);
        for (size_t i = 0; i < std::min(kind ? kind->keys : 1, r.cells.size()); ++i) id += (i ? " " : "") + r.cells[i];
        doc.ids.push_back(std::move(id));
    }
    doc.shownFor = "\n"; // again
    doc.selected = std::min(doc.selected, static_cast<int>(doc.ids.size()) - 1);
}

void TextTables::changed(Doc& doc) {
    doc.status.clear();
    doc.undo.mark();
    rebuild(doc);
}

void TextTables::settle(Doc& doc) {
    doc.undo.settle(ImGui::IsAnyItemActive(), [&] { return doc.table.text(); });
}

void TextTables::selectRow(int which, int row) {
    Doc& doc = at(which);
    doc.selected = doc.scrollTo = row;
    m_filter[0] = 0;
    doc.kind = -1;
}

void TextTables::step(int which, bool back) {
    std::string text;
    Doc& doc = at(which);
    if (!doc.undo.step(back, text)) return;
    doc.table.setText(text);
    rebuild(doc);
}

bool TextTables::save(int which) {
    Doc& doc = at(which);
    const bool ok = doc.table.save();
    const std::string file = doc.table.corrects() ? "hand/" + doc.table.info().file : doc.table.info().file;
    doc.status = ok ? trf("Saved %s", file.c_str()) : trf("Could not save %s", file.c_str());
    return ok;
}

bool TextTables::saveAll(std::string* status) {
    bool ok = true;
    for (int i = 0; i < count(); ++i) {
        if (!dirty(i)) continue;
        ok = save(i) && ok;
        if (status) *status = at(i).status;
    }
    return ok;
}

void TextTables::revert(int which) {
    Doc& doc = at(which);
    data::SnapshotUndo<std::string> history = doc.undo;
    data::TextTableInfo info = doc.table.info();
    std::string text; // the columns may be described anew
    if (readTextFile(nativePath(doc.folder + "/tables.txt"), text))
        for (data::TextTableInfo& now : data::readTextTableInfos(text))
            if (now.file == info.file) info = now;
    open(doc, info);
    if (doc.kind >= static_cast<int>(doc.table.info().kinds.size())) doc.kind = -1;
    doc.undo = std::move(history);
    doc.undo.mark();
}

bool TextTables::unsavedText(int which, std::string& path, std::string& text) const {
    const Doc& doc = at(which);
    if (!doc.table.dirty()) return false;
    path = doc.table.path();
    text = doc.table.text();
    return true;
}

bool TextTables::recoverText(const std::string& path, const std::string& text) {
    for (Doc& doc : m_docs) {
        if (doc.table.path() != path) continue;
        doc.undo.settle(false, [&] { return doc.table.text(); }); // an edit that is still open is a step of its own
        doc.table.setText(text);
        changed(doc);
        doc.undo.settle(false, [&] { return doc.table.text(); });
        return true;
    }
    return false;
}

void TextTables::collectProblems(int firstIndex, std::vector<std::pair<int, std::string>>& out) const {
    for (const std::string& p : m_problems) out.emplace_back(firstIndex, p);
    for (int i = 0; i < count(); ++i)
        if (!at(i).problem.empty()) out.emplace_back(firstIndex + i, at(i).problem);
}

void TextTables::draw(int which, bool rowPane) {
    Doc& doc = at(which);
    // The game's preview and the tools write these files too
    if (ImGui::GetTime() >= doc.nextLook) {
        doc.nextLook = ImGui::GetTime() + 0.5; // const-ok: a save elsewhere shows at once
        if (doc.table.changedOnDisk()) {
            if (doc.table.dirty()) {
                doc.status = tr("Another program changed the file: saving here writes over it, Reload from File takes it");
            } else {
                const std::string before = doc.table.text();
                doc.table.reload();
                if (doc.table.text() != before) doc.undo.reset(doc.table.text());
                rebuild(doc);
            }
        }
    }
    if (!doc.problem.empty()) ImGui::TextColored(mkkit::warning(), "%s", doc.problem.c_str());
    drawToolbar(doc);
    const bool pane = rowPane && doc.selected >= 0;
    drawCells(doc, pane ? -ImGui::GetContentRegionAvail().y * 0.35f : 0.0f);
    if (pane) {
        if (ImGui::BeginChild("##textRow")) drawSelectedRow(which);
        ImGui::EndChild();
    }
    settle(doc);
}

void TextTables::drawToolbar(Doc& doc) {
    data::TextTable& t = doc.table;
    const f32 groupGap = ImGui::GetStyle().ItemSpacing.x * 3.0f;
    const int which = static_cast<int>(&doc - m_docs.data());
    ImGui::BeginDisabled(!t.dirty());
    if (iconButton(icon::kSave, t.dirty() ? tr("Save") : iconTip(tr("Save"), tr("Nothing to save")).c_str())) save(which);
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (iconButton(icon::kRefresh, iconTip(tr("Reload from File"), tr("Drops unsaved edits; Undo brings them back")).c_str())) revert(which);

    const bool hasRow = doc.selected >= 0 && doc.selected < static_cast<int>(t.rows().size());
    const size_t row = hasRow ? static_cast<size_t>(doc.selected) : t.rows().size();
    ImGui::SameLine(0.0f, groupGap);
    // A new row is a copy of the chosen one: its cells show what goes where. In a hand file it stands at the end
    ImGui::BeginDisabled(!hasRow);
    if (iconButton(icon::kCopy, hasRow ? tr("Duplicate") : iconTip(tr("Duplicate"), tr("Select a row first")).c_str())) {
        data::TextCells cells = t.rows()[row].cells;
        const size_t n = t.keysOf(cells);
        for (int i = 2; std::any_of(t.rows().begin(), t.rows().end(), [&](const auto& r) { return r.cells.size() >= n && std::equal(r.cells.begin(), r.cells.begin() + static_cast<std::ptrdiff_t>(n), cells.begin()); }); ++i)
            cells[n - 1] = t.rows()[row].cells[n - 1] + "_" + std::to_string(i);
        if (t.insert(row, cells)) {
            changed(doc);
            for (size_t i = 0; i < t.rows().size(); ++i)
                if (t.rows()[i].cells == cells) doc.selected = doc.scrollTo = static_cast<int>(i);
        }
    }
    ImGui::SameLine();
    if (iconButton(icon::kTrash, hasRow ? tr("Delete") : iconTip(tr("Delete"), tr("Select a row first")).c_str()) && t.remove(row)) changed(doc);
    ImGui::EndDisabled();
    if (t.corrects()) {
        const bool covers = doc.selected >= 0 && doc.selected < static_cast<int>(t.rows().size()) && t.rows()[static_cast<size_t>(doc.selected)].covers;
        ImGui::SameLine();
        ImGui::BeginDisabled(!covers);
        if (iconButton(icon::kReset, iconTip(tr("Back to the tool's row"), covers ? tr("Takes the rows written by hand for this key out") : tr("Select a row written by hand over the tool's first")).c_str()) &&
            t.restore(static_cast<size_t>(doc.selected)))
            changed(doc);
        ImGui::EndDisabled();
        if (t.removedCount()) {
            ImGui::SameLine();
            if (iconValueButton(icon::kTrash, std::to_string(t.removedCount()), tr("The tool's rows that were deleted here: click to bring them back")) && t.restoreRemoved()) changed(doc);
        }
    }
    ImGui::SameLine(0.0f, groupGap);
    ImGui::AlignTextToFramePadding();
    ImGui::TextDisabled("%s", icon::kInfo);
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) {
        std::string about = t.info().about;
        if (!t.info().madeBy.empty()) about += (about.empty() ? "" : "\n") + trf("Written by %s", t.info().madeBy.c_str());
        if (t.corrects()) about += (about.empty() ? "" : "\n") + trf("What you change goes to %s, which no tool writes; those rows are tinted", ("hand/" + t.info().file).c_str());
        ImGui::SetTooltip("%s", about.empty() ? doc.name.c_str() : about.c_str());
    }
    ImGui::SameLine();
    const std::vector<data::TextRowKind>& kinds = t.info().kinds;
    if (kinds.size() > 1) {
        const auto label = [&](int k) { return k < 0 ? std::string(tr("All rows")) : kinds[static_cast<size_t>(k)].first.empty() ? std::string(tr("Other rows")) : kinds[static_cast<size_t>(k)].first; };
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 9.0f);
        if (ImGui::BeginCombo("##kind", label(doc.kind).c_str())) {
            for (int k = -1; k < static_cast<int>(kinds.size()); ++k)
                if (ImGui::Selectable((label(k) + "##" + std::to_string(k)).c_str(), k == doc.kind)) doc.kind = k;
            ImGui::EndCombo();
        }
        ImGui::SameLine();
    }
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 14.0f);
    ImGui::InputTextWithHint("##textFilter", tr("Filter rows"), m_filter, sizeof(m_filter));
    if (!doc.status.empty()) { // beside the filter, so that the rows stay where they are
        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();
        ImGui::TextDisabled("%s", doc.status.c_str());
    }
}

void TextTables::drawCells(Doc& doc, f32 height) {
    data::TextTable& t = doc.table;
    const data::TextTableInfo& info = t.info();
    if (const std::string now = std::to_string(doc.kind) + " " + m_filter; doc.shownFor != now) {
        doc.shownFor = now;
        doc.shown.clear();
        const std::string needle = m_filter;
        const auto has = [&](const std::string& cell) {
            return std::search(cell.begin(), cell.end(), needle.begin(), needle.end(), [](char a, char b) { return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b)); }) != cell.end();
        };
        for (size_t i = 0; i < t.rows().size(); ++i) {
            const data::TextCells& c = t.rows()[i].cells;
            if (doc.kind >= 0 && info.kindOf(c) != &info.kinds[static_cast<size_t>(doc.kind)]) continue;
            if (needle.empty() || std::any_of(c.begin(), c.end(), has)) doc.shown.push_back(static_cast<int>(i));
        }
    }
    // All rows of a table with several kinds: the headers are the chosen row's
    const data::TextRowKind* kind = doc.kind >= 0 ? &info.kinds[static_cast<size_t>(doc.kind)] : nullptr;
    if (!kind && doc.selected >= 0) kind = info.kindOf(t.rows()[static_cast<size_t>(doc.selected)].cells);
    if (!kind && info.kinds.size() == 1) kind = &info.kinds[0];
    size_t cells = kind ? kind->columns.size() : 0;
    for (int i : doc.shown) cells = std::max(cells, t.rows()[static_cast<size_t>(i)].cells.size());
    const int columns = std::min(static_cast<int>(cells), kMaxColumns);
    const ImGuiTableFlags flags = ImGuiTableFlags_ScrollX | ImGuiTableFlags_ScrollY | ImGuiTableFlags_Resizable | ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingFixedFit;
    if (columns == 0 || !ImGui::BeginTable("##textRows", columns + 1, flags, ImVec2(0.0f, height))) return;
    ImGui::TableSetupScrollFreeze(2, 1);
    ImGui::TableSetupColumn("#", ImGuiTableColumnFlags_WidthFixed, ImGui::CalcTextSize("00000").x);
    for (int c = 0; c < columns; ++c) {
        // As wide as the first rows need
        f32 width = ImGui::CalcTextSize(columnTitle(columnOf(kind, static_cast<size_t>(c)), static_cast<size_t>(c)).c_str()).x;
        for (size_t i = 0; i < std::min<size_t>(doc.shown.size(), 20); ++i) // const-ok: enough to see
            if (const data::TextCells& row = t.rows()[static_cast<size_t>(doc.shown[i])].cells; static_cast<size_t>(c) < row.size()) {
                f32 colour[4];
                const std::string& cell = row[static_cast<size_t>(c)];
                width = std::max(width, ImGui::CalcTextSize(cell.c_str()).x + (colourOf(cell, colour) ? ImGui::GetFontSize() * 1.5f : 0.0f)); // its swatch
            }
        const f32 em = ImGui::GetFontSize();
        ImGui::TableSetupColumn(("##c" + std::to_string(c)).c_str(), ImGuiTableColumnFlags_WidthFixed, std::clamp(width + em * 1.5f, em * 4.0f, em * 24.0f));
    }
    ImGui::TableNextRow(ImGuiTableRowFlags_Headers);
    ImGui::TableSetColumnIndex(0);
    ImGui::TableHeader("#");
    for (int c = 0; c < columns; ++c) {
        ImGui::TableSetColumnIndex(c + 1);
        const data::TextColumn* column = columnOf(kind, static_cast<size_t>(c));
        ImGui::TableHeader((columnTitle(column, static_cast<size_t>(c)) + "##h" + std::to_string(c)).c_str());
        columnTip(column, static_cast<size_t>(c));
    }
    int editRow = -1;
    size_t editColumn = 0;
    std::string value;
    ImGuiListClipper clipper;
    clipper.Begin(static_cast<int>(doc.shown.size()), ImGui::GetFrameHeight() + ImGui::GetStyle().CellPadding.y * 2.0f);
    const auto wanted = std::find(doc.shown.begin(), doc.shown.end(), doc.scrollTo);
    if (doc.scrollTo >= 0 && wanted != doc.shown.end()) clipper.IncludeItemByIndex(static_cast<int>(wanted - doc.shown.begin()));
    ImVec4 tint = mkkit::accent();
    tint.w = 0.18f;
    ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.0f, 0.0f, 0.0f, 0.0f)); // the row's colour shows through
    while (clipper.Step())
        for (int s = clipper.DisplayStart; s < clipper.DisplayEnd; ++s) {
            const int i = doc.shown[static_cast<size_t>(s)];
            const data::TextTable::Row& row = t.rows()[static_cast<size_t>(i)];
            ImGui::PushID(i);
            ImGui::TableNextRow();
            if (t.corrects() && row.hand) ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg1, ImGui::GetColorU32(tint));
            ImGui::TableSetColumnIndex(0);
            ImGui::AlignTextToFramePadding();
            if (ImGui::Selectable(std::to_string(i + 1).c_str(), i == doc.selected)) doc.selected = i;
            if (t.corrects() && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
                ImGui::SetTooltip("%s", (!row.hand    ? trf("The tool's row (line %zu)", row.line + 1)
                                         : row.covers ? trf("Written by hand over the tool's row (hand/, line %zu)", row.line + 1)
                                                      : trf("Written by hand (hand/, line %zu)", row.line + 1)).c_str());
            if (i == doc.scrollTo) {
                ImGui::SetScrollHereY(0.5f);
                doc.scrollTo = -1;
            }
            for (int c = 0; c < columns; ++c) {
                const size_t column = static_cast<size_t>(c);
                ImGui::TableSetColumnIndex(c + 1);
                const std::string cell = column < row.cells.size() ? row.cells[column] : std::string();
                f32 colour[4];
                if (colourOf(cell, colour)) {
                    const f32 side = ImGui::GetFontSize();
                    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + ImGui::GetStyle().FramePadding.y);
                    ImGui::ColorButton("##colour", ImVec4(colour[0], colour[1], colour[2], colour[3]), ImGuiColorEditFlags_NoTooltip | ImGuiColorEditFlags_AlphaPreview, ImVec2(side, side));
                    if (ImGui::IsItemClicked()) doc.selected = i; // the picker is in the row's fields
                    ImGui::SameLine(0.0f, 0.0f);
                    ImGui::SetCursorPosY(ImGui::GetCursorPosY() - ImGui::GetStyle().FramePadding.y);
                }
                ImGui::PushID(c);
                if (cellInput("##cell", cell, !t.canSet(static_cast<size_t>(i), column), value)) editRow = i, editColumn = column;
                if (ImGui::IsItemActivated()) doc.selected = i;
                ImGui::PopID();
            }
            ImGui::PopID();
        }
    ImGui::PopStyleColor();
    ImGui::EndTable();
    if (editRow >= 0 && t.set(static_cast<size_t>(editRow), editColumn, value)) changed(doc); // after the loop: the rows are made again
}

bool TextTables::drawSelectedRow(int which) {
    Doc& doc = at(which);
    data::TextTable& t = doc.table;
    if (doc.selected < 0 || doc.selected >= static_cast<int>(t.rows().size())) return false;
    const size_t row = static_cast<size_t>(doc.selected);
    const data::TextTable::Row now = t.rows()[row];
    const data::TextRowKind* kind = t.info().kindOf(now.cells);
    ImGui::PushID(which);
    if (t.corrects()) ImGui::TextDisabled("%s", !now.hand ? tr("The tool's row: a change here is written by hand over it") : now.covers ? tr("Written by hand over the tool's row") : tr("Written by hand"));
    const size_t columns = std::max(now.cells.size(), kind ? kind->columns.size() : 0);
    bool edited = false;
    if (ImGui::BeginTable("##fields", 2, ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn("name", ImGuiTableColumnFlags_WidthStretch, 0.4f);
        ImGui::TableSetupColumn("value", ImGuiTableColumnFlags_WidthStretch, 0.6f);
        for (size_t c = 0; c < columns && !edited; ++c) {
            const data::TextColumn* column = columnOf(kind, c);
            const std::string cell = c < now.cells.size() ? now.cells[c] : std::string();
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(columnTitle(column, c).c_str());
            columnTip(column, c);
            ImGui::TableSetColumnIndex(1);
            ImGui::PushID(static_cast<int>(c));
            const bool readOnly = !t.canSet(row, c);
            f32 colour[4];
            std::string value;
            if (!readOnly && colourOf(cell, colour)) {
                if (colorEdit("##value", colour, cell.size() == 9)) edited = t.set(row, c, colourText(colour, cell.size() == 9));
            } else if (cellInput("##value", cell, readOnly, value)) {
                edited = t.set(row, c, value);
            }
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    ImGui::PopID();
    if (edited) changed(doc);
    settle(doc);
    return true;
}

} // namespace mealkit::editor
