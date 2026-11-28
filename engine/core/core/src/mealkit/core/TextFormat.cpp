#include "mealkit/core/TextFormat.h"

#include "mealkit/core/Log.h"

#include <mkcontract/Text.h>

#include <charconv>
#include <cstdlib>

namespace mealkit::text {

std::string formatLine(const Format& format) { return mkcontract::formatLine(format.kind, format.version); }

bool readFormatLine(std::string_view line, const Format& expected, const std::string& path, u32& version) {
    mkcontract::FormatLine f;
    switch (mkcontract::parseFormatLine(line, f)) {
    case mkcontract::FormatParse::NotFormat: return false;
    case mkcontract::FormatParse::Malformed:
        MEALKIT_WARN("%s: expected \"@format <kind> <version>\", got \"%.*s\" (ignored)", path.c_str(), static_cast<int>(line.size()), line.data());
        return true;
    case mkcontract::FormatParse::Ok: break;
    }
    version = f.version;
    if (f.kind != expected.kind)
        MEALKIT_WARN("%s: this is a '%s' file, expected '%s'", path.c_str(), f.kind.c_str(), expected.kind);
    else if (version > expected.version)
        MEALKIT_WARN("%s: written in %s format %u, this engine reads up to %u - unknown keys are ignored (update the engine)", path.c_str(),
                     expected.kind, version, expected.version);
    return true;
}

char* writeFloats(char* out, size_t capacity, const f32* values, u32 count) {
    char* p = out;
    char* const end = out + capacity - 1; // room for the null terminator
    for (u32 i = 0; i < count && p < end; ++i) {
        if (i > 0) *p++ = ' ';
        const f32 v = values[i] == 0.0f ? 0.0f : values[i]; // -0 becomes 0
        const std::to_chars_result r = std::to_chars(p, end, v);
        if (r.ec != std::errc{}) break;
        p = r.ptr;
    }
    *p = '\0';
    return p;
}

// ---------------------------------------------------------------- Line formats

std::string_view trim(std::string_view t) {
    while (!t.empty() && (t.front() == ' ' || t.front() == '\t')) t.remove_prefix(1);
    while (!t.empty() && (t.back() == ' ' || t.back() == '\t' || t.back() == '\r')) t.remove_suffix(1);
    return t;
}

std::string_view firstWord(std::string_view text, std::string_view& rest) {
    text = trim(text);
    size_t end = 0;
    while (end < text.size() && text[end] != ' ' && text[end] != '\t') ++end;
    rest = trim(text.substr(end));
    return text.substr(0, end);
}

void splitWords(std::string_view text, std::vector<std::string_view>& out) {
    out.clear();
    std::string_view rest = trim(text);
    while (!rest.empty()) out.push_back(firstWord(rest, rest));
}

bool parseNumber(std::string_view text, f32& out) {
    text = trim(text);
    if (text.empty()) return false;
    // strtof: Apple's libc++ has no float std::from_chars
    const std::string s(text);
    char* end = nullptr;
    out = std::strtof(s.c_str(), &end);
    return end == s.c_str() + s.size();
}

LineReader::LineReader(std::string_view source, const Format& format, std::string path)
    : m_source(source), m_format(format), m_path(std::move(path)) {
    if (m_source.size() >= 3 && static_cast<unsigned char>(m_source[0]) == 0xEF && static_cast<unsigned char>(m_source[1]) == 0xBB &&
        static_cast<unsigned char>(m_source[2]) == 0xBF)
        m_pos = 3; // UTF-8 BOM
}

bool LineReader::next(Line& out) {
    while (m_pos < m_source.size()) {
        const size_t end = m_source.find('\n', m_pos);
        std::string_view raw = m_source.substr(m_pos, end == std::string_view::npos ? std::string_view::npos : end - m_pos);
        m_pos = end == std::string_view::npos ? m_source.size() : end + 1;
        ++m_number;
        u32 indent = 0;
        size_t i = 0;
        for (; i < raw.size() && (raw[i] == ' ' || raw[i] == '\t'); ++i) indent += raw[i] == '\t' ? 4u : 1u;
        const std::string_view text = trim(raw.substr(i));
        if (text.empty() || text.front() == '#') continue;
        if (text.front() == '@' && !m_formatSeen) {
            m_formatSeen = true;
            mkcontract::FormatLine f;
            if (mkcontract::parseFormatLine(text, f) != mkcontract::FormatParse::Ok) {
                error(m_number, "expected \"@format " + std::string(m_format.kind) + " " + std::to_string(m_format.version) + "\"");
            } else if (f.kind != m_format.kind) {
                error(m_number, "this is a '" + f.kind + "' file, expected '" + m_format.kind + "'");
            } else {
                m_version = f.version;
                if (m_version > m_format.version)
                    error(m_number, "written in format " + std::to_string(m_version) + ", this engine reads up to " +
                                        std::to_string(m_format.version) + " (update the engine)");
            }
            continue;
        }
        out.number = m_number;
        out.indent = indent;
        out.text = text;
        return true;
    }
    return false;
}

bool LineReader::peek(Line& out) {
    const size_t pos = m_pos;
    const u32 number = m_number;
    const bool seen = m_formatSeen;
    const size_t errors = m_errors.size();
    const bool got = next(out);
    m_pos = pos;
    m_number = number;
    m_formatSeen = seen;
    m_errors.resize(errors);
    return got;
}

bool readBlocks(std::string_view source, const Format& format, const std::string& path, std::string_view keyword, std::vector<Block>& out,
                std::vector<std::string>& errors) {
    out.clear();
    LineReader r(source, format, path);
    Line line;
    while (r.next(line)) {
        std::string_view rest;
        const std::string_view word = firstWord(line.text, rest);
        if (line.indent == 0) {
            if (word != keyword) {
                r.error(line, "expected \"" + std::string(keyword) + " <name>\", got \"" + std::string(line.text) + "\"");
                continue;
            }
            std::string_view args;
            const std::string_view name = firstWord(rest, args);
            if (name.empty()) {
                r.error(line, std::string(keyword) + " needs a name");
                continue;
            }
            for (size_t i = 0; i < out.size(); ++i)
                if (out[i].name == name) {
                    r.error(line, "'" + std::string(name) + "' is also on line " + std::to_string(out[i].line) + " (this one is used)");
                    out.erase(out.begin() + static_cast<std::ptrdiff_t>(i));
                    break;
                }
            Block b;
            b.name = std::string(name);
            b.args = std::string(args);
            b.line = line.number;
            out.push_back(std::move(b));
            continue;
        }
        if (out.empty()) {
            r.error(line, "a field before the first " + std::string(keyword));
            continue;
        }
        out.back().fields.emplace_back(std::string(word), std::string(rest));
    }
    errors.insert(errors.end(), r.errors().begin(), r.errors().end());
    return r.errors().empty();
}

std::string writeBlocks(const std::vector<Block>& blocks, const Format& format, std::string_view keyword, std::string_view header) {
    std::string out;
    size_t start = 0;
    while (start < header.size()) { // every header line becomes a comment
        const size_t end = header.find('\n', start);
        const std::string_view l = header.substr(start, end == std::string_view::npos ? std::string_view::npos : end - start);
        out += l.empty() || l.front() == '#' ? std::string(l) : "# " + std::string(l);
        out += '\n';
        start = end == std::string_view::npos ? header.size() : end + 1;
    }
    out += formatLine(format) + "\n";
    for (const Block& b : blocks) {
        out += "\n" + std::string(keyword) + " " + b.name;
        if (!b.args.empty()) out += " " + b.args;
        out += '\n';
        for (const auto& f : b.fields)
            if (!f.second.empty()) out += "  " + f.first + " " + f.second + "\n";
    }
    return out;
}

void LineReader::error(u32 lineNumber, const std::string& message) {
    m_errors.push_back(m_path + "(" + std::to_string(lineNumber) + "): " + message);
}
void LineReader::error(const Line& line, const std::string& message) { error(line.number, message); }

} // namespace mealkit::text
