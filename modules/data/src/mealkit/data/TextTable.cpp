// Vendored copy of module-data v0.1.26; change it in that repo (tools\module.ps1 update), not here.
#include "mealkit/data/TextTable.h"

#include "mealkit/platform/Paths.h"

#include <algorithm>
#include <cstdlib>
#include <map>
#include <set>

namespace mealkit::data {
namespace {

size_t countOf(const std::string& text) { return static_cast<size_t>(std::max(1, std::atoi(text.c_str()))); }

bool isKeyLine(const TextCells& c) { return c[0] == "key" && (c.size() == 2 || c.size() == 3); }

struct Keys {
    size_t all = 1;
    std::map<std::string, size_t> of;
    void read(const TextCells& c) {
        if (c.size() == 2) all = countOf(c[1]);
        else of[c[1]] = countOf(c[2]);
    }
    size_t count(const TextCells& c) const {
        const auto own = of.find(c[0]);
        return std::min(own == of.end() ? all : own->second, c.size());
    }
    TextCells key(const TextCells& c) const { return {c.begin(), c.begin() + static_cast<std::ptrdiff_t>(count(c))}; }
};

std::string joined(const TextCells& cells) {
    std::string out;
    for (size_t i = 0; i < cells.size(); ++i) out += (i ? "\t" : "") + cells[i];
    return out;
}

std::string clean(std::string cell) {
    for (char& c : cell)
        if (c == '\t' || c == '\n' || c == '\r') c = ' ';
    return cell;
}

// The same first n cells
bool startsWith(const TextCells& row, const TextCells& key, size_t n) {
    return row.size() >= n && key.size() >= n && std::equal(row.begin(), row.begin() + static_cast<std::ptrdiff_t>(n), key.begin());
}

// "<key cells> <tab> -": the made rows of that key are left out
bool takesOut(const TextCells& row, size_t keys) { return row.size() == keys + 1 && row.back() == "-"; }

} // namespace

TextCells textCells(const std::string& line) {
    TextCells out;
    size_t start = 0;
    for (size_t tab; (tab = line.find('\t', start)) != std::string::npos; start = tab + 1) out.push_back(line.substr(start, tab - start));
    out.push_back(line.substr(start));
    return out;
}

std::vector<MergedRow> mergeHandRows(const std::vector<TextCells>& made, const std::vector<TextCells>& hand) {
    Keys keys;
    for (const TextCells& row : hand)
        if (isKeyLine(row)) keys.read(row);
    std::map<TextCells, std::vector<size_t>> byKey;
    for (size_t i = 0; i < hand.size(); ++i)
        if (!isKeyLine(hand[i])) byKey[keys.key(hand[i])].push_back(i);
    std::set<TextCells> placed;
    std::vector<MergedRow> out;
    const auto place = [&](const TextCells& key) {
        if (!placed.insert(key).second) return;
        for (size_t i : byKey[key])
            if (!takesOut(hand[i], key.size())) out.push_back({true, i});
    };
    for (size_t i = 0; i < made.size(); ++i) {
        const TextCells key = keys.key(made[i]);
        if (byKey.count(key)) place(key);
        else out.push_back({false, i});
    }
    for (const TextCells& row : hand)
        if (!isKeyLine(row)) place(keys.key(row));
    return out;
}

const TextRowKind* TextTableInfo::kindOf(const TextCells& cells) const {
    const TextRowKind* any = nullptr;
    for (const TextRowKind& k : kinds) {
        if (k.first.empty()) any = &k;
        else if (!cells.empty() && k.first == cells[0]) return &k;
    }
    return any;
}

std::vector<TextTableInfo> readTextTableInfos(const std::string& text, std::string* errors) {
    std::vector<TextTableInfo> out;
    size_t number = 0;
    const auto wrong = [&](const std::string& what) {
        if (errors) *errors += (errors->empty() ? "" : "\n") + std::to_string(number) + ": " + what;
    };
    bool format = false;
    for (size_t start = 0; start < text.size();) {
        size_t end = text.find('\n', start);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(start, end - start);
        start = end + 1;
        ++number;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == '#') continue;
        if (!format) { // another program's tables.txt is not ours
            if (line != "@format text-tables 1") {
                wrong("the first line has to be '@format text-tables 1'");
                return {};
            }
            format = true;
            continue;
        }
        const TextCells c = textCells(line);
        const auto cell = [&](size_t i) { return i < c.size() && c[i] != "-" ? c[i] : std::string(); };
        if (c[0] == "table" && c.size() >= 2 && !c[1].empty()) {
            out.push_back({c[1], cell(2), cell(3), {}});
        } else if (c[0] == "rows" && c.size() >= 2 && !out.empty()) {
            out.back().kinds.push_back({c[1] == "*" ? std::string() : c[1], c.size() > 2 ? countOf(c[2]) : 1, {}});
        } else if (c[0] == "column" && c.size() >= 2 && !out.empty() && !out.back().kinds.empty()) {
            out.back().kinds.back().columns.push_back({c[1], cell(2), cell(3)});
        } else {
            wrong("expected table, rows or column (after a table and its rows): " + c[0]);
        }
    }
    return out;
}

// ---------------------------------------------------------------- TextTable

std::vector<TextTable::Line> TextTable::parse(const std::string& text) {
    std::vector<Line> out;
    for (size_t start = 0; start < text.size();) {
        size_t end = text.find('\n', start);
        if (end == std::string::npos) end = text.size();
        Line line{text.substr(start, end - start), {}};
        start = end + 1;
        if (!line.text.empty() && line.text.back() == '\r') line.text.pop_back();
        if (!line.text.empty() && line.text[0] != '#') line.cells = textCells(line.text);
        out.push_back(std::move(line));
    }
    return out;
}

bool TextTable::open(const std::string& folder, TextTableInfo info) {
    const std::string table = nativePath(folder + "/" + info.file), hand = nativePath(folder + "/hand/" + info.file);
    m_folder = folder;
    m_info = std::move(info);
    m_corrects = !m_info.madeBy.empty() || fileExists(hand);
    m_path = m_corrects ? hand : table;
    m_madePath = m_corrects ? table : std::string();
    m_made.clear();
    m_madeTime = m_corrects ? fileWriteTime(table) : 0;
    m_time = fileWriteTime(m_path);
    std::string made, own;
    const bool readMade = m_corrects && readTextFile(table, made);
    const bool readOwn = readTextFile(m_path, own);
    if (readMade) m_made = parse(made);
    m_eol = (readOwn ? own : made).find("\r\n") != std::string::npos ? "\r\n" : "\n";
    setText(own);
    m_dirty = false;
    return readMade || readOwn;
}

void TextTable::setText(const std::string& text) {
    m_lines = parse(text);
    m_dirty = true;
    merge();
}

std::string TextTable::text() const {
    std::string out;
    for (const Line& l : m_lines) out += (l.cells.empty() ? l.text : joined(l.cells)) + m_eol;
    return out;
}

void TextTable::merge() {
    std::vector<TextCells> made, own;
    std::vector<size_t> madeLine, ownLine;
    for (size_t i = 0; i < m_made.size(); ++i)
        if (!m_made[i].cells.empty()) made.push_back(m_made[i].cells), madeLine.push_back(i);
    for (size_t i = 0; i < m_lines.size(); ++i)
        if (!m_lines[i].cells.empty()) own.push_back(m_lines[i].cells), ownLine.push_back(i);
    m_rows.clear();
    m_removed.clear();
    if (!m_corrects) {
        for (size_t i = 0; i < own.size(); ++i) m_rows.push_back({own[i], false, false, ownLine[i]});
        return;
    }
    Keys keys;
    for (const TextCells& c : own)
        if (isKeyLine(c)) keys.read(c);
    std::set<TextCells> madeKeys;
    for (const TextCells& c : made) madeKeys.insert(keys.key(c));
    for (const MergedRow& r : mergeHandRows(made, own)) {
        const TextCells& c = r.hand ? own[r.index] : made[r.index];
        m_rows.push_back({c, r.hand, r.hand && madeKeys.count(keys.key(c)) > 0, r.hand ? ownLine[r.index] : madeLine[r.index]});
    }
    for (size_t i = 0; i < own.size(); ++i)
        if (!isKeyLine(own[i]) && takesOut(own[i], keys.key(own[i]).size()) && madeKeys.count(keys.key(own[i]))) m_removed.push_back(ownLine[i]);
}

size_t TextTable::keysOf(const TextCells& cells) const {
    Keys keys;
    bool any = false; // rows in the hand file already: what it says counts, not what tables.txt would like
    for (const Line& l : m_lines) {
        if (l.cells.empty()) continue;
        if (isKeyLine(l.cells)) keys.read(l.cells);
        else any = any || l.cells[0] == cells[0] || !m_info.kindOf(cells) || m_info.kindOf(cells)->first.empty();
    }
    const TextRowKind* kind = m_info.kindOf(cells);
    if (!any && kind && keys.all == 1 && !keys.of.count(cells[0])) return std::min(kind->keys, cells.size());
    return keys.count(cells);
}

// Before the first row of a kind goes into the hand file: how many of its cells are the key, when that isn't 1
void TextTable::declareKey(const TextCells& cells) {
    Keys keys;
    size_t at = 0; // behind the comments the file starts with
    while (at < m_lines.size() && m_lines[at].cells.empty()) ++at;
    for (const Line& l : m_lines)
        if (!l.cells.empty() && isKeyLine(l.cells)) keys.read(l.cells);
    const size_t want = keysOf(cells);
    if (want == keys.count(cells)) return;
    const TextRowKind* kind = m_info.kindOf(cells);
    TextCells line = kind && kind->first.empty() ? TextCells{"key", std::to_string(want)} : TextCells{"key", cells[0], std::to_string(want)};
    m_lines.insert(m_lines.begin() + static_cast<std::ptrdiff_t>(at), Line{{}, std::move(line)});
}

void TextTable::takeOver(size_t row) {
    const Row r = m_rows[row];
    if (!m_corrects || r.hand) return;
    declareKey(r.cells);
    const size_t n = keysOf(r.cells);
    for (const Line& l : m_made)
        if (startsWith(l.cells, r.cells, n) && keysOf(l.cells) == n) m_lines.push_back({{}, l.cells});
}

bool TextTable::canSet(size_t row, size_t column) const {
    if (row >= m_rows.size()) return false;
    const Row& r = m_rows[row];
    return !m_corrects || (r.hand && !r.covers) || column >= keysOf(r.cells);
}

bool TextTable::set(size_t row, size_t column, const std::string& value) {
    if (!canSet(row, column)) return false;
    TextCells cells = m_rows[row].cells;
    if (column >= cells.size()) {
        if (value.empty()) return false;
        cells.resize(column + 1);
    }
    if (cells[column] == clean(value)) return false;
    cells[column] = value;
    return setCells(row, cells);
}

bool TextTable::setCells(size_t row, const TextCells& given) {
    if (row >= m_rows.size() || given.empty()) return false;
    TextCells cells;
    for (const std::string& c : given) cells.push_back(clean(c));
    // The line would be read as something else
    if (cells[0].empty() ? cells.size() == 1 : cells[0][0] == '#') return false;
    if (m_corrects && isKeyLine(cells)) return false;
    const Row before = m_rows[row];
    if (cells == before.cells) return false;
    for (size_t i = 0; i < std::max(cells.size(), before.cells.size()); ++i)
        if ((i < cells.size() ? cells[i] : std::string()) != (i < before.cells.size() ? before.cells[i] : std::string()) && !canSet(row, i)) return false;
    size_t line = before.line;
    if (m_corrects && !before.hand) {
        // Which of the made rows with this key it is: the taken over ones come in the same order
        const size_t n = keysOf(before.cells);
        size_t nth = 0;
        for (size_t i = 0; i < before.line; ++i) {
            const TextCells& c = m_made[i].cells;
            if (startsWith(c, before.cells, n) && keysOf(c) == n) ++nth;
        }
        declareKey(before.cells); // first: it moves the lines
        const size_t start = m_lines.size();
        takeOver(row);
        line = start + nth;
    }
    m_lines[line] = {{}, std::move(cells)};
    m_dirty = true;
    merge();
    return true;
}

bool TextTable::insert(size_t after, TextCells cells) {
    for (std::string& c : cells) c = clean(c);
    if (cells.empty() || (cells[0].empty() ? cells.size() == 1 : cells[0][0] == '#') || (m_corrects && isKeyLine(cells))) return false;
    size_t at = m_lines.size();
    if (m_corrects) {
        declareKey(cells);
        // A made row's own key: the others of that key come along, or they would go
        const size_t n = keysOf(cells);
        for (size_t i = 0; i < m_rows.size(); ++i)
            if (!m_rows[i].hand && startsWith(m_rows[i].cells, cells, n)) {
                takeOver(i);
                break;
            }
        at = m_lines.size();
    } else if (after < m_rows.size()) {
        at = m_rows[after].line + 1;
    }
    m_lines.insert(m_lines.begin() + static_cast<std::ptrdiff_t>(at), Line{{}, std::move(cells)});
    m_dirty = true;
    merge();
    return true;
}

bool TextTable::remove(size_t row) {
    if (row >= m_rows.size()) return false;
    const Row r = m_rows[row];
    if (!m_corrects || r.hand) {
        const size_t n = keysOf(r.cells);
        m_lines.erase(m_lines.begin() + static_cast<std::ptrdiff_t>(r.line));
        if (r.covers) { // the last of its key: without a line the made rows would be back
            const bool left = std::any_of(m_lines.begin(), m_lines.end(), [&](const Line& l) {
                return startsWith(l.cells, r.cells, n) && !isKeyLine(l.cells);
            });
            if (!left) {
                TextCells out(r.cells.begin(), r.cells.begin() + static_cast<std::ptrdiff_t>(n));
                out.push_back("-");
                m_lines.push_back({{}, std::move(out)});
            }
        }
    } else {
        declareKey(r.cells);
        const size_t n = keysOf(r.cells);
        std::vector<Line> others;
        for (size_t i = 0; i < m_made.size(); ++i) {
            const TextCells& c = m_made[i].cells;
            if (i != r.line && startsWith(c, r.cells, n) && keysOf(c) == n) others.push_back({{}, c});
        }
        if (others.empty()) {
            TextCells out(r.cells.begin(), r.cells.begin() + static_cast<std::ptrdiff_t>(n));
            out.push_back("-");
            others.push_back({{}, std::move(out)});
        }
        m_lines.insert(m_lines.end(), others.begin(), others.end());
    }
    m_dirty = true;
    merge();
    return true;
}

bool TextTable::restore(size_t row) {
    if (row >= m_rows.size() || !m_rows[row].covers) return false;
    const TextCells cells = m_rows[row].cells;
    const size_t n = keysOf(cells);
    std::erase_if(m_lines, [&](const Line& l) {
        return startsWith(l.cells, cells, n) && !isKeyLine(l.cells) && std::min(keysOf(l.cells), n) == n;
    });
    m_dirty = true;
    merge();
    return true;
}

bool TextTable::restoreRemoved() {
    if (m_removed.empty()) return false;
    for (size_t i = m_removed.size(); i-- > 0;) m_lines.erase(m_lines.begin() + static_cast<std::ptrdiff_t>(m_removed[i]));
    m_dirty = true;
    merge();
    return true;
}

bool TextTable::save() {
    createDirectories(parentDirectory(m_path));
    if (!writeTextFile(m_path, text())) return false;
    m_time = fileWriteTime(m_path);
    m_dirty = false;
    return true;
}

bool TextTable::changedOnDisk() const {
    return fileWriteTime(m_path) != m_time || (!m_madePath.empty() && fileWriteTime(m_madePath) != m_madeTime);
}

} // namespace mealkit::data
