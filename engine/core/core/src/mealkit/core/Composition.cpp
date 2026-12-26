#include "mealkit/core/Composition.h"

#include "mealkit/core/TextFormat.h"
#include "mealkit/platform/Paths.h"

#include <cstring>
#include <algorithm>

namespace mealkit::systems {

namespace {
thread_local std::vector<FlowTrace> t_trace;
}

const std::vector<FlowTrace>& flowTrace() { return t_trace; }

bool parseComposition(std::string_view source, const std::string& path, Composition& out, std::vector<std::string>& errors) {
    out = {};
    text::LineReader reader(source, text::kCompose, path);
    enum class Section { None, Kind, Order } section = Section::None;
    u32 useIndent = 0;
    text::Line line;
    while (reader.next(line)) {
        std::string_view rest;
        const std::string_view word = text::firstWord(line.text, rest);
        if (line.indent == 0) {
            useIndent = 0;
            if (word == "kind" && !rest.empty()) {
                section = Section::Kind;
                const std::string name(rest);
                for (const Composition::Kind& k : out.kinds)
                    if (k.name == name) reader.error(line, "kind '" + name + "' is written twice");
                out.kinds.push_back({name, {}});
            } else if (word == "order" && rest.empty()) {
                section = Section::Order;
            } else {
                section = Section::None;
                reader.error(line, "expected 'kind <name>' or 'order'");
            }
        } else if (section == Section::Order) {
            const std::string name(line.text);
            if (std::find(out.order.begin(), out.order.end(), name) != out.order.end())
                reader.error(line, "'" + name + "' is in the order twice");
            out.order.push_back(name);
        } else if (section == Section::Kind) {
            std::vector<Composition::Use>& uses = out.kinds.back().uses;
            if (!uses.empty() && useIndent && line.indent > useIndent) {
                uses.back().settings.emplace_back(std::string(word), std::string(rest));
            } else if (word == "use" && !rest.empty()) {
                useIndent = line.indent;
                const std::string name(rest);
                for (const Composition::Use& u : uses)
                    if (u.system == name) reader.error(line, "'" + name + "' is used twice by this kind");
                uses.push_back({name, {}});
            } else {
                reader.error(line, "expected 'use <system>'");
            }
        } else {
            reader.error(line, "indented line outside a kind or order");
        }
    }
    errors.insert(errors.end(), reader.errors().begin(), reader.errors().end());
    return reader.errors().empty();
}

bool loadComposition(Composition& out, std::vector<std::string>& errors) {
    const std::string file = findAssetFile("game.compose");
    std::string source;
    if (file.empty() || !readTextFile(file, source)) {
        errors.push_back("assets/game.compose is missing");
        return false;
    }
    return parseComposition(source, file, out, errors);
}

std::string withOrder(std::string_view source, const std::vector<std::string>& order) {
    std::vector<std::string_view> lines;
    for (size_t at = 0; at < source.size();) {
        size_t end = source.find('\n', at);
        if (end == std::string_view::npos) end = source.size();
        lines.push_back(source.substr(at, end - at));
        at = end + 1;
    }
    const auto trimmed = [](std::string_view line) {
        const size_t from = line.find_first_not_of(" \t\r");
        if (from == std::string_view::npos) return std::string_view();
        return line.substr(from, line.find_last_not_of(" \t\r") - from + 1);
    };
    size_t head = 0;
    while (head < lines.size() && !(trimmed(lines[head]) == "order" && lines[head][0] == 'o')) ++head;

    std::string out;
    for (size_t i = 0; i < head && i < lines.size(); ++i) out.append(lines[i]) += '\n';
    // The section ends at the next line that is not indented (and not a comment or blank)
    std::vector<std::pair<std::string, std::string>> items; // name, comment lines above it
    std::string comments;
    size_t i = head + 1;
    for (; i < lines.size(); ++i) {
        const std::string_view text = trimmed(lines[i]);
        if (text.empty()) continue;
        if (text[0] == '#') {
            (comments += "  ").append(text) += '\n';
        } else if (lines[i][0] != ' ' && lines[i][0] != '\t') {
            break;
        } else {
            items.emplace_back(std::string(text), comments);
            comments.clear();
        }
    }
    out += "order\n";
    for (const std::string& name : order) {
        for (const auto& item : items)
            if (item.first == name) out += item.second;
        out += "  " + name + "\n";
    }
    out += comments;
    for (; i < lines.size(); ++i) out.append(lines[i]) += '\n';
    return out;
}

void Runner::check(const std::vector<Info>& systems, const Composition& composition, const std::vector<const FlowRow*>& rows,
                   const std::vector<std::string>& ids, std::vector<std::string>& errors) {
    std::vector<const char*> kinds;
    for (const Composition::Kind& kind : composition.kinds) kinds.push_back(kind.name.c_str());
    Runner runner;
    ComponentStore store;
    if (runner.setupWith(systems, composition, kinds, store, errors)) runner.setFlowRows(rows, ids, errors);
}

// ---------------------------------------------------------------- Store

const ComponentStore::Column* ComponentStore::columnOf(u32& slot) const {
    for (const Column& c : m_columns) {
        if (slot < c.capacity()) return &c;
        slot -= c.capacity();
    }
    return nullptr;
}

const void* ComponentStore::find(const char* kind, u32 slot, const char* system, const reflect::TypeInfo& type) const {
    for (const Column& c : m_columns)
        if (c.kind == kind && std::strcmp(c.info->name, system) == 0)
            return c.info->state == &type && slot < c.capacity() && c.live[slot] ? c.at(slot) : nullptr;
    return nullptr;
}

f32 ComponentStore::value(const char* kind, u32 slot, const char* output, f32 fallback) const {
    for (const Column& c : m_columns) {
        if (c.kind != kind || !c.info->output) continue;
        for (u32 i = 0; i < c.info->outputs.size(); ++i)
            if (std::strcmp(c.info->outputs[i], output) == 0)
                return slot < c.capacity() && c.live[slot] ? c.info->output(c.at(slot), i) : fallback;
    }
    return fallback;
}

const reflect::ContainerOps& ComponentStore::reflectOps() {
    static const reflect::ContainerOps ops{
        // capacity: all columns in a row
        [](const void* p) {
            u32 total = 0;
            for (const Column& c : static_cast<const ComponentStore*>(p)->m_columns) total += c.capacity();
            return total;
        },
        [](const void* p, u32 slot) {
            const Column* c = static_cast<const ComponentStore*>(p)->columnOf(slot);
            return c && c->live[slot] != 0;
        },
        [](const void* p, u32 slot) -> const void* {
            const Column* c = static_cast<const ComponentStore*>(p)->columnOf(slot);
            return c ? c->at(slot) : nullptr;
        },
        [](const void* p, u32 slot) {
            const Column* c = static_cast<const ComponentStore*>(p)->columnOf(slot);
            return c ? c->generation[slot] : 0u;
        },
        // slot bookkeeping: which columns there are, and who is attached
        [](const void* p, Hasher& h) {
            for (const Column& c : static_cast<const ComponentStore*>(p)->m_columns) {
                h.bytes(c.kind.data(), c.kind.size());
                h.bytes(c.info->name, std::strlen(c.info->name));
                h.add(c.capacity());
                h.bytes(c.live.data(), c.live.size());
                h.bytes(c.generation.data(), c.generation.size() * sizeof(u32));
            }
        },
        [](const void* p, reflect::ByteWriter& w) {
            for (const Column& c : static_cast<const ComponentStore*>(p)->m_columns) {
                w.value(c.capacity());
                w.bytes(c.items.data(), c.items.size());
                w.bytes(c.live.data(), c.live.size());
                w.bytes(c.generation.data(), c.generation.size() * sizeof(u32));
            }
        },
        // Loads into the columns the match was set up with (the same composition on every peer); their size is the saved one
        [](void* p, reflect::ByteReader& r) {
            for (Column& c : static_cast<ComponentStore*>(p)->m_columns) {
                u32 capacity = 0;
                if (!r.value(capacity)) return false;
                c.resize(capacity);
                if (!r.bytes(c.items.data(), c.items.size()) ||
                    !r.bytes(c.live.data(), c.live.size()) || !r.bytes(c.generation.data(), c.generation.size() * sizeof(u32)))
                    return false;
            }
            return true;
        },
        [](const void* p, u32 slot) -> const reflect::ValueInfo* {
            const Column* c = static_cast<const ComponentStore*>(p)->columnOf(slot);
            return c ? c->info->value : nullptr;
        },
        [](const void* p, u32 slot) {
            const Column* c = static_cast<const ComponentStore*>(p)->columnOf(slot);
            return c ? c->kind + "." + c->info->name + "#" + std::to_string(slot) : std::string();
        },
    };
    return ops;
}

// ---------------------------------------------------------------- Runner

bool Runner::setupWith(const std::vector<Info>& systems, const Composition& composition, const std::vector<const char*>& kinds,
                       ComponentStore& store, std::vector<std::string>& errors) {
    store.m_columns.clear();
    m_tuning.clear();
    m_order.clear();
    m_events.clear();
    m_links.clear();
    m_wires.clear();
    m_tags.clear();
    t_trace.clear();
    m_used.clear();
    m_views.clear();
    m_hasFlowStep = false;
    m_visitorKind.clear();
    m_visitorSlots.clear();
    m_visitorPoints.clear();
    const size_t before = errors.size();
    std::vector<std::string> used;

    for (const Composition::Kind& kind : composition.kinds) {
        if (kind.name != kMatchKind && std::none_of(kinds.begin(), kinds.end(), [&](const char* k) { return kind.name == k; })) {
            errors.push_back("game.compose: the game has no object kind '" + kind.name + "'");
            continue;
        }
        for (const Composition::Use& use : kind.uses) {
            const Info* info = nullptr;
            for (const Info& candidate : systems)
                if (use.system == candidate.name) info = &candidate;
            if (!info || (!info->state && !info->view)) {
                errors.push_back("game.compose: no system '" + use.system + "' with a component in this build");
                continue;
            }
            if (info->match && kind.name != kMatchKind) {
                errors.push_back("game.compose: '" + use.system + "' is a match system: put it under 'kind Match'");
                continue;
            }
            if (info->view && kind.name != kMatchKind) {
                errors.push_back("game.compose: '" + use.system + "' is a view system: put it under 'kind Match'");
                continue;
            }
            if (!info->kinds.empty() &&
                std::none_of(info->kinds.begin(), info->kinds.end(), [&](const char* k) { return kind.name == k; }))
                errors.push_back("game.compose: '" + use.system + "' can't be attached to '" + kind.name + "'");
            reflect::Instance tuning = info->tuning ? reflect::Instance(*info->tuning) : reflect::Instance();
            for (const auto& [field, value] : use.settings)
                if (value.empty() || value[0] != '@') // "@system.output" is a wire, resolved below
                    if (!info->tuning || !reflect::setFromText(*info->tuning, tuning.data(), field, value))
                    errors.push_back("game.compose: '" + use.system + "' has no setting '" + field + "' that takes '" + value + "'");
            if (info->view) { // nothing to attach or step: only its settings, for view code
                m_views.emplace_back(info, std::move(tuning));
                continue;
            }
            ComponentStore::Column column;
            column.info = info;
            column.kind = kind.name;
            store.m_columns.push_back(std::move(column));
            m_tuning.push_back(std::move(tuning));
            used.push_back(use.system);
            m_used.push_back(info);
        }
    }

    // Wires: "<input> @<system>.<output>" of a system the same kind uses
    size_t column = 0;
    for (const Composition::Kind& kind : composition.kinds) {
        for (const Composition::Use& use : kind.uses) {
            while (column < store.m_columns.size() &&
                   (store.m_columns[column].kind != kind.name || use.system != store.m_columns[column].info->name))
                ++column;
            if (column == store.m_columns.size()) break; // refused above
            const Info& to = *store.m_columns[column].info;
            for (const auto& [name, value] : use.settings) {
                if (value.empty() || value[0] != '@') continue;
                Wire wire;
                wire.to = column;
                bool input = false, output = false;
                for (u32 i = 0; i < to.inputs.size(); ++i)
                    if (name == to.inputs[i] && to.input) wire.input = i, input = true;
                const size_t dot = value.rfind('.');
                for (size_t c = 0; c < store.m_columns.size() && dot != std::string::npos; ++c) {
                    const Info& from = *store.m_columns[c].info;
                    if (store.m_columns[c].kind != kind.name || value.compare(1, dot - 1, from.name) != 0 || !from.output) continue;
                    for (u32 i = 0; i < from.outputs.size(); ++i)
                        if (value.compare(dot + 1, std::string::npos, from.outputs[i]) == 0)
                            wire.from = c, wire.output = i, output = true;
                }
                if (!input) errors.push_back("game.compose: '" + use.system + "' has no input '" + name + "'");
                else if (!output)
                    errors.push_back("game.compose: no output '" + value.substr(1) + "' among the systems of '" + kind.name + "'");
                else m_wires.push_back(wire);
            }
        }
        column = 0;
    }

    for (const std::string& name : composition.order) {
        if (name == "flow") {
            m_hasFlowStep = true;
            m_order.push_back(kFlowStep);
            continue;
        }
        if (std::find(used.begin(), used.end(), name) == used.end())
            errors.push_back("game.compose: '" + name + "' is in the order but no kind uses it");
        for (size_t c = 0; c < store.m_columns.size(); ++c)
            if (name == store.m_columns[c].info->name) m_order.push_back(c);
    }
    for (const std::string& name : used)
        if (std::find(composition.order.begin(), composition.order.end(), name) == composition.order.end())
            errors.push_back("game.compose: '" + name + "' is used but missing from the order");
    const auto position = [&](const std::string& name) {
        return std::find(composition.order.begin(), composition.order.end(), name);
    };
    for (const Info* info : m_used) {
        const auto own = position(info->name);
        for (const char* first : info->after) {
            const auto other = position(first);
            if (own == composition.order.end() || other == composition.order.end() || other < own) continue;
            const std::string error = std::string("game.compose: '") + first + "' must be before '" + info->name + "' in the order";
            if (std::find(errors.begin(), errors.end(), error) == errors.end()) errors.push_back(error); // used by several kinds
        }
    }

    if (errors.size() == before) {
        place(store, kMatchKind, 0, 0); // the match's one object
        return true;
    }
    store.m_columns.clear();
    m_tuning.clear();
    m_order.clear();
    m_wires.clear();
    m_used.clear();
    m_views.clear();
    return false;
}

bool Runner::setFlowRows(const std::vector<const FlowRow*>& rows, const std::vector<std::string>& ids,
                         std::vector<std::string>& errors) {
    m_links.clear();
    const size_t before = errors.size();
    if (!rows.empty() && !m_hasFlowStep) errors.push_back("flow.table: the order of game.compose has no 'flow' line");
    for (size_t r = 0; r < rows.size(); ++r) {
        const FlowRow& row = *rows[r];
        const std::string where = "flow.table row " + ids[r] + ": ";
        // "<system>.<name>": the system's own name may have dots, the event or action name doesn't
        const auto resolve = [&](const std::string& text, std::vector<const char*> Info::*list, const char* what,
                                 const Info*& system, u32& index) {
            const size_t dot = text.rfind('.');
            if (dot != std::string::npos) {
                const std::string owner = text.substr(0, dot), name = text.substr(dot + 1);
                for (const Info* info : m_used) {
                    if (owner != info->name) continue;
                    for (u32 i = 0; i < (info->*list).size(); ++i)
                        if (name == (info->*list)[i]) {
                            system = info;
                            index = i;
                            return;
                        }
                }
            }
            errors.push_back(where + "no " + what + " '" + text + "' among the systems game.compose uses");
        };
        Link link;
        resolve(row.when, &Info::events, "event", link.when, link.event);
        resolve(row.run, &Info::actions, "action", link.run, link.action);
        if (!row.also.empty()) resolve(row.also, &Info::events, "event", link.also, link.alsoEvent);
        link.target = row.target;
        if (link.target == FlowTarget::Inside && link.when &&
            std::none_of(m_used.begin(), m_used.end(), [](const Info* info) { return info->members != nullptr; }))
            errors.push_back(where + "no area system in game.compose, so nothing is Inside");
        link.from = row.from;
        link.row = ids[r];
        link.amount = row.amount;
        link.duration = row.duration.value;
        if (!row.from.empty()) { // FNV-1a
            u32 id = 2166136261u;
            for (const char ch : row.from) id = (id ^ static_cast<u8>(ch)) * 16777619u;
            link.source = id == kNoObject || id == 0 ? 1u : id;
        }
        m_links.push_back(std::move(link));
    }
    if (errors.size() == before) return true;
    m_links.clear();
    return false;
}

void Runner::tag(const char* kind, u32 slot, const std::string& name) { m_tags.push_back({kind, slot, name}); }

bool Runner::listens(const std::string& from) const {
    return std::any_of(m_links.begin(), m_links.end(), [&](const Link& link) { return link.from == from; });
}

void Runner::setVisitors(const char* kind, const u32* slots, const Vec3* points, u32 count) {
    m_visitorKind = kind;
    m_visitorSlots.assign(slots, slots + count);
    m_visitorPoints.assign(points, points + count);
}

void Runner::place(ComponentStore& store, const char* kind, u32 slot, u32 tick) {
    for (size_t i = 0; i < store.m_columns.size(); ++i) {
        ComponentStore::Column& c = store.m_columns[i];
        if (c.kind != kind) continue;
        if (slot >= c.capacity()) c.resize(slot + 1);
        attach(store, i, slot, 1, tick);
    }
}

void Runner::runFlow(ComponentStore& store, u32 tick) {
    // Rows in table order over the events so far; what their actions report makes the next wave
    size_t begin = 0;
    for (u32 wave = 0; wave < kMaxFlowWaves && begin < m_events.size(); ++wave) {
        const size_t end = m_events.size();
        for (const Link& link : m_links) {
            for (size_t e = begin; e < end; ++e) {
                const Fired fired = m_events[e]; // a copy: actions append
                if (fired.system != link.when || fired.event.event != link.event) continue;
                if (!link.from.empty() && std::none_of(m_tags.begin(), m_tags.end(), [&](const Tag& t) {
                        return t.slot == fired.event.slot && t.name == link.from && t.kind == fired.kind;
                    }))
                    continue;
                if (link.also &&
                    std::none_of(m_events.begin(), m_events.begin() + static_cast<std::ptrdiff_t>(end), [&](const Fired& other) {
                        return other.system == link.also && other.event.event == link.alsoEvent && other.event.slot == fired.event.slot &&
                               std::strcmp(other.kind, fired.kind) == 0;
                    }))
                    continue;
                u32 source = link.source;
                if (!source) {
                    for (size_t i = 0; i < store.m_columns.size(); ++i)
                        if (store.m_columns[i].info == fired.system && store.m_columns[i].kind == fired.kind)
                            source = static_cast<u32>((i + 1) << 16) | fired.event.slot;
                }
                const auto apply = [&](const std::string& kind, u32 slot) {
                    for (size_t i = 0; i < store.m_columns.size(); ++i) {
                        ComponentStore::Column& c = store.m_columns[i];
                        if (c.info != link.run || c.kind != kind) continue;
                        const auto trace = [&](const char* note) {
                            if (t_trace.size() == kFlowTraceLines) t_trace.erase(t_trace.begin());
                            t_trace.push_back({tick, link.row + ": " + link.when->name + "." + link.when->events[link.event] + " " +
                                                         fired.kind + " #" + std::to_string(fired.event.slot) + " -> " + link.run->name +
                                                         "." + link.run->actions[link.action] + " " + kind + " #" + std::to_string(slot) +
                                                         note});
                        };
                        if (!c.info->act || slot >= c.capacity() || !c.live[slot]) return trace(" (not attached)");
                        Context context = this->context(i, tick);
                        context.duration = link.duration;
                        context.source = source;
                        const bool done = c.info->act(context, c.at(slot), slot, link.action, link.amount * fired.event.value);
                        trace(done ? "" : " (nothing happened)");
                        collect(store, i);
                        return;
                    }
                };
                switch (link.target) {
                case FlowTarget::Self: apply(fired.kind, fired.event.slot); break;
                case FlowTarget::Other:
                    if (fired.event.other != kNoObject) apply(m_visitorKind, fired.event.other);
                    break;
                case FlowTarget::All:
                    for (const u32 slot : m_visitorSlots) apply(m_visitorKind, slot);
                    break;
                case FlowTarget::Inside: {
                    u64 inside = 0; // of the areas the reporting object has
                    for (const ComponentStore::Column& c : store.m_columns) {
                        const u32 slot = fired.event.slot;
                        if (c.info->members && c.kind == fired.kind && slot < c.capacity() && c.live[slot])
                            inside |= c.info->members(c.at(slot));
                    }
                    for (const u32 slot : m_visitorSlots)
                        if (slot < 64 && (inside >> slot & 1)) apply(m_visitorKind, slot);
                    break;
                }
                }
            }
        }
        begin = end;
    }
}

Context Runner::context(size_t column, u32 tick) {
    Context c;
    c.tick = tick;
    c.tuning = m_tuning[column].data();
    c.events = &m_scratch;
    c.points = m_visitorPoints.data();
    c.pointSlots = m_visitorSlots.data();
    c.pointCount = static_cast<u32>(m_visitorSlots.size());
    return c;
}

void Runner::collect(const ComponentStore& store, size_t column) {
    const ComponentStore::Column& c = store.m_columns[column];
    for (const Event& e : m_scratch) m_events.push_back({c.info, c.kind.c_str(), e});
    m_scratch.clear();
}

void Runner::attach(ComponentStore& store, size_t column, u32 slot, u32 generation, u32 tick) {
    ComponentStore::Column& c = store.m_columns[column];
    if (c.live[slot] && c.generation[slot] == generation) return;
    c.info->construct(c.at(slot));
    c.live[slot] = 1;
    c.generation[slot] = generation;
    if (c.info->init) {
        Context context = this->context(column, tick);
        c.info->init(context, c.at(slot), slot);
        collect(store, column);
    }
}

bool Runner::actOn(ComponentStore& store, const char* kind, u32 slot, u32 generation, const char* system, const char* action,
                   f32 amount, u32 tick) {
    for (size_t i = 0; i < store.m_columns.size(); ++i) {
        ComponentStore::Column& c = store.m_columns[i];
        if (c.kind != kind || std::strcmp(c.info->name, system) != 0) continue;
        if (!c.info->act || generation == 0) return false;
        if (slot >= c.capacity()) c.resize(slot + 1);
        attach(store, i, slot, generation, tick);
        for (u32 a = 0; a < c.info->actions.size(); ++a) {
            if (std::strcmp(c.info->actions[a], action) != 0) continue;
            Context context = this->context(i, tick);
            const bool done = c.info->act(context, c.at(slot), slot, a, amount);
            collect(store, i);
            return done;
        }
        return false;
    }
    return false;
}

void Runner::step(ComponentStore& store, u32 tick) {
    std::erase_if(t_trace, [&](const FlowTrace& line) { return line.tick >= tick; });
    for (const size_t i : m_order) {
        if (i == kFlowStep) {
            runFlow(store, tick);
            continue;
        }
        if (steppedByGame(*store.m_columns[i].info)) continue;
        stepColumn(store, i, tick);
    }
}

void Runner::stepSystem(ComponentStore& store, u32 tick, const char* system) {
    for (const size_t i : m_order)
        if (i != kFlowStep && std::strcmp(store.m_columns[i].info->name, system) == 0) stepColumn(store, i, tick);
}

bool Runner::steppedByGame(const Info& info) const {
    for (const std::string& name : m_byGame)
        if (name == info.name) return true;
    return false;
}

void Runner::stepColumn(ComponentStore& store, size_t column, u32 tick) {
    ComponentStore::Column& c = store.m_columns[column];
    feed(store, column);
    if (!c.info->step) return;
    Context context = this->context(column, tick);
    c.info->step(context, c.items.data(), c.live.data(), c.capacity());
    collect(store, column);
}

void Runner::feed(ComponentStore& store, size_t column) {
    for (const Wire& wire : m_wires) {
        if (wire.to != column) continue;
        ComponentStore::Column& to = store.m_columns[column];
        const ComponentStore::Column& from = store.m_columns[wire.from];
        const u32 count = std::min(to.capacity(), from.capacity());
        for (u32 slot = 0; slot < count; ++slot) // both attached to the same object
            if (to.live[slot] && from.live[slot] && to.generation[slot] == from.generation[slot])
                to.info->input(to.at(slot), wire.input, from.info->output(from.at(slot), wire.output));
    }
}

} // namespace mealkit::systems
