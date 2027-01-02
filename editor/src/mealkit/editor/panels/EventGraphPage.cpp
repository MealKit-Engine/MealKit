#include "mealkit/editor/app/Editor.h"
#include "mealkit/editor/app/EditorColors.h"
#include "mealkit/editor/EventGraph.h"
#include "mealkit/editor/FieldEditor.h"
#include "mealkit/editor/Strings.h"
#include "mealkit/core/Log.h"
#include "mealkit/platform/Paths.h"

#include <imgui.h>

#include <algorithm>
#include <cstdio>

// The [Data] Event Graph page: the flow rows ("when this happens, do that") as connected boxes (mealkit/editor/EventGraph.h), on the canvas
// every tool of the suite shares (mkkit/GraphView.h). Edits go through the open table, so they share its undo, co-edit session, saving and,
// during solo play, the way into the running match (updateLiveRules). What rows did in the match lights up (systems::flowActivity)
namespace mealkit::editor {
namespace {

constexpr f64 kGlowSeconds = 1.0;

// What the color of an action says: conversations and quests look as they do in their own graph
ImVec4 actionColor(const std::string& run) {
    const std::string system = systemOf(run);
    if (system == "dialogue") return mkkit::graph::talk();
    if (system == "quest") return mkkit::graph::quest();
    return mkkit::graph::action();
}

// Names grouped by system, one submenu each. The picked name, empty: none yet
std::string nameMenu(const std::vector<std::string>& names) {
    std::string picked;
    for (size_t i = 0; i < names.size();) {
        const std::string system = systemOf(names[i]);
        const bool open = ImGui::BeginMenu(system.empty() ? names[i].c_str() : system.c_str());
        for (; i < names.size() && systemOf(names[i]) == system; ++i)
            if (open && ImGui::MenuItem(lastPart(names[i]).c_str())) picked = names[i];
        if (open) ImGui::EndMenu();
    }
    return picked;
}

} // namespace

std::string Editor::eventGraphPlacesPath() const {
    return m_project.directory.empty() ? std::string() : m_project.directory + MEALKIT_SEP "build" MEALKIT_SEP "editor" MEALKIT_SEP "events.places";
}

void Editor::saveEventGraphPlaces() {
    const std::string path = eventGraphPlacesPath();
    if (path.empty()) return;
    createDirectories(m_project.directory + MEALKIT_SEP "build" MEALKIT_SEP "editor");
    if (!writeTextFile(path, m_eventGraph.view.places())) MEALKIT_ERROR("Cannot write %s", path.c_str());
}

void Editor::openEventGraph(const std::string& row) {
    openDataPage(DataPage::EventGraph, 0);
    m_eventGraph.show = row;
}

// The source module's window for what an action names (ModuleWindow::shows), nullptr: none in this game
const game::ModuleWindow* Editor::windowShowing(const std::string& system) const {
    if (!m_moduleWindows || system.empty()) return nullptr;
    for (const game::ModuleWindow& w : *m_moduleWindows)
        if ((" " + std::string(w.shows) + " ").find(" " + system + " ") != std::string::npos) return &w;
    return nullptr;
}

bool Editor::changeFlow(const std::function<bool(data::TableText&)>& change) {
    const int doc = flowTableDoc();
    return doc >= 0 && m_tables->changeTable(doc, change);
}

// The flow table for module windows (ModuleWindowContext): the conversation graph shows and adds rows too
void Editor::giveFlowRows(game::ModuleWindowContext& window) {
    const auto stopped = [this](std::string& why) {
        if (m_mode == Mode::Play && !playingSolo()) why = tr("The event rows can't be changed during a match with others.");
        else if (flowTableDoc() < 0 || !m_tables->tableData(flowTableDoc())) why = tr("This game has no table of event rows (tables/flow.table).");
        else return false;
        return true;
    };
    window.flowRows = [this] {
        std::vector<std::pair<std::string, systems::FlowRow>> out;
        const int doc = flowTableDoc();
        if (const data::TableData* table = doc >= 0 ? m_tables->tableData(doc) : nullptr)
            for (size_t i = 0; i < table->rows.size(); ++i) out.emplace_back(table->ids[i], *static_cast<const systems::FlowRow*>(table->rows[i].data()));
        return out;
    };
    window.setFlowRow = [this, stopped](const std::string& id, const systems::FlowRow& row, std::string& why) {
        if (stopped(why)) return false;
        if (!data::validRowId(id)) {
            why = trf("'%s' can't be the name of a row", id.c_str());
            return false;
        }
        return changeFlow([&](data::TableText& table) {
            reflect::TextFields cells;
            reflect::toText(reflect::typeOf<systems::FlowRow>(), &row, cells);
            const int at = rowIndexOf(table, id);
            if (at >= 0) {
                table.rows[static_cast<size_t>(at)] = std::move(cells);
            } else {
                table.ids.push_back(id);
                table.rows.push_back(std::move(cells));
                table.lines.clear();
            }
            return true;
        });
    };
    window.removeFlowRow = [this, stopped](const std::string& id, std::string& why) {
        if (stopped(why)) return false;
        if (changeFlow([&](data::TableText& table) { return removeRow(table, id); })) return true;
        why = trf("There is no event row '%s'", id.c_str());
        return false;
    };
}

// What a match would refuse, with the rows as they are now, and the names the systems' files define. Only when something changed
void Editor::checkEventGraph(const data::TableData& table, const std::vector<const systems::FlowRow*>& rows) {
    EventGraphState& state = m_eventGraph;
    std::string now;
    for (size_t i = 0; i < rows.size(); ++i) {
        const systems::FlowRow& r = *rows[i];
        for (const std::string* text : {&table.ids[i], &r.when, &r.also, &r.from, &r.run, &r.with, &r.to}) (now += *text) += '\n';
        now += std::to_string(static_cast<int>(r.target)) + '\n';
    }
    if (!state.stale && now == state.checked) return;
    state.checked = std::move(now);
    state.problems.clear();
    state.problem.clear();
    if (state.stale) { // the systems or their files may be others
        state.files.clear();
        state.withs.clear();
        for (const systems::Info& info : m_systems ? *m_systems : std::vector<systems::Info>()) {
            if (!info.load) continue;
            state.withs[info.name] = systems::fileNames(info).with;
            for (const AssetFile& file : listAssetFiles(info.fileFolder, info.fileExtension)) {
                std::string text;
                if (readTextFile(file.path, text)) state.files[std::string(info.name) + " " + fileStem(file.asset)] = std::move(text);
            }
        }
        state.stale = false;
    }
    if (!m_systems || !m_composition.present) return;
    std::vector<systems::Mistake> mistakes;
    systems::Runner::check(*m_systems, m_composition.data, rows, table.ids, mistakes);
    for (const systems::Mistake& m : mistakes) {
        if (m.row.empty()) {
            if (state.problem.empty()) state.problem = m.text;
            continue;
        }
        std::string& text = state.problems[m.row];
        const std::string where = "flow.table row " + m.row + ": "; // the box says which row
        text += (text.empty() ? "" : "\n") + (m.text.starts_with(where) ? m.text.substr(where.size()) : m.text);
    }
}

// 1 in the moment a row ran (or was heard), 0 a second later
void Editor::updateEventGlow() {
    EventGraphState& state = m_eventGraph;
    if (m_mode != Mode::Play) {
        state.lit.clear();
        return;
    }
    const f64 now = ImGui::GetTime();
    for (const systems::FlowActivity& a : systems::flowActivity()) {
        EventGraphState::Lit& lit = state.lit[a.row];
        const u32 ran = a.runs.empty() ? systems::kNoObject : a.runs.back();
        if (a.heard != lit.heardTick && a.heard != systems::kNoObject) lit.heardAt = now;
        if (ran != lit.ranTick && ran != systems::kNoObject) lit.ranAt = now;
        lit.heardTick = a.heard, lit.ranTick = ran;
        lit.runs = a.runs.size();
        lit.nothing = a.nothing;
    }
}

void Editor::drawEventGraphPage(bool editing) {
    EventGraphState& state = m_eventGraph;
    if (m_composition.dirty) {
        readComposition();
        state.stale = true;
    }
    const int doc = flowTableDoc();
    const data::TableData* table = doc >= 0 ? m_tables->tableData(doc) : nullptr;
    if (!table) {
        ImGui::TextDisabled("%s", m_systems ? tr("This game has no table of event rows (tables/flow.table).") : tr("Load the game code to see the event rows."));
        return;
    }
    if (state.placesOf != eventGraphPlacesPath()) {
        state.placesOf = eventGraphPlacesPath();
        std::string text;
        readTextFile(state.placesOf, text);
        state.view.setPlaces(text);
        state.added.clear();
        state.stale = true;
        state.view.fit();
    }
    std::vector<const systems::FlowRow*> rows;
    for (const reflect::Instance& row : table->rows) rows.push_back(static_cast<const systems::FlowRow*>(row.data()));
    checkEventGraph(*table, rows);
    const std::vector<std::string> ids = table->ids; // an edit in the menu replaces the table while it is drawn
    std::erase_if(state.added, [&](const auto& e) { // it has an action now
        return std::any_of(rows.begin(), rows.end(), [&](const systems::FlowRow* r) { return r->when == e.first && r->from == e.second; });
    });
    EventGraph graph = buildEventGraph(rows, state.added, [&](const std::string& system, const std::string& with, const std::string& from) {
        const auto file = state.files.find(system + " " + with.substr(0, with.find('.')));
        return file != state.files.end() && hasWord(file->second, from);
    });
    if (!state.followUps) graph.followUps.clear();

    // ---- Boxes and lines
    const f64 now = ImGui::GetTime();
    const auto glow = [&](f64 at) { return static_cast<float>(std::clamp(1.0 - (now - at) / kGlowSeconds, 0.0, 1.0)); };
    std::vector<mkkit::GraphBox> boxes;
    std::vector<mkkit::GraphLink> links;
    std::map<std::string, size_t> rowOf;   // action and condition boxes, lines
    std::map<std::string, size_t> eventOf; // event boxes
    for (size_t e = 0; e < graph.events.size(); ++e) {
        const EventGraph::Event& event = graph.events[e];
        mkkit::GraphBox box;
        box.key = eventKey(event.when, event.from);
        box.title = event.when.empty() ? tr("No event") : event.when;
        box.color = mkkit::graph::event();
        box.in = box.out = true;
        if (!event.from.empty()) box.rows.push_back({.text = event.from, .lead = tr("From")});
        box.dashed = event.rows.empty();
        if (event.rows.empty()) box.tooltip = tr("Pull a line from its right dot to say what should happen. Without an action it isn't kept.");
        for (const size_t r : event.rows)
            if (const auto lit = state.lit.find(ids[r]); lit != state.lit.end()) box.glow = std::max(box.glow, glow(lit->second.heardAt));
        eventOf[box.key] = e;
        boxes.push_back(std::move(box));
    }
    for (size_t r = 0; r < rows.size(); ++r) {
        const systems::FlowRow& row = *rows[r];
        const auto found = state.lit.find(ids[r]);
        const EventGraphState::Lit lit = found == state.lit.end() ? EventGraphState::Lit{} : found->second;
        mkkit::GraphBox box;
        box.key = actionKey(ids[r]);
        box.title = row.run.empty() ? tr("No action") : row.run;
        box.badge = ids[r];
        if (lit.runs) box.badge += "  x" + std::to_string(lit.runs) + (lit.runs >= systems::kFlowRunsKept ? "+" : "");
        if (lit.runs && lit.nothing) box.badge += std::string("  ") + tr("(nothing happened)");
        box.color = actionColor(row.run);
        box.in = true;
        box.out = false;
        box.glow = glow(lit.ranAt);
        if (!row.with.empty()) box.rows.push_back({.text = row.with});
        if (!row.to.empty()) box.rows.push_back({.text = row.to, .lead = tr("For all tagged")});
        else if (row.target == systems::FlowTarget::Other) box.rows.push_back({.text = tr("the other object"), .lead = tr("For")});
        else if (row.target == systems::FlowTarget::All) box.rows.push_back({.text = tr("everyone"), .lead = tr("For")});
        else if (row.target == systems::FlowTarget::Inside) box.rows.push_back({.text = tr("those inside"), .lead = tr("For")});
        char number[48];
        if (row.amount != 1.0f) {
            std::snprintf(number, sizeof(number), "%g", static_cast<double>(row.amount));
            box.rows.push_back({.text = trf("Amount %s", number)});
        }
        if (row.duration.value) {
            reflect::TextFields cells;
            reflect::toText(reflect::typeOf<systems::FlowRow>(), &row, cells);
            for (const auto& [field, value] : cells)
                if (field == "duration") box.rows.push_back({.text = trf("Lasts %s s", value.c_str())});
        }
        if (const auto problem = state.problems.find(ids[r]); problem != state.problems.end()) box.problem = problem->second;
        box.tooltip = trf("Row %d of %d. Rows that wait for the same event run in this order.", static_cast<int>(r) + 1, static_cast<int>(rows.size()));
        rowOf[box.key] = r;
        mkkit::GraphLink link{.from = {eventKey(row.when, row.from)}, .to = {box.key}, .key = "line " + ids[r], .glow = box.glow};
        rowOf[link.key] = r;
        if (!row.also.empty()) {
            mkkit::GraphBox also;
            also.key = conditionKey(ids[r]);
            also.title = tr("Only together with");
            also.color = mkkit::graph::condition();
            also.in = also.out = true;
            also.rows.push_back({.text = row.also});
            also.glow = glow(lit.heardAt);
            also.tooltip = tr("Runs only when the same object reported this event in the same step of the game too.");
            rowOf[also.key] = r;
            mkkit::GraphLink first = link;
            first.to = {also.key};
            first.key = "when " + ids[r];
            first.glow = also.glow;
            rowOf[first.key] = r;
            links.push_back(std::move(first));
            link.from = {also.key};
            boxes.push_back(std::move(also));
        }
        links.push_back(std::move(link));
        boxes.push_back(std::move(box));
    }
    for (const EventGraph::FollowUp& f : graph.followUps) {
        const EventGraph::Event& event = graph.events[f.event];
        links.push_back({.from = {actionKey(ids[f.row])}, .to = {eventKey(event.when, event.from)}, .key = "then " + ids[f.row] + " " + event.when + " " + event.from, .dashed = true, .fixed = true});
    }

    // ---- The line above the canvas
    if (ImGui::SmallButton(tr("Arrange"))) {
        state.view.arrange();
        state.view.fit();
        saveEventGraphPlaces();
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tr("Places every box again, from left to right."));
    ImGui::SameLine();
    if (ImGui::SmallButton(tr("Show All"))) state.view.fit();
    ImGui::SameLine();
    mkkit::checkbox(tr("What may follow"), &state.followUps);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tr("Dashed lines from an action to the events it can lead to."));
    ImGui::SameLine();
    if (ImGui::SmallButton(tr("Show as Table"))) openDataPage(DataPage::Table, doc);
    if (!state.problem.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, static_cast<ImVec4>(color::kDanger));
        ImGui::TextWrapped("%s", state.problem.c_str());
        ImGui::PopStyleColor();
    }
    if (boxes.empty()) ImGui::TextDisabled("%s", tr("No event rows yet. Right-click the empty area to choose an event."));

    // ---- Edits. One per frame: the rows above are gone after it
    std::function<bool(data::TableText&)> change;
    std::string choose; // a row to show in the inspector
    const std::vector<std::string> events = pickList("flow.when"), actions = pickList("flow.run");
    const auto isNamed = [&](const std::string& run) {
        for (const systems::Info& info : m_systems ? *m_systems : std::vector<systems::Info>())
            if (systemOf(run) == info.name)
                return std::any_of(info.named.begin(), info.named.end(), [&](const char* name) { return lastPart(run) == name; });
        return false;
    };
    const auto names = [&](const std::string& run) { // (conversations) as a menu; the picked one
        std::string picked;
        for (const std::string& with : state.withs[systemOf(run)])
            if (ImGui::MenuItem(with.c_str())) picked = with;
        if (state.withs[systemOf(run)].empty()) ImGui::TextDisabled("%s", tr("Its files define none yet."));
        return picked;
    };
    const auto attach = [&](const std::string& id, const std::string& when, const std::string& from) {
        choose = id;
        change = [id, when, from](data::TableText& t) { return setCell(t, id, "when", when) && setCell(t, id, "from", from); };
    };
    const auto actionMenu = [&](const std::string& when, const std::string& from, ImVec2 at, bool place) {
        for (size_t i = 0; i < actions.size();) {
            const std::string system = systemOf(actions[i]);
            const bool open = ImGui::BeginMenu(system.c_str());
            for (; i < actions.size() && systemOf(actions[i]) == system; ++i) {
                if (!open) continue;
                std::string with;
                const std::string& run = actions[i];
                bool picked = false;
                if (isNamed(run)) {
                    if (ImGui::BeginMenu(lastPart(run).c_str())) {
                        with = names(run);
                        picked = !with.empty();
                        ImGui::EndMenu();
                    }
                } else {
                    picked = ImGui::MenuItem(lastPart(run).c_str());
                }
                if (picked)
                    change = [&, when, from, run, with, at, place](data::TableText& t) {
                        choose = addRow(t, when, from, run, with);
                        if (place) state.view.place(actionKey(choose), at);
                        return true;
                    };
            }
            if (open) ImGui::EndMenu();
        }
        if (actions.empty()) ImGui::TextDisabled("%s", tr("No module of this game offers an action."));
    };
    const auto moveEvent = [&](const EventGraph::Event& event, const std::string& from) { // another `from` for all its rows
        std::vector<std::string> own;
        for (const size_t r : event.rows) own.push_back(ids[r]);
        state.view.rename(eventKey(event.when, event.from), eventKey(event.when, from));
        for (auto& e : state.added)
            if (e.first == event.when && e.second == event.from) e.second = from;
        if (own.empty()) return;
        change = [own, from](data::TableText& t) {
            for (const std::string& id : own) setCell(t, id, "from", from);
            return true;
        };
    };

    mkkit::GraphView::Options options;
    options.readOnly = !editing;
    options.allowed = [&](const mkkit::GraphEnd& from, const mkkit::GraphEnd& to) { return eventOf.count(from.box) && rowOf.count(to.box); };
    if (editing)
        options.menu = [&](const mkkit::GraphView::Where& where) {
            const auto event = eventOf.find(where.pulled ? where.from.box : where.box);
            const auto row = rowOf.find(where.pulled ? where.from.box : where.box);
            if (where.pulled && where.fromOut && event != eventOf.end()) {
                ImGui::TextDisabled("%s", tr("Do this"));
                actionMenu(graph.events[event->second].when, graph.events[event->second].from, where.at, true);
            } else if (where.pulled) {
                if (row == rowOf.end() || where.fromOut) return ImGui::CloseCurrentPopup();
                ImGui::TextDisabled("%s", tr("When this happens"));
                if (const std::string when = nameMenu(events); !when.empty()) {
                    if (!eventOf.count(eventKey(when, ""))) state.view.place(eventKey(when, ""), where.at);
                    attach(ids[row->second], when, "");
                }
            } else if (event != eventOf.end()) {
                const EventGraph::Event& e = graph.events[event->second];
                if (ImGui::BeginMenu(tr("Do"))) {
                    actionMenu(e.when, e.from, {}, false);
                    ImGui::EndMenu();
                }
                if (ImGui::BeginMenu(tr("Only From"))) {
                    if (ImGui::MenuItem(tr("Anything"), nullptr, e.from.empty())) moveEvent(e, "");
                    for (const std::string& from : pickList("flow.from"))
                        if (ImGui::MenuItem(from.c_str(), nullptr, e.from == from)) moveEvent(e, from);
                    ImGui::Separator();
                    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 12.0f);
                    if (ImGui::InputTextWithHint("##tag", tr("Another name or tag"), state.typed, sizeof(state.typed), ImGuiInputTextFlags_EnterReturnsTrue)) {
                        moveEvent(e, state.typed);
                        state.typed[0] = 0;
                        ImGui::CloseCurrentPopup();
                    }
                    ImGui::EndMenu();
                }
                ImGui::Separator();
                if (ImGui::MenuItem(tr("Delete"), "Del")) state.remove.push_back(where.box);
            } else if (row != rowOf.end()) {
                const systems::FlowRow& r = *rows[row->second];
                const std::string id = ids[row->second];
                if (isNamed(r.run) && ImGui::BeginMenu(tr("Which One"))) {
                    if (const std::string with = names(r.run); !with.empty()) change = [id, with](data::TableText& t) { return setCell(t, id, "with", with); };
                    ImGui::EndMenu();
                }
                if (ImGui::BeginMenu(tr("Only Together With"))) {
                    if (ImGui::MenuItem(tr("Nothing else"), nullptr, r.also.empty())) change = [id](data::TableText& t) { return setCell(t, id, "also", ""); };
                    if (const std::string also = nameMenu(events); !also.empty()) change = [id, also](data::TableText& t) { return setCell(t, id, "also", also); };
                    ImGui::EndMenu();
                }
                if (!r.with.empty() && windowShowing(systemOf(r.run)) && ImGui::MenuItem(trf("Open '%s'", r.with.c_str()).c_str())) state.open = id;
                if (ImGui::MenuItem(tr("Duplicate")))
                    change = [&choose, id](data::TableText& t) {
                        const int at = rowIndexOf(t, id);
                        if (at < 0) return false;
                        choose = id;
                        for (int n = 2; rowIndexOf(t, choose) >= 0; ++n) choose = id + "_" + std::to_string(n);
                        const reflect::TextFields cells = t.rows[static_cast<size_t>(at)];
                        t.ids.insert(t.ids.begin() + at + 1, choose);
                        t.rows.insert(t.rows.begin() + at + 1, cells);
                        t.lines.clear();
                        return true;
                    };
                if (ImGui::BeginMenu(tr("Rename"))) {
                    if (ImGui::IsWindowAppearing()) {
                        std::snprintf(state.typed, sizeof(state.typed), "%s", id.c_str());
                        ImGui::SetKeyboardFocusHere();
                    }
                    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 14.0f);
                    if (ImGui::InputText("##id", state.typed, sizeof(state.typed), ImGuiInputTextFlags_EnterReturnsTrue)) {
                        const std::string to = state.typed;
                        state.typed[0] = 0;
                        if (!data::validRowId(to) || (to != id && std::find(ids.begin(), ids.end(), to) != ids.end())) {
                            setStatus(trf("'%s' can't be the name of a row", to.c_str()), true);
                        } else if (to != id) {
                            state.view.rename(actionKey(id), actionKey(to));
                            state.view.rename(conditionKey(id), conditionKey(to));
                            choose = to;
                            change = [id, to](data::TableText& t) {
                                const int at = rowIndexOf(t, id);
                                if (at >= 0) t.ids[static_cast<size_t>(at)] = to;
                                return at >= 0;
                            };
                        }
                        ImGui::CloseCurrentPopup();
                    }
                    ImGui::EndMenu();
                }
                ImGui::Separator();
                if (ImGui::MenuItem(tr("Delete"), "Del")) state.remove.push_back(where.box);
            } else if (where.link >= 0) {
                if (ImGui::MenuItem(tr("Delete"), "Del")) state.remove.push_back(links[static_cast<size_t>(where.link)].key);
            } else {
                ImGui::TextDisabled("%s", tr("When this happens"));
                if (const std::string when = nameMenu(events); !when.empty()) {
                    const std::pair<std::string, std::string> added{when, ""};
                    if (!eventOf.count(eventKey(when, ""))) {
                        state.added.push_back(added);
                        state.view.place(eventKey(when, ""), where.at);
                    }
                    state.view.select(eventKey(when, ""));
                }
                if (events.empty()) ImGui::TextDisabled("%s", tr("No module of this game reports an event."));
            }
        };

    if (!state.show.empty()) { // asked for from elsewhere
        if (rowOf.count(actionKey(state.show))) {
            state.view.select(actionKey(state.show));
            state.view.zoomTo(actionKey(state.show));
            choose = state.show;
        }
        state.show.clear();
    }
    const mkkit::GraphView::Result done = state.view.draw("##events", boxes, links, ImGui::GetContentRegionAvail(), options);
    if (done.moved) saveEventGraphPlaces();

    if (done.linked && eventOf.count(done.from.box) && rowOf.count(done.to.box)) {
        const EventGraph::Event& event = graph.events[eventOf[done.from.box]];
        attach(ids[rowOf[done.to.box]], event.when, event.from);
    }
    for (const std::string& key : done.removed) state.remove.push_back(key);
    if (done.removedLink >= 0) state.remove.push_back(links[static_cast<size_t>(done.removedLink)].key);
    if (editing && !state.remove.empty()) {
        std::vector<std::string> gone, conditions; // rows to delete, rows that lose their `also`
        for (const std::string& key : state.remove) {
            if (const auto event = eventOf.find(key); event != eventOf.end()) {
                const EventGraph::Event& e = graph.events[event->second];
                for (const size_t r : e.rows) gone.push_back(ids[r]);
                std::erase(state.added, std::pair<std::string, std::string>{e.when, e.from});
            } else if (const auto row = rowOf.find(key); row != rowOf.end()) {
                (key == conditionKey(ids[row->second]) ? conditions : gone).push_back(ids[row->second]);
            }
        }
        if (!gone.empty() || !conditions.empty())
            change = [gone, conditions](data::TableText& t) {
                for (const std::string& id : conditions) setCell(t, id, "also", "");
                for (const std::string& id : gone) removeRow(t, id);
                return true;
            };
        if (!gone.empty()) setStatus(gone.size() == 1 ? trf("Deleted the event row '%s' (Ctrl+Z brings it back)", gone[0].c_str()) : trf("Deleted %d event rows (Ctrl+Z brings them back)", static_cast<int>(gone.size())));
    }
    state.remove.clear();

    if (done.opened && rowOf.count(done.openedAt.box)) state.open = ids[rowOf[done.openedAt.box]];
    if (!state.open.empty()) {
        const auto at = std::find(ids.begin(), ids.end(), state.open);
        if (at != ids.end()) {
            const systems::FlowRow& row = *rows[static_cast<size_t>(at - ids.begin())];
            const std::string system = systemOf(row.run);
            const game::ModuleWindow* window = row.with.empty() ? nullptr : windowShowing(system);
            if (window) openModuleWindow(moduleWindowKey(*window), 3, system + " " + row.with);
            else choose = state.open;
        }
        state.open.clear();
    }
    if (done.selection)
        if (const auto row = rowOf.find(state.view.selectedLink().empty() ? state.view.selectedBox() : state.view.selectedLink()); row != rowOf.end()) choose = ids[row->second];

    if (change) {
        if (!m_tables->changeTable(doc, change)) setStatus(tr("The event row is gone"), true);
        else if (!choose.empty()) state.view.select(actionKey(choose));
        saveEventGraphPlaces(); // a new box stands where its line was let go
    }
    if (!choose.empty()) { // its fields in the inspector
        const std::vector<std::string>& current = m_tables->docIds(doc);
        if (const auto at = std::find(current.begin(), current.end(), choose); at != current.end()) {
            m_tables->selectRow(doc, static_cast<int>(at - current.begin()));
            m_inspect = Inspect::TableRow;
            m_inspectTable = doc;
        }
    }
}

} // namespace mealkit::editor
