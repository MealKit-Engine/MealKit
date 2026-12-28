#include "mealkit/core/CompositionFix.h"

#include "mealkit/core/Reflect.h"

#include <algorithm>
#include <cstring>

namespace mealkit::systems {
namespace {

using Type = Mistake::Type;

size_t distance(const std::string& a, const std::string& b) {
    std::vector<size_t> row(b.size() + 1);
    for (size_t j = 0; j <= b.size(); ++j) row[j] = j;
    for (size_t i = 1; i <= a.size(); ++i) {
        size_t diagonal = row[0];
        row[0] = i;
        for (size_t j = 1; j <= b.size(); ++j) {
            const size_t above = row[j];
            row[j] = std::min({row[j] + 1, row[j - 1] + 1, diagonal + (a[i - 1] == b[j - 1] ? 0 : 1)});
            diagonal = above;
        }
    }
    return row[b.size()];
}

// The names close to a misspelled one, closest first, at most three. A name whose last part ("objects.trigger.enter" -> "enter") is the
// same counts as close: the system in front is what was mistaken.
std::vector<std::string> close(const std::string& name, const std::vector<std::string>& names) {
    const auto last = [](const std::string& s) { return s.substr(s.rfind('.') + 1); };
    const size_t limit = std::clamp<size_t>(name.size() / 3, 1, 4);
    std::vector<std::pair<size_t, std::string>> found;
    for (const std::string& candidate : names) {
        size_t d = distance(name, candidate);
        if (d > limit && !name.empty() && last(candidate) == last(name)) d = limit + 1;
        else if (d > limit) continue;
        if (candidate != name) found.emplace_back(d, candidate);
    }
    std::stable_sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    std::vector<std::string> out;
    for (auto& [d, candidate] : found)
        if (out.size() < 3 && std::find(out.begin(), out.end(), candidate) == out.end()) out.push_back(std::move(candidate));
    return out;
}

// game.compose as lines, with where each belongs
struct Lines {
    struct Line {
        std::string text;
        std::string kind, use; // the `kind` and `use` it is under or starts ("" outside)
        std::string word, rest; // its first word and what follows, without comments
    };
    std::vector<Line> lines;

    explicit Lines(std::string_view source) {
        std::string kind, use;
        size_t useIndent = 0;
        for (size_t at = 0; at < source.size();) {
            size_t end = source.find('\n', at);
            if (end == std::string_view::npos) end = source.size();
            Line line;
            line.text = std::string(source.substr(at, end - at));
            at = end + 1;
            const size_t from = line.text.find_first_not_of(" \t\r");
            if (from != std::string::npos && line.text[from] != '#') {
                const size_t to = line.text.find_last_not_of(" \t\r") + 1;
                const size_t space = std::min(line.text.find_first_of(" \t", from), to);
                line.word = line.text.substr(from, space - from);
                const size_t rest = line.text.find_first_not_of(" \t", space);
                if (rest < to) line.rest = line.text.substr(rest, to - rest);
                if (from == 0) {
                    kind = line.word == "kind" ? line.rest : "";
                    use.clear();
                } else if (!kind.empty() && line.word == "use" && (use.empty() || from <= useIndent)) {
                    use = line.rest;
                    useIndent = from;
                }
            }
            line.kind = kind;
            line.use = use;
            lines.push_back(std::move(line));
        }
    }

    std::string text() const {
        std::string out;
        for (const Line& line : lines) out += line.text + "\n";
        return out;
    }
    bool isUse(size_t i) const { return lines[i].word == "use" && !lines[i].use.empty() && lines[i].rest == lines[i].use; }
    // The `nth` line that starts `use system` under `kind`, or the number of lines
    size_t findUse(const std::string& kind, const std::string& system, int nth = 0) const {
        for (size_t i = 0; i < lines.size(); ++i)
            if (isUse(i) && lines[i].kind == kind && lines[i].use == system && nth-- == 0) return i;
        return lines.size();
    }
    // Past the last line that belongs to the `use` at i: comments and blank lines after its settings go with what follows
    size_t endOfUse(size_t i) const {
        size_t end = i + 1;
        for (size_t j = i + 1; j < lines.size() && lines[j].kind == lines[i].kind && !lines[j].kind.empty(); ++j) {
            if (lines[j].word.empty()) continue;
            if (isUse(j) || lines[j].word == "kind") break;
            end = j + 1;
        }
        return end;
    }
};

std::string replaceLast(const std::string& text, const std::string& from, const std::string& to) {
    const size_t at = text.rfind(from);
    return at == std::string::npos ? text : text.substr(0, at) + to + text.substr(at + from.size());
}
std::string replaceFirst(const std::string& text, const std::string& from, const std::string& to) {
    const size_t at = text.find(from);
    return at == std::string::npos ? text : text.substr(0, at) + to + text.substr(at + from.size());
}

} // namespace

std::vector<Fix> fixesFor(const Mistake& mistake, const std::vector<Info>& systems, const Composition& composition, std::string_view source) {
    std::vector<Fix> fixes;
    const auto compose = [&](Fix::Type type, const std::string& name, std::string text) {
        fixes.push_back({type, name, std::move(text), {}, {}, {}});
    };
    const auto row = [&](Fix::Type type, const std::string& name, const std::string& value) {
        fixes.push_back({type, name, {}, mistake.row, type == Fix::Type::DeleteRow ? std::string() : mistake.name, value});
    };
    const Info* info = nullptr;
    for (const Info& candidate : systems)
        if (mistake.system == candidate.name) info = &candidate;
    const auto isUsed = [&](const std::string& name) {
        return std::any_of(composition.kinds.begin(), composition.kinds.end(), [&](const Composition::Kind& k) {
            return std::any_of(k.uses.begin(), k.uses.end(), [&](const Composition::Use& u) { return u.system == name; });
        });
    };
    // Takes the nth `use` off its kind, and out of the order when nothing else uses it
    const auto removeUse = [&](int nth) {
        Lines lines(source);
        const size_t at = lines.findUse(mistake.kind, mistake.system, nth);
        if (at == lines.lines.size()) return;
        lines.lines.erase(lines.lines.begin() + static_cast<std::ptrdiff_t>(at), lines.lines.begin() + static_cast<std::ptrdiff_t>(lines.endOfUse(at)));
        std::string text = lines.text();
        const bool elsewhere = std::any_of(lines.lines.begin(), lines.lines.end(), [&](const Lines::Line& l) { return l.word == "use" && l.use == mistake.system; });
        if (!elsewhere && std::find(composition.order.begin(), composition.order.end(), mistake.system) != composition.order.end()) {
            std::vector<std::string> order = composition.order;
            std::erase(order, mistake.system);
            text = withOrder(text, order);
        }
        compose(Fix::Type::RemoveSystem, mistake.system, std::move(text));
    };
    // The line of the setting `mistake.name` under the system
    const auto editSetting = [&](auto&& edit) -> std::string {
        Lines lines(source);
        const size_t use = lines.findUse(mistake.kind, mistake.system);
        if (use == lines.lines.size()) return {};
        const size_t end = lines.endOfUse(use);
        for (size_t i = use + 1; i < end; ++i) {
            if (lines.lines[i].word != mistake.name || lines.lines[i].rest != mistake.value) continue;
            if (!edit(lines.lines[i].text)) lines.lines.erase(lines.lines.begin() + static_cast<std::ptrdiff_t>(i));
            return lines.text();
        }
        return {};
    };
    const auto useSetting = [&](const std::vector<std::string>& names) {
        for (const std::string& name : close(mistake.name, names))
            compose(Fix::Type::UseName, name, editSetting([&](std::string& text) { return text = replaceFirst(text, mistake.name, name), true; }));
    };
    const auto dropSetting = [&] { compose(Fix::Type::DefaultValue, mistake.name, editSetting([](std::string&) { return false; })); };

    switch (mistake.type) {
    case Type::Other: break;
    case Type::UnknownSystem: {
        std::vector<std::string> names;
        const Composition::Kind* kind = nullptr;
        for (const Composition::Kind& k : composition.kinds)
            if (k.name == mistake.kind) kind = &k;
        for (const Info& candidate : systems) {
            if (!candidate.state && !candidate.view) continue;
            if ((candidate.match || candidate.view) != (mistake.kind == kMatchKind)) continue;
            if (!candidate.kinds.empty() && std::none_of(candidate.kinds.begin(), candidate.kinds.end(), [&](const char* k) { return mistake.kind == k; })) continue;
            if (kind && std::any_of(kind->uses.begin(), kind->uses.end(), [&](const Composition::Use& u) { return u.system == candidate.name; })) continue;
            names.push_back(candidate.name);
        }
        for (const std::string& name : close(mistake.system, names)) {
            Lines lines(source);
            const size_t at = lines.findUse(mistake.kind, mistake.system);
            if (at == lines.lines.size()) break;
            lines.lines[at].text = replaceLast(lines.lines[at].text, mistake.system, name);
            // The order follows: the wrong name gives way, and the right one is there once (a view system has no place in it)
            std::vector<std::string> order;
            const bool wasThere = std::find(composition.order.begin(), composition.order.end(), name) != composition.order.end();
            const Info* chosen = nullptr;
            for (const Info& candidate : systems)
                if (name == candidate.name) chosen = &candidate;
            for (const std::string& step : composition.order) {
                if (step != mistake.system) order.push_back(step);
                else if (!wasThere && !(chosen && chosen->view)) order.push_back(name);
            }
            compose(Fix::Type::UseName, name, withOrder(lines.text(), order));
        }
        removeUse(0);
        break;
    }
    case Type::NeedsMatch: {
        Lines lines(source);
        const size_t at = lines.findUse(mistake.kind, mistake.system);
        if (at == lines.lines.size()) break;
        const auto first = lines.lines.begin() + static_cast<std::ptrdiff_t>(at), last = lines.lines.begin() + static_cast<std::ptrdiff_t>(lines.endOfUse(at));
        const std::vector<Lines::Line> moved(first, last);
        lines.lines.erase(first, last);
        if (lines.findUse(kMatchKind, mistake.system) == lines.lines.size()) { // already there: only the wrong one goes
            size_t match = 0;
            while (match < lines.lines.size() && !(lines.lines[match].word == "kind" && lines.lines[match].rest == kMatchKind)) ++match;
            if (match == lines.lines.size()) { // a new kind, before the first one
                match = 0;
                while (match < lines.lines.size() && lines.lines[match].word != "kind") ++match;
                lines.lines.insert(lines.lines.begin() + static_cast<std::ptrdiff_t>(match), {{"kind " + std::string(kMatchKind), kMatchKind, "", "kind", kMatchKind}, {}});
            }
            lines.lines.insert(lines.lines.begin() + static_cast<std::ptrdiff_t>(match) + 1, moved.begin(), moved.end());
        }
        std::string text = lines.text();
        if (info && info->view) { // settings only: no place in the order
            std::vector<std::string> order = composition.order;
            if (std::erase(order, mistake.system)) text = withOrder(text, order);
        }
        compose(Fix::Type::MoveToMatch, mistake.system, std::move(text));
        break;
    }
    case Type::WrongKind: removeUse(0); break;
    case Type::UsedTwice: removeUse(1); break;
    case Type::UnknownSetting:
        if (info && info->tuning) {
            const reflect::Instance defaults(*info->tuning);
            reflect::TextFields fields;
            reflect::toText(*info->tuning, defaults.data(), fields);
            std::vector<std::string> names;
            for (const auto& [name, value] : fields) names.push_back(name);
            useSetting(names);
        }
        dropSetting();
        break;
    case Type::BadValue: dropSetting(); break;
    case Type::UnknownInput:
        if (info) useSetting({info->inputs.begin(), info->inputs.end()});
        dropSetting();
        break;
    case Type::UnknownOutput: {
        std::vector<std::string> names;
        for (const Composition::Kind& kind : composition.kinds) {
            if (kind.name != mistake.kind) continue;
            for (const Composition::Use& use : kind.uses)
                for (const Info& candidate : systems)
                    if (use.system == candidate.name)
                        for (const char* output : candidate.outputs) names.push_back(use.system + "." + output);
        }
        for (const std::string& name : close(mistake.value.substr(1), names))
            compose(Fix::Type::UseName, name, editSetting([&](std::string& text) { return text = replaceLast(text, mistake.value, "@" + name), true; }));
        dropSetting();
        break;
    }
    case Type::OnlyInOrder:
    case Type::OrderedTwice: {
        std::vector<std::string> order;
        for (const std::string& name : composition.order)
            if (name != mistake.system || (mistake.type == Type::OrderedTwice && std::find(order.begin(), order.end(), name) == order.end())) order.push_back(name);
        compose(Fix::Type::RemoveFromOrder, mistake.system, withOrder(source, order));
        break;
    }
    case Type::NotInOrder:
    case Type::NoFlowStep: { // before `flow`, whose rows see this tick's events; `flow` itself goes last
        std::vector<std::string> order = composition.order;
        order.insert(std::find(order.begin(), order.end(), "flow"), mistake.system);
        compose(Fix::Type::AddToOrder, mistake.system, withOrder(source, order));
        break;
    }
    case Type::OrderAfter: {
        std::vector<std::string> order = composition.order;
        std::erase(order, mistake.value);
        order.insert(std::find(order.begin(), order.end(), mistake.system), mistake.value);
        compose(Fix::Type::MoveInOrder, mistake.value, withOrder(source, order));
        break;
    }
    case Type::RowName: {
        std::vector<std::string> names;
        if (mistake.name == "with") {
            for (const Info& candidate : systems) // the names are in the system's files, read again here: fixes are asked for rarely
                if (candidate.load && isUsed(candidate.name)) {
                    const FileNames files = fileNames(candidate);
                    names.insert(names.end(), files.with.begin(), files.with.end());
                }
            const bool takesNone = mistake.text.find("takes no 'with'") != std::string::npos;
            if (takesNone) names.clear();
            for (const std::string& name : close(mistake.value, names)) row(Fix::Type::UseName, name, name);
            if (fixes.empty() && names.size() == 1) row(Fix::Type::UseName, names[0], names[0]);
            if (takesNone) row(Fix::Type::ClearField, mistake.name, "");
        } else {
            for (const Info& candidate : systems)
                if (isUsed(candidate.name))
                    for (const char* name : mistake.name == "run" ? candidate.actions : candidate.events) names.push_back(std::string(candidate.name) + "." + name);
            for (const std::string& name : close(mistake.value, names)) row(Fix::Type::UseName, name, name);
            if (mistake.name == "also") row(Fix::Type::ClearField, mistake.name, "");
        }
        row(Fix::Type::DeleteRow, mistake.row, "");
        break;
    }
    case Type::RowNobodyInside:
        row(Fix::Type::ForEveryone, mistake.row, "All");
        row(Fix::Type::DeleteRow, mistake.row, "");
        break;
    }
    std::erase_if(fixes, [](const Fix& fix) { return fix.compose.empty() && fix.row.empty(); }); // the source had no such line
    return fixes;
}

} // namespace mealkit::systems
