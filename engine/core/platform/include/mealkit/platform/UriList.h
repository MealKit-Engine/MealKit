#pragma once

#include <string>
#include <string_view>
#include <vector>

// The "text/uri-list" that a file manager hands over in a drag (RFC 2483): the local files in it, as UTF-8 paths
namespace mealkit {

// other: counts the lines that aren't a file of this computer. host: this computer's name ("" accepts only "file:///" and "localhost")
inline std::vector<std::string> filesFromUriList(std::string_view list, std::string_view host, unsigned& other) {
    const auto digit = [](char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; };
    std::vector<std::string> out;
    size_t at = 0;
    while (at < list.size()) {
        size_t end = list.find_first_of("\r\n", at);
        if (end == std::string_view::npos) end = list.size();
        std::string_view line = list.substr(at, end - at);
        at = end + 1;
        while (!line.empty() && line.back() == '\0') line.remove_suffix(1);
        if (line.empty() || line[0] == '#') continue;
        if (line.substr(0, 5) != "file:") {
            ++other;
            continue;
        }
        line.remove_prefix(5);
        if (line.substr(0, 2) == "//") { // "//host/path"
            line.remove_prefix(2);
            const size_t slash = line.find('/');
            const std::string_view from = line.substr(0, slash == std::string_view::npos ? line.size() : slash);
            if (slash == std::string_view::npos || (!from.empty() && from != "localhost" && from != host)) {
                ++other;
                continue;
            }
            line.remove_prefix(slash);
        }
        std::string path;
        for (size_t i = 0; i < line.size(); ++i) {
            if (line[i] == '%' && i + 2 < line.size() && digit(line[i + 1]) >= 0 && digit(line[i + 2]) >= 0) {
                path += static_cast<char>(digit(line[i + 1]) * 16 + digit(line[i + 2]));
                i += 2;
            } else {
                path += line[i];
            }
        }
        if (path.empty() || path[0] != '/' || path.find('\0') != std::string::npos) ++other;
        else out.push_back(std::move(path));
    }
    return out;
}

} // namespace mealkit
