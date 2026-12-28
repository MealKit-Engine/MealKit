#include "mealkit/editor/app/Editor.h"
#include "mealkit/editor/builds/SharedBuild.h"
#include "mealkit/editor/app/EditorColors.h"
#include "mealkit/editor/Strings.h"
#include "mealkit/core/Log.h"
#include "mealkit/data/Tables.h"
#include "mealkit/platform/Paths.h"

#include <imgui.h>

#include <algorithm>

// The [Data] Composition page (engine docs/MODULES.md "Composition"): which systems each kind has (read only here), the
// order they step (changed with the arrows, written to assets/game.compose) and what the match would refuse, with a button for every
// mistake the editor knows a fix for (core/CompositionFix.h). During solo play the changes go into the running match (updateLiveRules)
namespace mealkit::editor {
namespace {

constexpr const char* kFlowTable = "tables/flow.table";

bool uses(const systems::Composition& composition, const char* system) {
    return std::any_of(composition.kinds.begin(), composition.kinds.end(), [&](const systems::Composition::Kind& k) {
        return std::any_of(k.uses.begin(), k.uses.end(), [&](const systems::Composition::Use& u) { return u.system == system; });
    });
}

// "system.event" or "system.action" names of the systems the composition uses
std::vector<std::string> names(const std::vector<systems::Info>& list, const systems::Composition& composition, bool actions) {
    std::vector<std::string> out;
    for (const systems::Info& info : list) {
        if (!uses(composition, info.name)) continue;
        for (const char* name : actions ? info.actions : info.events) out.push_back(std::string(info.name) + "." + name);
    }
    return out;
}

std::string fixLabel(const systems::Fix& fix) {
    using Type = systems::Fix::Type;
    const char* name = fix.name.c_str();
    switch (fix.type) {
    case Type::UseName: return trf("Use '%s'", name);
    case Type::RemoveSystem: return trf("Remove '%s'", name);
    case Type::MoveToMatch: return tr("Move to the match");
    case Type::DefaultValue: return tr("Use the default value");
    case Type::AddToOrder: return tr("Add to the order");
    case Type::RemoveFromOrder: return tr("Remove from the order");
    case Type::MoveInOrder: return trf("Step '%s' earlier", name);
    case Type::DeleteRow: return trf("Delete the row '%s'", name);
    case Type::ForEveryone: return tr("Do it to everyone");
    case Type::ClearField: return tr("Clear the cell");
    }
    return {};
}

// One cell of a row, or without a field the whole row (deleted). false: the row is gone
bool changeRow(data::TableText& table, const std::string& row, const std::string& field, const std::string& value) {
    const auto at = std::find(table.ids.begin(), table.ids.end(), row);
    if (at == table.ids.end()) return false;
    const auto index = at - table.ids.begin();
    if (field.empty()) {
        table.ids.erase(at);
        table.rows.erase(table.rows.begin() + index);
        table.lines.clear();
        return true;
    }
    reflect::TextFields& cells = table.rows[static_cast<size_t>(index)];
    const auto cell = std::find_if(cells.begin(), cells.end(), [&](const auto& c) { return c.first == field; });
    if (cell == cells.end()) cells.emplace_back(field, value);
    else if (value.empty()) cells.erase(cell);
    else cell->second = value;
    return true;
}

void addNames(std::vector<std::string>& to, const std::vector<std::string>& names) {
    for (const std::string& name : names)
        if (!name.empty() && std::find(to.begin(), to.end(), name) == to.end()) to.push_back(name);
}

} // namespace

void Editor::readComposition() {
    CompositionState& state = m_composition;
    const std::string root = asset::ModelCache::assetsRoot();
    state.path = root + MEALKIT_SEP "game.compose";
    state.mistakes.clear();
    state.fixes.clear();
    state.froms.clear();
    state.withs.clear();
    state.note.clear();
    state.data = {};
    state.dirty = false;
    if (state.kits.empty()) state.kits = readKits(m_engineDirectory);
    state.present = !root.empty() && readTextFile(state.path, state.source);
    if (!state.present) return;
    if (!systems::parseComposition(state.source, "game.compose", state.data, state.mistakes)) return;

    // Flow rows as saved (the match reads the file)
    std::vector<const systems::FlowRow*> rows;
    data::TableData table;
    if (m_tableList)
        for (const reflect::TableInfo& info : *m_tableList)
            if (std::strcmp(info.path, kFlowTable) == 0 && std::strcmp(info.rowType->name, "FlowRow") == 0)
                data::loadTableData(*info.rowType, root + MEALKIT_SEP + kFlowTable, table);
    for (const reflect::Instance& row : table.rows) {
        rows.push_back(static_cast<const systems::FlowRow*>(row.data()));
        addNames(state.froms, {rows.back()->from});
    }

    if (!m_systems) return; // no game code yet: nothing to check against
    for (const systems::Info& info : *m_systems) { // names the systems' own files define: conversations, the events in them
        if (!info.load || !uses(state.data, info.name)) continue;
        const systems::FileNames files = systems::fileNames(info);
        addNames(state.froms, files.events);
        addNames(state.withs, files.with);
    }
    systems::Runner::check(*m_systems, state.data, rows, table.ids, state.mistakes);
    for (const systems::Mistake& mistake : state.mistakes) state.fixes.push_back(systems::fixesFor(mistake, *m_systems, state.data, state.source));
    if (!state.mistakes.empty() && !hasCompiler())
        state.note = tr("This game code may be older than the project: ask a programmer to publish a new one.");
}

int Editor::flowTableDoc() const {
    for (int i = 0; m_tables && i < m_tables->docCount(); ++i)
        if (m_tables->docName(i) == kFlowTable) return i;
    return -1;
}

void Editor::compositionFilesChanged() {
    m_composition.dirty = true;
    // The open table would write its old rows over the kit's at the next save (drawKits asks to save it first)
    if (const int doc = flowTableDoc(); doc >= 0) m_tables->revertDoc(doc);
}

// Ready-made sets of modules (docs/MODULES.md "Kits"): the button adds the modules, their settings, wires and flow rows, and
// the game code is built again
void Editor::drawKits(bool editing) {
    const CompositionState& state = m_composition;
    if (state.kits.empty()) return;
    ImGui::SeparatorText(tr("Kits"));
    const int flow = flowTableDoc();
    const bool unsaved = flow >= 0 && m_tables->docDirty(flow);
    ImGui::BeginDisabled(!editing || unsaved || m_modulesPanel.busy() || m_buildPanel.running());
    for (const ModuleKit& kit : state.kits) {
        ImGui::PushID(kit.name.c_str());
        const bool clicked = ImGui::SmallButton(trf("Add %s", kit.title.c_str()).c_str());
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
            ImGui::SetTooltip("%s\n%s", kit.summary.c_str(), unsaved ? tr("Save the flow table first: a kit adds rows to it.") : kit.modules.c_str());
        if (clicked && !kit.kind.empty()) m_modulesPanel.addKit(kit, kit.kind, m_project.directory, m_engineDirectory);
        else if (clicked) ImGui::OpenPopup("##kinds");
        if (ImGui::BeginPopup("##kinds")) {
            ImGui::TextDisabled("%s", tr("Add to which kind?"));
            for (const systems::Composition::Kind& kind : state.data.kinds)
                if (kind.name != systems::kMatchKind && ImGui::MenuItem(kind.name.c_str()))
                    m_modulesPanel.addKit(kit, kind.name, m_project.directory, m_engineDirectory);
            ImGui::EndPopup();
        }
        ImGui::PopID();
    }
    ImGui::EndDisabled();
}

std::vector<std::string> Editor::pickList(const std::string& name) const {
    if (name == "flow.from") return m_composition.froms;
    if (name == "flow.with") return m_composition.withs;
    if (!m_systems) return {};
    if (name == "flow.when") return names(*m_systems, m_composition.data, false);
    if (name == "flow.run") return names(*m_systems, m_composition.data, true);
    return {};
}

void Editor::applyFix(const systems::Fix& fix) {
    m_composition.dirty = true;
    if (!fix.compose.empty()) {
        if (!writeTextFile(m_composition.path, fix.compose)) MEALKIT_ERROR("Cannot write %s", m_composition.path.c_str());
        return;
    }
    // A row of the flow table: the file changes and the open page reads it again (which can be undone there)
    const std::string path = data::findTableFile(kFlowTable);
    data::TableText table;
    if (path.empty() || !data::readTableText(path, table)) return;
    if (!changeRow(table, fix.row, fix.field, fix.value)) return;
    if (!data::writeTableText(path, table, "FlowRow")) MEALKIT_ERROR("Cannot write %s", path.c_str());
    if (const int doc = flowTableDoc(); doc >= 0) m_tables->revertDoc(doc);
}

void Editor::drawCompositionPage(bool editing) {
    if (m_composition.dirty) readComposition();
    CompositionState& state = m_composition;
    if (!state.present) {
        ImGui::TextDisabled("%s", tr("This project has no assets/game.compose."));
        return;
    }
    if (!m_systems) ImGui::TextDisabled("%s", tr("Load the game code to check the composition."));
    // The fix is the whole change, so a press needs nothing else. Unsaved rows of the flow table would be lost to a fix of it
    const int flow = flowTableDoc();
    const bool unsaved = flow >= 0 && m_tables->docDirty(flow);
    const systems::Fix* chosen = nullptr;
    for (size_t i = 0; i < state.mistakes.size(); ++i) {
        ImGui::PushStyleColor(ImGuiCol_Text, color::kDanger);
        ImGui::TextWrapped("%s", state.mistakes[i].text.c_str());
        ImGui::PopStyleColor();
        if (i >= state.fixes.size()) continue;
        ImGui::PushID(static_cast<int>(i));
        for (size_t k = 0; k < state.fixes[i].size(); ++k) {
            const systems::Fix& fix = state.fixes[i][k];
            const bool blocked = fix.compose.empty() && unsaved;
            if (k > 0) ImGui::SameLine();
            ImGui::PushID(static_cast<int>(k));
            ImGui::BeginDisabled(!editing || blocked);
            if (ImGui::SmallButton(fixLabel(fix).c_str())) chosen = &fix;
            ImGui::EndDisabled();
            if (blocked && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) ImGui::SetTooltip("%s", tr("Save the flow table first: this changes a row of it."));
            ImGui::PopID();
        }
        if (state.mistakes[i].type == systems::Mistake::Type::UnknownSystem) { // not in the game yet: a module may bring it
            if (!state.fixes[i].empty()) ImGui::SameLine();
            if (ImGui::SmallButton(trf("Look for a module '%s'", state.mistakes[i].system.c_str()).c_str())) {
                m_modulesPanel.find(state.mistakes[i].system);
                m_modulesOpen = true;
            }
        }
        ImGui::PopID();
    }
    if (!state.note.empty()) ImGui::TextWrapped("%s", state.note.c_str());
    if (chosen) {
        applyFix(*chosen);
        return;
    }

    ImGui::SeparatorText(tr("Kinds"));
    for (const systems::Composition::Kind& kind : state.data.kinds) {
        std::string uses;
        for (const systems::Composition::Use& use : kind.uses) {
            uses += (uses.empty() ? "" : ", ") + use.system;
            for (const auto& [field, value] : use.settings) uses += " (" + field + " " + value + ")";
        }
        ImGui::Bullet(); // wraps: the [Data] window is often narrow
        ImGui::TextWrapped("%s: %s", kind.name.c_str(), uses.c_str());
    }

    drawKits(editing);

    ImGui::SeparatorText(tr("Step order"));
    std::vector<std::string> order = state.data.order;
    size_t from = order.size(), to = order.size();
    ImGui::BeginDisabled(!editing);
    for (size_t i = 0; i < order.size(); ++i) {
        ImGui::PushID(static_cast<int>(i));
        ImGui::BeginDisabled(i == 0);
        if (ImGui::ArrowButton("##up", ImGuiDir_Up)) from = i, to = i - 1;
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::BeginDisabled(i + 1 == order.size());
        if (ImGui::ArrowButton("##down", ImGuiDir_Down)) from = i, to = i + 1;
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(order[i] == "flow" ? tr("flow (event rows)") : order[i].c_str());
        ImGui::PopID();
    }
    ImGui::EndDisabled();
    if (from < order.size()) {
        std::swap(order[from], order[to]);
        if (writeTextFile(state.path, systems::withOrder(state.source, order))) state.dirty = true;
        else MEALKIT_ERROR("Cannot write %s", state.path.c_str());
    }
}

} // namespace mealkit::editor
