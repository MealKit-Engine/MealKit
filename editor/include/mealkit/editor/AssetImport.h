#pragma once

// Files dropped on the editor window from the file manager: which asset folder each one goes to, which files go along with a model and
// under which names. The rules are MkRender's import (its tool/AssetImport.h) held to the project folder layout (engine/tools/LayoutCheck.cpp):
//   - a file is copied, never moved; nothing that differs is overwritten unless the person says so
//   - "<file>.import" beside a file comes along
//   - a model's buffers stay beside it. Its pictures can't (models/ holds no pictures): they go to textures/<the model's folder>/<name>/ and
//     the model's copy names them there
// No window, no GPU. plan() changes nothing; apply() copies. Names are UTF-8, asset paths are relative to assets with '/'.
#include <mkcontract/Files.h>
#include <mkcontract/Json.h>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace mealkit::editor::assetimport {

namespace fs = std::filesystem;

constexpr size_t kMaxFiles = 500; // of one drop: a home folder let go by mistake isn't copied

inline std::string extensionOf(const std::string& file) {
    std::string e = mkcontract::utf8Of(mkcontract::pathOf(file).extension());
    for (char& c : e) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return e;
}
inline std::string nameOf(const std::string& file) {
    const fs::path p = mkcontract::pathOf(file);
    return mkcontract::utf8Of(p.has_filename() ? p.filename() : p.parent_path().filename());
}
inline bool isModel(const std::string& file) {
    const std::string e = extensionOf(file);
    return e == ".glb" || e == ".gltf" || e == ".vrm";
}
inline bool isPicture(const std::string& file) {
    const std::string e = extensionOf(file);
    return e == ".png" || e == ".jpg" || e == ".jpeg" || e == ".hdr" || e == ".dds" || e == ".ktx2";
}

// The asset folder that kind of file goes to when none was chosen. "": the editor doesn't import it
inline std::string homeFolder(const std::string& file) {
    const std::string e = extensionOf(file);
    if (isModel(file)) return "models";
    if (isPicture(file)) return "textures";
    if (e == ".wav" || e == ".ogg") return "sounds";
    if (e == ".ttf" || e == ".otf") return "fonts";
    if (e == ".cube") return "lut";
    if (e == ".prefab") return "prefabs";
    return {};
}

// The folder a file goes to when it was let go over `folder` ("" or "sounds/ui"...): that one when the layout allows the file there,
// else its home
inline std::string targetFolder(const std::string& file, const std::string& folder) {
    const std::string home = homeFolder(file), top = folder.substr(0, folder.find('/'));
    if (folder.empty() || home.empty()) return home;
    const std::string e = extensionOf(file);
    const bool png = e == ".png";
    const bool allowed = top == home || (top == "voices" && home == "sounds") || (png && (top == "ui" || top == "effects" || top == "terrain"));
    return allowed ? folder : home;
}

// The path inside the assets folder, "" when the file isn't in it
inline std::string assetPathOf(const std::string& file, const std::string& assetsDir) {
    std::error_code ec;
    const fs::path a = fs::weakly_canonical(mkcontract::pathOf(assetsDir), ec);
    const fs::path f = fs::weakly_canonical(mkcontract::pathOf(file), ec);
    const std::string relative = mkcontract::utf8Of(f.lexically_relative(a));
    if (relative.empty() || relative == "." || relative == ".." || relative.starts_with("../")) return {};
    return relative;
}

// ---------------------------------------------------------------- What a model names

struct Named {
    std::string uri; // decoded
    bool picture = false;
};

// The JSON of a .gltf, .glb or .vrm and where it is in the file's bytes
inline bool modelJson(const std::string& bytes, size_t& begin, size_t& size) {
    if (bytes.size() >= 20 && bytes.compare(0, 4, "glTF") == 0) {
        std::uint32_t length = 0, type = 0;
        std::memcpy(&length, bytes.data() + 12, 4);
        std::memcpy(&type, bytes.data() + 16, 4);
        if (type != 0x4E4F534Au || length > bytes.size() - 20) return false;
        begin = 20, size = length;
        return true;
    }
    begin = 0, size = bytes.size();
    return !bytes.empty();
}

inline std::string percentDecode(const std::string& s) {
    const auto digit = [](char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; };
    std::string out;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '%' && i + 2 < s.size() && digit(s[i + 1]) >= 0 && digit(s[i + 2]) >= 0) {
            out += static_cast<char>(digit(s[i + 1]) * 16 + digit(s[i + 2]));
            i += 2;
        } else {
            out += s[i];
        }
    }
    return out;
}

// Files the model names (buffers first), without data URIs and addresses. skinned: it has a skeleton. false: not readable as glTF
inline bool namedFiles(const std::string& bytes, std::vector<Named>& out, bool& skinned) {
    size_t begin = 0, size = 0;
    mkcontract::Json json;
    if (!modelJson(bytes, begin, size) || !mkcontract::Json::parse(std::string_view(bytes).substr(begin, size), json) ||
        json.type != mkcontract::Json::Type::Object)
        return false;
    skinned = !json["skins"].array.empty();
    for (const bool picture : {false, true})
        for (const mkcontract::Json& entry : json[picture ? "images" : "buffers"].array) {
            const std::string uri = entry["uri"].str();
            if (uri.empty() || uri.starts_with("data:") || uri.find("://") != std::string::npos) continue;
            const std::string decoded = percentDecode(uri);
            if (std::none_of(out.begin(), out.end(), [&](const Named& n) { return n.uri == decoded; })) out.push_back({decoded, picture});
        }
    return true;
}

// The model with other file names in its "uri" values: `names` are (decoded old, new) pairs
inline std::string withUris(const std::string& bytes, const std::vector<std::pair<std::string, std::string>>& names) {
    size_t begin = 0, size = 0;
    if (names.empty() || !modelJson(bytes, begin, size)) return bytes;
    const std::string_view json = std::string_view(bytes).substr(begin, size);
    const auto stringEnd = [&](size_t quote) { // the closing quote
        size_t i = quote + 1;
        while (i < json.size() && json[i] != '"') i += json[i] == '\\' ? 2 : 1;
        return std::min(i, json.size());
    };
    const auto skipSpace = [&](size_t i) {
        while (i < json.size() && std::isspace(static_cast<unsigned char>(json[i]))) ++i;
        return i;
    };
    std::string out;
    size_t copied = 0;
    for (size_t at = json.find('"'); at != std::string_view::npos && at < json.size(); at = json.find('"', at)) {
        const size_t end = stringEnd(at);
        const bool key = json.substr(at, end - at + 1) == "\"uri\"";
        at = end + 1;
        if (!key) continue;
        size_t value = skipSpace(at);
        if (value >= json.size() || json[value] != ':') continue;
        value = skipSpace(value + 1);
        if (value >= json.size() || json[value] != '"') continue;
        const size_t valueEnd = stringEnd(value);
        at = valueEnd + 1;
        mkcontract::Json text;
        if (!mkcontract::Json::parse(json.substr(value, valueEnd - value + 1), text)) continue;
        const std::string old = percentDecode(text.str());
        for (const auto& [from, to] : names) {
            if (from != old) continue;
            std::string encoded; // the loaders decode %xx and read nothing else of JSON's escapes
            for (const char c : to) {
                if (c == '%') encoded += "%25";
                else if (c == '"') encoded += "%22";
                else if (c == '\\') encoded += "%5C";
                else encoded += c;
            }
            out.append(json.substr(copied, value + 1 - copied));
            out += encoded;
            copied = valueEnd;
        }
    }
    if (copied == 0) return bytes;
    out.append(json.substr(copied));
    if (begin == 0) return out;
    while (out.size() % 4) out += ' '; // .glb: the JSON chunk and the whole length change with it
    std::string glb = bytes.substr(0, begin) + out + bytes.substr(begin + size);
    const std::uint32_t total = static_cast<std::uint32_t>(glb.size()), length = static_cast<std::uint32_t>(out.size());
    std::memcpy(glb.data() + 8, &total, 4);
    std::memcpy(glb.data() + 12, &length, 4);
    return glb;
}

// ---------------------------------------------------------------- One file

struct Copy {
    std::string from; // a file outside
    std::string to;   // in assets
    std::string text; // what is written when it differs from `from`
    bool rewritten = false;
};

struct Plan {
    std::string asset;                // the file itself, as it will be named
    std::vector<Copy> copies;         // the file itself first
    std::vector<std::string> missing; // files the model names that aren't there
    std::vector<std::string> refused; // files it names that the engine can't keep as assets
    std::vector<std::string> taken;   // names another file already has
    bool character = false;           // a .vrm, or a model with a skeleton
    bool unreadable = false;          // nothing can be imported
    bool badModel = false;            // a model whose JSON can't be read: the files it names are unknown
};

inline bool sameContent(const std::string& path, const std::string& bytes) {
    std::string there;
    return mkcontract::readFile(path, there) && there == bytes;
}

// folder: where it was let go ("" none). sub: its folders inside a dropped folder ("forest/trees")
// keepBoth: new names ("name_2") instead of the ones that are taken
inline Plan plan(const std::string& file, const std::string& assetsDir, const std::string& folder, const std::string& sub = {}, bool keepBoth = false) {
    Plan p;
    std::string bytes;
    if (homeFolder(file).empty() || !mkcontract::readFile(file, bytes)) {
        p.unreadable = true;
        return p;
    }
    const fs::path source = mkcontract::pathOf(file), assets = mkcontract::pathOf(assetsDir);
    std::string into = targetFolder(file, folder);
    if (!sub.empty()) into += "/" + sub;
    const std::string stem0 = mkcontract::utf8Of(source.stem()), suffix = mkcontract::utf8Of(source.extension());
    const auto exists = [&](const std::string& to) {
        std::error_code ec;
        return fs::exists(assets / mkcontract::pathOf(to), ec);
    };
    const auto texturesOf = [&](const std::string& stem) { // "models/forest" + tree -> "textures/forest/tree"
        const size_t slash = into.find('/');
        return "textures" + (slash == std::string::npos ? std::string() : into.substr(slash)) + "/" + stem;
    };
    std::string stem = stem0;
    if (keepBoth && exists(into + "/" + stem0 + suffix))
        for (int n = 2; n < 1000; ++n) {
            stem = stem0 + "_" + std::to_string(n);
            if (!exists(into + "/" + stem + suffix) && !(isModel(file) && exists(texturesOf(stem)))) break;
        }
    p.asset = into + "/" + stem + suffix;

    std::vector<Copy> others;
    std::vector<std::pair<std::string, std::string>> renamed;
    std::set<std::string> used;
    const auto differs = [&](const std::string& to, const std::string& content) { return exists(to) && !sameContent(mkcontract::utf8Of(assets / mkcontract::pathOf(to)), content); };
    const auto add = [&](std::vector<Copy>& list, Copy copy, const std::string& content) {
        if (differs(copy.to, content)) p.taken.push_back(copy.to);
        used.insert(copy.to);
        const std::string from = copy.from, to = copy.to;
        list.push_back(std::move(copy));
        std::string settings; // "<file>.import" beside it comes along
        if (mkcontract::readFile(from + ".import", settings)) {
            if (differs(to + ".import", settings)) p.taken.push_back(to + ".import");
            list.push_back({from + ".import", to + ".import", {}, false});
        }
    };
    if (isModel(file)) {
        std::vector<Named> named;
        bool skinned = false;
        p.badModel = !namedFiles(bytes, named, skinned);
        p.character = skinned || extensionOf(file) == ".vrm";
        for (const Named& n : named) {
            const fs::path relative = mkcontract::pathOf(n.uri).lexically_normal();
            const fs::path from = relative.is_absolute() ? relative : source.parent_path() / relative;
            const bool outside = relative.is_absolute() || (!relative.empty() && *relative.begin() == "..");
            const std::string kind = extensionOf(n.uri);
            // A model from the net mustn't pull any file of this computer into the project
            if (n.picture ? !isPicture(n.uri) : outside && kind != ".bin") {
                p.refused.push_back(n.uri);
                continue;
            }
            std::string content;
            std::error_code ec;
            if (!fs::is_regular_file(from, ec) || !mkcontract::readFile(mkcontract::utf8Of(from), content)) {
                p.missing.push_back(n.uri);
                continue;
            }
            fs::path keep = outside ? relative.filename() : relative;
            std::string base = into;
            if (n.picture) {
                base = texturesOf(stem);
                if (keep.begin() != keep.end() && *keep.begin() == "textures" && keep.has_parent_path()) keep = keep.lexically_relative("textures");
            } else if (kind != ".bin") {
                keep += ".bin";
            }
            const std::string first = base + "/" + mkcontract::utf8Of(keep);
            std::string to = first;
            for (int i = 2; used.count(to) || (keepBoth && differs(to, content)); ++i) {
                const fs::path k = mkcontract::pathOf(first);
                to = mkcontract::utf8Of(k.parent_path() / k.stem()) + "_" + std::to_string(i) + mkcontract::utf8Of(k.extension());
            }
            renamed.emplace_back(n.uri, mkcontract::utf8Of(mkcontract::pathOf(to).lexically_relative(mkcontract::pathOf(into))));
            add(others, {mkcontract::utf8Of(from), to, {}, false}, content);
        }
    }
    const std::string text = withUris(bytes, renamed);
    add(p.copies, {file, p.asset, text != bytes ? text : std::string(), text != bytes}, text);
    p.copies.insert(p.copies.end(), others.begin(), others.end());
    return p;
}

// Copies. A file that differs is written over only with `replace`. "" or the asset that couldn't be written
inline std::string apply(const Plan& plan, const std::string& assetsDir, bool replace) {
    if (plan.unreadable) return plan.asset;
    const fs::path assets = mkcontract::pathOf(assetsDir);
    const auto content = [](const Copy& c, std::string& out) {
        if (c.rewritten) return out = c.text, true;
        return mkcontract::readFile(c.from, out);
    };
    std::vector<std::pair<const Copy*, std::string>> todo;
    for (const Copy& c : plan.copies) { // all checked before the first is written
        std::string bytes;
        if (!content(c, bytes)) return c.to;
        const fs::path to = assets / mkcontract::pathOf(c.to);
        std::error_code ec;
        if (fs::exists(to, ec)) {
            if (sameContent(mkcontract::utf8Of(to), bytes)) continue;
            if (!replace) return c.to;
        }
        todo.emplace_back(&c, std::move(bytes));
    }
    for (const auto& [c, bytes] : todo) {
        const fs::path to = assets / mkcontract::pathOf(c->to);
        fs::path part = to;
        part += ".part";
        std::error_code ec;
        const bool written = mkcontract::writeFile(mkcontract::utf8Of(part), bytes);
        if (written) fs::rename(part, to, ec);
        if (!written || ec) {
            fs::remove(part, ec);
            return c->to;
        }
    }
    return {};
}

// ---------------------------------------------------------------- One drop

struct Item {
    std::string source;
    std::string sub; // its folders inside a dropped folder, "" for a file dropped by itself
};

struct Batch {
    std::vector<Item> items;              // models first: what goes along with them isn't imported a second time
    std::vector<std::string> unsupported; // names of files the editor doesn't import
    std::vector<std::string> unreadable;  // not there, or folders that can't be listed
    std::vector<std::string> inProject;   // already assets of this project (relative to assets)
    bool tooMany = false;                 // more than kMaxFiles: nothing is imported
};

// What was dropped, folders opened up (hidden files and links to folders are left alone)
inline Batch gather(const std::vector<std::string>& dropped, const std::string& assetsDir) {
    Batch b;
    std::vector<Item> files;
    size_t seen = 0;
    const auto add = [&](const std::string& file, const std::string& sub) {
        if (const std::string in = assetPathOf(file, assetsDir); !in.empty()) b.inProject.push_back(in);
        else files.push_back({file, sub});
    };
    for (const std::string& path : dropped) {
        std::error_code ec;
        const fs::path p = mkcontract::pathOf(path);
        if (fs::is_directory(p, ec)) {
            if (const std::string in = assetPathOf(path, assetsDir); !in.empty()) {
                b.inProject.push_back(in);
                continue;
            }
            const fs::path folder = p.has_filename() ? p : p.parent_path();
            fs::recursive_directory_iterator it(folder, fs::directory_options::skip_permission_denied, ec), end;
            if (ec) b.unreadable.push_back(nameOf(path));
            for (; !ec && it != end; it.increment(ec)) {
                const std::string name = mkcontract::utf8Of(it->path().filename());
                const bool directory = it->is_directory(ec);
                if (name.empty() || name[0] == '.') {
                    if (directory) it.disable_recursion_pending();
                    continue;
                }
                if (directory) {
                    if (it->is_symlink(ec)) it.disable_recursion_pending();
                    continue;
                }
                if (++seen > kMaxFiles) break;
                std::string sub = mkcontract::utf8Of(it->path().parent_path().lexically_relative(folder.parent_path()));
                add(mkcontract::utf8Of(it->path()), sub);
            }
        } else if (fs::is_regular_file(p, ec)) {
            ++seen;
            add(path, {});
        } else {
            b.unreadable.push_back(nameOf(path));
        }
        if (seen > kMaxFiles) {
            b.tooMany = true;
            return b;
        }
    }
    std::sort(files.begin(), files.end(), [](const Item& a, const Item& c) { return a.source < c.source; });
    std::set<std::string> companions;
    for (const Item& f : files) {
        std::string bytes;
        std::vector<Named> named;
        bool skinned = false;
        if (!isModel(f.source) || !mkcontract::readFile(f.source, bytes) || !namedFiles(bytes, named, skinned)) continue;
        for (const Named& n : named)
            companions.insert(mkcontract::utf8Of((mkcontract::pathOf(f.source).parent_path() / mkcontract::pathOf(n.uri)).lexically_normal()));
    }
    for (const Item& f : files) {
        const fs::path p = mkcontract::pathOf(f.source).lexically_normal();
        if (companions.count(mkcontract::utf8Of(p))) continue;
        if (extensionOf(f.source) == ".import") { // goes with the file beside it
            const std::string of = f.source.substr(0, f.source.size() - 7);
            if (std::any_of(files.begin(), files.end(), [&](const Item& o) { return o.source == of; })) continue;
        }
        if (homeFolder(f.source).empty()) b.unsupported.push_back(nameOf(f.source));
        else b.items.push_back(f);
    }
    std::stable_partition(b.items.begin(), b.items.end(), [](const Item& i) { return isModel(i.source); });
    return b;
}

// One argument of a command line for ChildProcess (/bin/sh, cmd.exe). false: it can't be passed safely
inline bool quoteArgument(const std::string& argument, bool windows, std::string& out) {
    if (windows) {
        if (argument.find_first_of("\"%\r\n") != std::string::npos) return false;
        out = "\"" + argument + (argument.ends_with('\\') ? "\\\"" : "\"");
        return true;
    }
    out = "'";
    for (const char c : argument) out += c == '\'' ? std::string("'\\''") : std::string(1, c);
    out += "'";
    return true;
}

} // namespace mealkit::editor::assetimport
