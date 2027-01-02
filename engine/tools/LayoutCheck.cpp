// LayoutCheck: project folder layout check (docs/CODING_MODEL.md "Project folder layout", "Placing external libraries").
// The rules live only here. Export (mealkit_add_game's <name>_export), the editor (when opening a project), check.ps1 and CI run it;
// tools/check_layout.ps1 forwards to this exe so the documented command keeps working.
//
//   mealkit_layoutcheck [--engine <engine folder>] [--project <folder>]    default project: <engine>/samples/sandbox
//
// Output: "error: <path>: <message>" / "warning: <path>: <message>" lines, then "OK layout ..." or "FAIL layout ...".
// Exit code 1 on errors, 2 on bad arguments.
// - Directly under assets/: only kind folders, designated single files, and assets/<name>/ of an installed source module (files of a kind only
//   that module knows, docs/MODULES.md "Files of a module's own kind")
// - Inside kind folders: only that kind's extensions (subfolders are free)
// - External tool sources (.blend, .psd ...) don't go in assets/ → art/
// - modules/<name>/: module.txt (name = folder name), module assets in modules/<name>/assets/<kind>/ (same rules as above, docs/MODULES.md)
// - third_party/<lib>/: LICENSE and mealkit.txt (name/version/license/source), permissive licenses, no libraries the engine already has
// - Asset references in text files match the file name's case (Linux/macOS file systems are case-sensitive)
// - Warns if designated folders are missing (tools\upgrade_project.ps1 creates them)
// Names starting with '.' count as hidden where the old script skipped hidden items. Builds without the engine library.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace fs = std::filesystem;

namespace {

// ---------------------------------------------------------------- Rules (CODING_MODEL "Project folder layout")
struct Kind {
    const char* name;
    std::vector<std::string> exts;
};
const std::vector<Kind> kKinds = {
    {"scenes", {".scene"}},
    {"prefabs", {".prefab"}},
    {"models", {".glb", ".gltf", ".vrm", ".bin"}},
    {"materials", {".material"}}, // material instances (asset/MaterialInstance.h): a glTF material with factors of its own
    {"textures", {".png", ".jpg", ".jpeg", ".hdr", ".dds", ".ktx2"}},
    {"sounds", {".wav", ".ogg"}},
    {"voices", {".wav", ".ogg", ".txt"}}, // <language>/...; placeholders.txt is MkAudio's list
    {"effects", {".efkefc", ".efk", ".fx", ".png"}},
    {"ui", {".ui", ".png"}},
    {"fonts", {".ttf", ".otf", ".txt"}},
    {"hrtf", {".sofa", ".txt"}},
    {"tables", {".table"}},
    {"animation", {".anim"}},
    {"cutscenes", {".cutscene"}},
    {"dialogue", {".dialogue"}},
    {"strings", {".txt"}},
    {"lut", {".cube"}},
    {"probes", {".mkprobe"}},
    {"shaders", {".hlsl", ".matgraph"}}, // project surface shaders (<name>.surface.hlsl) and their material graphs (MkRender)
    {"terrain", {".png", ".scatter"}},
    {"navmesh", {".navmesh"}}, // written by [Scene] > Bake Navigation Mesh, which makes the folder
    {"rules", {".luau"}}, // game rules in Luau (module rules, docs/RULES.md)
};
const std::vector<std::string> kSingleFiles = {"game.tuning", "view.tuning", "input.bindings", "game.feedback", "game.compose", "sounds.events"};
const std::vector<std::string> kSourceFormats = {".blend", ".blend1", ".psd", ".psb", ".kra", ".xcf", ".penpot", ".fig", ".spp",
                                                 ".sbs", ".sbsar", ".max", ".ma", ".mb", ".fbx", ".obj", ".aup3", ".rpp",
                                                 ".flp", ".als", ".efkproj", ".drp", ".zip", ".7z"};
const std::vector<std::string> kAlwaysOk = {".gitkeep", ".autosave"};
const std::vector<std::string> kLicenses = {"MIT", "MIT-0", "BSD-2-Clause", "BSD-3-Clause", "Zlib", "Unlicense",
                                            "PublicDomain", "CC0-1.0", "OFL-1.1", "BSL-1.0", "ISC"};
const std::vector<std::string> kSdkFolders = {"steamworks", "eos"};
const std::vector<std::string> kTopFolders = {"source", "assets", "art", "modules", "third_party"};
const std::vector<std::string> kModuleTop = {"module.txt", "module.files", "sim", "view", "app", "editor", "assets", "art", "docs",
                                             "tests", ".github", ".gitignore", ".gitattributes", "license", "license.md",
                                             "license.txt", "readme.md"};
const std::vector<std::string> kTextExts = {".scene", ".prefab", ".ui", ".table", ".tuning", ".bindings", ".events",
                                            ".feedback", ".anim", ".cutscene", ".dialogue", ".compose", ".material", ".cpp", ".h", ".hpp"};
const std::vector<std::string> kVendorHeaderExts = {".h", ".hpp", ".cpp", ".c", ".inl"}; // tools/vendor_header.ps1

// ---------------------------------------------------------------- Strings
char lowerChar(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; }

std::string lower(std::string s) {
    for (char& c : s) c = lowerChar(c);
    return s;
}

bool iequals(const std::string& a, const std::string& b) { return lower(a) == lower(b); }

bool contains(const std::vector<std::string>& list, const std::string& s) {
    for (const std::string& item : list)
        if (item == s) return true;
    return false;
}

bool icontains(const std::vector<std::string>& list, const std::string& s) {
    const std::string l = lower(s);
    for (const std::string& item : list)
        if (lower(item) == l) return true;
    return false;
}

std::string join(const std::vector<std::string>& list, const char* sep, size_t count = SIZE_MAX) {
    std::string out;
    for (size_t i = 0; i < list.size() && i < count; ++i) {
        if (i) out += sep;
        out += list[i];
    }
    return out;
}

bool isSpace(char c) { return c == ' ' || c == '\t' || c == '\v' || c == '\f' || c == '\r' || c == '\n'; }

std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && isSpace(s[a])) ++a;
    while (b > a && isSpace(s[b - 1])) --b;
    return s.substr(a, b - a);
}

std::string str(const fs::path& p) {
    const std::u8string s = p.u8string();
    return std::string(s.begin(), s.end());
}

fs::path pathOf(const std::string& s) { return fs::path(std::u8string(s.begin(), s.end())); }

std::string fileName(const fs::path& p) { return str(p.filename()); }

// Like .NET FileInfo.Extension: from the last '.', so the whole name for ".gitkeep" and "." for "a."
std::string extension(const std::string& name) {
    const size_t dot = name.rfind('.');
    return dot == std::string::npos ? std::string() : name.substr(dot);
}

bool readText(const fs::path& path, std::string& out) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    out.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    if (out.size() >= 3 && static_cast<unsigned char>(out[0]) == 0xEF && static_cast<unsigned char>(out[1]) == 0xBB &&
        static_cast<unsigned char>(out[2]) == 0xBF)
        out.erase(0, 3);
    return true;
}

std::vector<std::string> lines(const std::string& text) {
    std::vector<std::string> out;
    size_t start = 0;
    for (size_t i = 0; i < text.size(); ++i) {
        if (text[i] != '\n' && text[i] != '\r') continue;
        out.push_back(text.substr(start, i - start));
        if (text[i] == '\r' && i + 1 < text.size() && text[i + 1] == '\n') ++i;
        start = i + 1;
    }
    if (start < text.size()) out.push_back(text.substr(start));
    return out;
}

// "<key><space>..." with the key compared without case (the old script's -match); returns the rest after the spaces
bool keyLine(const std::string& line, const char* key, std::string& rest) {
    size_t i = 0;
    while (i < line.size() && isSpace(line[i])) ++i;
    const size_t n = std::strlen(key);
    if (line.size() - i < n || !iequals(line.substr(i, n), key)) return false;
    i += n;
    if (i >= line.size() || !isSpace(line[i])) return false;
    while (i < line.size() && isSpace(line[i])) ++i;
    rest = line.substr(i);
    return true;
}

// ---------------------------------------------------------------- SHA-256 (module.files hashes, tools/project_common.ps1 Get-TextHash)
std::string sha256Hex(const std::string& data) {
    static const uint32_t k[64] = {
        0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01,
        0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc,
        0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147,
        0x06ca6351, 0x14292967, 0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
        0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070, 0x19a4c116, 0x1e376c08,
        0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208,
        0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
    uint32_t h[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    std::string msg = data;
    const uint64_t bits = static_cast<uint64_t>(data.size()) * 8;
    msg.push_back(static_cast<char>(0x80));
    while (msg.size() % 64 != 56) msg.push_back('\0');
    for (int i = 7; i >= 0; --i) msg.push_back(static_cast<char>((bits >> (i * 8)) & 0xFF));
    auto rotr = [](uint32_t x, int n) { return (x >> n) | (x << (32 - n)); };
    for (size_t chunk = 0; chunk < msg.size(); chunk += 64) {
        uint32_t w[64];
        for (int i = 0; i < 16; ++i) {
            const unsigned char* p = reinterpret_cast<const unsigned char*>(msg.data() + chunk + i * 4);
            w[i] = (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | uint32_t(p[3]);
        }
        for (int i = 16; i < 64; ++i) {
            const uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
            const uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
        for (int i = 0; i < 64; ++i) {
            const uint32_t t1 = hh + (rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25)) + ((e & f) ^ (~e & g)) + k[i] + w[i];
            const uint32_t t2 = (rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
            hh = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
    }
    char out[65];
    for (int i = 0; i < 8; ++i) std::snprintf(out + i * 8, 9, "%08x", h[i]);
    return std::string(out, 64);
}

// The text without a "// Vendored copy of module-..." first line (tools/vendor_header.ps1 Remove-VendorHeaderText)
std::string removeVendorHeader(const std::string& text) {
    static const char kHeader[] = "// Vendored copy of module-";
    if (text.compare(0, sizeof(kHeader) - 1, kHeader) != 0) return text;
    const size_t end = text.find_first_of("\r\n");
    if (end == std::string::npos) return text;
    if (text[end] == '\n') return text.substr(end + 1);
    if (end + 1 < text.size() && text[end + 1] == '\n') return text.substr(end + 2);
    return text; // a lone \r doesn't end the header line
}

std::string textHash(std::string text) {
    std::string out;
    out.reserve(text.size());
    for (size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '\r' && i + 1 < text.size() && text[i + 1] == '\n') continue;
        out.push_back(text[i]);
    }
    return sha256Hex(out);
}

// ---------------------------------------------------------------- Folders
struct Entry {
    fs::path path;
    std::string name;
    bool directory = false;
    bool symlink = false;
};

bool hidden(const std::string& name) { return !name.empty() && name[0] == '.'; }

// One folder's items: folders first, then files, each by name ignoring case (the order the old script printed)
std::vector<Entry> list(const fs::path& dir, bool withHidden) {
    std::vector<Entry> out;
    std::error_code ec;
    for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
        Entry e;
        e.path = it->path();
        e.name = fileName(e.path);
        if (!withHidden && hidden(e.name)) continue;
        std::error_code ec2;
        e.directory = it->is_directory(ec2);
        e.symlink = it->is_symlink(ec2);
        out.push_back(std::move(e));
    }
    std::sort(out.begin(), out.end(), [](const Entry& a, const Entry& b) {
        if (a.directory != b.directory) return a.directory;
        const std::string la = lower(a.name), lb = lower(b.name);
        return la != lb ? la < lb : a.name < b.name;
    });
    return out;
}

// Every file below a folder: a folder's files, then its subfolders in name order (symbolic links to folders aren't followed)
void filesBelow(const fs::path& dir, bool withHidden, std::vector<fs::path>& out) {
    std::vector<Entry> items = list(dir, withHidden);
    std::sort(items.begin(), items.end(), [](const Entry& a, const Entry& b) { return a.name < b.name; });
    for (const Entry& e : items)
        if (!e.directory) out.push_back(e.path);
    for (const Entry& e : items)
        if (e.directory && !e.symlink) filesBelow(e.path, withHidden, out);
}

std::vector<fs::path> filesBelow(const fs::path& dir, bool withHidden) {
    std::vector<fs::path> out;
    filesBelow(dir, withHidden, out);
    return out;
}

bool pathExists(const fs::path& p) {
    std::error_code ec;
    return fs::exists(p, ec);
}

bool isDir(const fs::path& p) {
    std::error_code ec;
    return fs::is_directory(p, ec);
}

// ---------------------------------------------------------------- Check
class Check {
public:
    Check(std::string engine, std::string project) : m_engine(std::move(engine)), m_project(std::move(project)) {}

    int run();

private:
    std::string rel(const fs::path& p) const {
        std::string s = str(p);
        s = s.size() > m_project.size() ? s.substr(m_project.size() + 1) : std::string();
        for (char& c : s)
            if (c == '\\') c = '/';
        return s;
    }
    void err(const fs::path& p, const std::string& msg) { m_errors.push_back("error: " + rel(p) + ": " + msg); }
    void warn(const fs::path& p, const std::string& msg) { m_warnings.push_back("warning: " + rel(p) + ": " + msg); }
    fs::path at(const std::string& sub) const { return pathOf(m_project) / pathOf(sub); }

    const Kind* kind(const std::string& name) const {
        const std::string l = lower(name);
        for (const Kind& k : kKinds)
            if (l == k.name) return &k;
        return nullptr;
    }
    // assets/<module>/: the module's own files, which the engine knows nothing about
    bool moduleFolder(const std::string& name) const { return pathExists(at("modules/" + name + "/module.txt")); }
    std::string kindNames() const {
        std::vector<std::string> names;
        for (const Kind& k : kKinds) names.push_back(k.name);
        return join(names, ", ");
    }

    void designatedFolders();
    void assets(const fs::path& dir);
    void modules();
    void thirdParty(const fs::path& root, bool game);
    void assetCase();

    std::string m_engine, m_project;
    bool m_isEngine = false;
    std::vector<std::string> m_errors, m_warnings;
};

void Check::designatedFolders() {
    const std::vector<std::string> wanted = m_isEngine ? std::vector<std::string>{"assets"} : kTopFolders;
    for (const std::string& f : wanted)
        if (!pathExists(at(f))) m_warnings.push_back("warning: " + f + "/: missing folder (tools/upgrade_project.ps1 creates it)");
}

// assets/ of the project and of each source module
void Check::assets(const fs::path& dir) {
    if (!pathExists(dir)) return;
    const std::string label = rel(dir) + "/";
    size_t depth = 0; // which path segment the kind folder is
    for (char c : label) depth += c == '/' ? 1u : 0u;
    for (const Entry& item : list(dir, true)) {
        if (item.directory) {
            if (!kind(item.name) && !moduleFolder(item.name)) err(item.path, "unknown folder in " + label + " (kind folders: " + kindNames() + ")");
        } else if (!contains(kAlwaysOk, lower(extension(item.name))) && !contains(kSingleFiles, lower(item.name))) {
            err(item.path, "files directly in " + label + " are only " + join(kSingleFiles, ", ") + ". Move it into a kind folder");
        }
    }
    for (const fs::path& file : filesBelow(dir, true)) {
        const std::string name = fileName(file), ext = lower(extension(name));
        if (contains(kAlwaysOk, ext) || iequals(name, ".gitkeep")) continue;
        if (ext == ".fbx") {
            err(file, "FBX is not read by the engine. Convert it: tools\\fbx_to_glb.ps1 -Path <file>.fbx -Out <project>\\assets\\models "
                      "(Blender, no window), and keep the .fbx in art/ (" + label + " ships with the game)");
            continue;
        }
        if (contains(kSourceFormats, ext)) {
            err(file, "source files of external tools go in art/ (" + label + " ships with the game)");
            continue;
        }
        std::vector<std::string> parts;
        const std::string r = rel(file);
        for (size_t start = 0;;) {
            const size_t slash = r.find('/', start);
            parts.push_back(r.substr(start, slash == std::string::npos ? std::string::npos : slash - start));
            if (slash == std::string::npos) break;
            start = slash + 1;
        }
        if (parts.size() < depth + 2) continue; // files directly under assets were checked above
        if (ext == ".import") { // import settings beside a model or a picture (asset/CollisionImport.h)
            fs::path of = file;
            of.replace_extension();
            if (!pathExists(of)) warn(file, "import settings of a file that isn't there");
            continue;
        }
        const std::string kindName = lower(parts[depth]);
        const Kind* k = kind(kindName);
        if (k && !contains(k->exts, ext))
            err(file, "'" + ext + "' does not belong in " + label + kindName + "/ (expected " + join(k->exts, " ") + ")");
    }
}

// modules/ (docs/MODULES.md): module.txt (name = folder name), only designated items at the module top level,
// assets in the module's assets/<kind>/ (same rules as above); engine modules (type engine) have their own layout
void Check::modules() {
    const fs::path dir = at("modules");
    if (!pathExists(dir)) return;
    for (const Entry& m : list(dir, true)) {
        if (!m.directory) continue;
        const fs::path meta = m.path / "module.txt";
        std::string text;
        const bool hasMeta = pathExists(meta) && readText(meta, text);
        bool engineModule = false;
        std::string name;
        for (const std::string& line : lines(text)) {
            std::string rest;
            if (keyLine(line, "type", rest) && iequals(trim(rest), "engine")) engineModule = true;
            if (keyLine(line, "name", rest)) {
                size_t end = 0;
                while (end < rest.size() && !isSpace(rest[end])) ++end;
                if (end) name = rest.substr(0, end);
            }
        }
        if (engineModule) continue;
        if (!hasMeta) {
            err(m.path, "module.txt is missing (name, version, engine, requires)");
            continue;
        }
        if (name != m.name) err(meta, "'name " + name + "' must match the folder name '" + m.name + "'");
        for (const Entry& item : list(m.path, true)) {
            if (!contains(kModuleTop, lower(item.name)) && lower(extension(item.name)) != ".new")
                warn(item.path, "unknown item in a module folder (expected " + join(kModuleTop, ", ", 9) + ")");
        }
        assets(m.path / "assets");
        // Vendored copy edited here: the module's repo is where it should change (tools\module.ps1 update keeps a changed file and writes <file>.new)
        std::string record;
        if (!readText(m.path / "module.files", record)) continue;
        for (const std::string& line : lines(record)) {
            if (line.size() < 66) continue;
            bool hex = true;
            for (size_t i = 0; i < 64 && hex; ++i) {
                const char c = lowerChar(line[i]);
                hex = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
            }
            if (!hex || !isSpace(line[64])) continue;
            size_t start = 64;
            while (start < line.size() && isSpace(line[start])) ++start;
            if (start >= line.size()) continue;
            const fs::path copy = m.path / pathOf(line.substr(start));
            if (!contains(kVendorHeaderExts, lower(extension(fileName(copy))))) continue;
            std::string body;
            if (!pathExists(copy) || !readText(copy, body)) continue;
            if (textHash(removeVendorHeader(body)) != lower(line.substr(0, 64)))
                warn(copy, "vendored copy of module-" + m.name +
                               " differs from module.files: change it in that repo, or keep it as a local change on purpose");
        }
    }
}

void Check::thirdParty(const fs::path& root, bool game) {
    if (!pathExists(root)) return;
    std::vector<std::string> engineLibs;
    for (const Entry& e : list(pathOf(m_engine) / "third_party", false))
        if (e.directory) engineLibs.push_back(lower(e.name));
    for (const Entry& d : list(root, false)) {
        if (!d.directory) continue;
        if (icontains(kSdkFolders, d.name)) continue; // SDKs that stay out of the repository
        if (game && contains(engineLibs, lower(d.name))) {
            err(d.path, "the engine already has this library (third_party/" + d.name + " in the engine) - do not add it again");
            continue;
        }
        const fs::path metaFile = d.path / "mealkit.txt";
        std::string text;
        if (!pathExists(metaFile) || !readText(metaFile, text)) {
            err(d.path, "mealkit.txt is missing (name, version, license, licenseFile, source, usedIn, kept)");
            continue;
        }
        std::map<std::string, std::string> meta; // keys without case
        for (const std::string& line : lines(text)) {
            const std::string t = trim(line);
            if (t.empty() || t[0] == '#') continue;
            size_t i = 0;
            while (i < line.size() && isSpace(line[i])) ++i;
            const size_t keyStart = i;
            if (i >= line.size() || !((line[i] >= 'A' && line[i] <= 'Z') || (line[i] >= 'a' && line[i] <= 'z'))) continue;
            while (i < line.size() && ((line[i] >= 'A' && line[i] <= 'Z') || (line[i] >= 'a' && line[i] <= 'z') || (line[i] >= '0' && line[i] <= '9'))) ++i;
            if (i >= line.size() || !isSpace(line[i])) continue;
            meta[lower(line.substr(keyStart, i - keyStart))] = trim(line.substr(i));
        }
        for (const char* key : {"version", "license", "source"}) {
            const auto it = meta.find(key);
            if (it == meta.end() || it->second.empty()) err(metaFile, std::string("missing '") + key + "'");
        }
        const auto lf = meta.find("licensefile");
        const std::string licenseFile = lf != meta.end() ? lf->second : "LICENSE";
        if (!pathExists(d.path / pathOf(licenseFile))) err(d.path, "license file '" + licenseFile + "' is missing");
        const auto lic = meta.find("license");
        if (lic != meta.end() && !icontains(kLicenses, lic->second))
            err(metaFile, "license '" + lic->second + "' is not on the allowed list (" + join(kLicenses, ", ") + ")");
    }
}

// Asset references must match the file name's case exactly: Windows finds "Models/Crate.glb" anyway, Linux/macOS (case-sensitive) don't.
// Asset paths as the engine resolves them (platform/Paths.h assetFilePath): relative to assets/, "modules/<name>/<kind>/..." → modules/<name>/assets/<kind>/...
void Check::assetCase() {
    std::map<std::string, std::string> assetFiles; // lower-case asset path → actual
    auto add = [&](const fs::path& root, const std::string& prefix) {
        if (!pathExists(root)) return;
        const size_t len = str(root).size();
        for (const fs::path& f : filesBelow(root, false)) {
            std::string r = prefix + str(f).substr(len + 1);
            for (char& c : r)
                if (c == '\\') c = '/';
            assetFiles[lower(r)] = r;
        }
    };
    add(at("assets"), "");
    if (pathExists(at("modules")))
        for (const Entry& m : list(at("modules"), false))
            if (m.directory) add(m.path / "assets", "modules/" + m.name + "/");

    // References: [A-Za-z0-9_./-]+ "." <asset extension>, not followed by [A-Za-z0-9_] (extensions in sorted order, the first that fits wins)
    std::set<std::string> extSet;
    for (const Kind& k : kKinds)
        for (const std::string& e : k.exts) extSet.insert(e.substr(1));
    const std::vector<std::string> exts(extSet.begin(), extSet.end());
    auto pathChar = [](char c) {
        return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '.' || c == '/' || c == '-';
    };
    auto wordChar = [](char c) { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_'; };

    for (const char* rootName : {"assets", "source", "sim", "view", "app", "modules"}) {
        const fs::path root = at(rootName);
        if (!isDir(root)) continue;
        for (const fs::path& f : filesBelow(root, false)) {
            if (!contains(kTextExts, lower(extension(fileName(f))))) continue;
            std::string text;
            if (!readText(f, text)) continue;
            std::set<std::string> reported; // without case, like the old script's table
            for (size_t i = 0; i < text.size();) {
                if (!pathChar(text[i])) { ++i; continue; }
                size_t runEnd = i;
                while (runEnd < text.size() && pathChar(text[runEnd])) ++runEnd;
                // The longest reference in the run: the last '.' that an extension follows
                std::string ref;
                for (size_t dot = runEnd; dot-- > i + 1 && ref.empty();) {
                    if (text[dot] != '.') continue;
                    for (const std::string& e : exts) {
                        const size_t endAt = dot + 1 + e.size();
                        if (endAt > text.size() || text.compare(dot + 1, e.size(), e) != 0) continue;
                        if (endAt < text.size() && wordChar(text[endAt])) continue;
                        ref = text.substr(i, endAt - i);
                        break;
                    }
                }
                i = runEnd;
                if (ref.empty()) continue;
                if (ref.compare(0, 7, "assets/") == 0) ref = ref.substr(7);
                const auto it = assetFiles.find(lower(ref));
                if (it != assetFiles.end() && it->second != ref && reported.insert(lower(ref)).second)
                    err(f, "'" + ref + "' differs in case from the file '" + it->second +
                               "' (case-sensitive file systems on Linux/macOS won't find it)");
            }
        }
    }
}

int Check::run() {
    m_isEngine = iequals(str(pathOf(m_project).parent_path()), str(pathOf(m_engine) / "samples"));
    designatedFolders();
    assets(at("assets"));
    modules();
    thirdParty(at("third_party"), !m_isEngine);
    assetCase();
    for (const std::string& w : m_warnings) std::printf("%s\n", w.c_str());
    for (const std::string& e : m_errors) std::printf("%s\n", e.c_str());
    if (!m_errors.empty()) {
        std::printf("FAIL layout: %zu error(s), %zu warning(s) in %s (rules: docs/CODING_MODEL.md, project folder layout)\n",
                    m_errors.size(), m_warnings.size(), m_project.c_str());
        return 1;
    }
    std::printf("OK layout: %s (%zu warning(s))\n", m_project.c_str(), m_warnings.size());
    return 0;
}

// An absolute, normalized folder path without a trailing separator
std::string folder(const std::string& s) {
    std::error_code ec;
    std::string out = str(fs::absolute(pathOf(s), ec).lexically_normal());
    while (out.size() > 1 && (out.back() == '/' || out.back() == '\\') && !(out.size() == 3 && out[1] == ':')) out.pop_back();
    return out;
}

// The engine folder above the exe (build/<os>/<config>/tools/), found by its tools/check_layout.ps1 and third_party/
std::string findEngine(const char* argv0) {
    std::error_code ec;
    fs::path dir = fs::absolute(pathOf(argv0), ec).parent_path();
    for (int i = 0; i < 8 && !dir.empty(); ++i) {
        if (pathExists(dir / "tools" / "check_layout.ps1") && isDir(dir / "third_party")) return str(dir);
        if (dir == dir.parent_path()) break;
        dir = dir.parent_path();
    }
    return "";
}

} // namespace

int main(int argc, char** argv) {
    std::string engine, project;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--engine") == 0 && i + 1 < argc) engine = argv[++i];
        else if (std::strcmp(argv[i], "--project") == 0 && i + 1 < argc) project = argv[++i];
        else {
            std::fprintf(stderr, "usage: mealkit_layoutcheck [--engine <engine folder>] [--project <folder>]\n");
            return 2;
        }
    }
    if (engine.empty()) engine = findEngine(argv[0]);
    if (engine.empty() || !isDir(pathOf(engine))) {
        std::printf("FAIL layout: engine folder not found (pass --engine <folder>)\n");
        return 2;
    }
    engine = folder(engine);
    if (project.empty()) project = str(pathOf(engine) / "samples" / "sandbox");
    if (!isDir(pathOf(project))) {
        std::printf("FAIL layout: project folder not found: %s\n", project.c_str());
        return 2;
    }
    return Check(engine, folder(project)).run();
}
