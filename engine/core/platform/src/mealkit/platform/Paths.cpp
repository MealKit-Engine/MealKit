// Parts of files/folders that std::filesystem can do (common to all platforms). OS calls are in win32/Paths.cpp and posix/Paths.cpp.
#include "mealkit/platform/Paths.h"

#include "mealkit/platform/Pack.h"

#include <algorithm>
#include <filesystem>
#include <string_view>
#include <system_error>

namespace mealkit {
namespace fs = std::filesystem;

namespace {
std::string toUtf8(const fs::path& p) {
    const std::u8string s = p.u8string();
    return std::string(s.begin(), s.end());
}
fs::path fromUtf8(const std::string& s) { return fs::path(std::u8string(s.begin(), s.end())); }

std::string& projectRootStorage() {
    static std::string root;
    return root;
}
} // namespace

void setProjectRoot(const std::string& directory) { projectRootStorage() = directory; }
const std::string& projectRoot() { return projectRootStorage(); }

namespace {
std::vector<std::string>& overlayStorage() {
    static std::vector<std::string> folders;
    return folders;
}
} // namespace

void setAssetOverlays(std::vector<std::string> folders) { overlayStorage() = std::move(folders); }
const std::vector<std::string>& assetOverlays() { return overlayStorage(); }

std::string findAsset(const std::string& relative) {
    std::error_code ec;
    const fs::path rel = fromUtf8(relative);
    if (packsMounted()) { // only what's in a pack (platform/Pack.h): missing files show up the same in every build
        const std::string candidate = packRoot() + "/" + relative;
        return pack::isFile(candidate) || pack::isDirectory(candidate) ? candidate : std::string();
    }
    if (!projectRoot().empty()) {
        // Joined with a slash as for packs: fs::path would put a backslash there on Windows, and callers compare and search these paths
        const std::string& root = projectRoot();
        const std::string candidate = root + (root.ends_with('/') || root.ends_with('\\') ? "" : "/") + relative;
        return fs::exists(fromUtf8(candidate), ec) ? candidate : std::string();
    }
    fs::path dir = fromUtf8(executableDirectory());
    for (int depth = 0; depth < 6 && !dir.empty(); ++depth) {
        const fs::path candidate = dir / rel;
        if (fs::exists(candidate, ec)) return toUtf8(candidate);
        const fs::path parent = dir.parent_path();
        if (parent == dir) break;
        dir = parent;
    }
    const fs::path cwd = fs::current_path(ec) / rel;
    if (!ec && fs::exists(cwd, ec)) return toUtf8(cwd);
    return {};
}

namespace {
void addAssetFiles(const std::string& dir, const std::string& assetPrefix, const char* extension, std::vector<AssetFile>& out) {
    for (const std::string& f : listFiles(dir, extension)) out.push_back({assetPrefix + f, dir + "/" + f});
    for (const std::string& d : listDirectories(dir)) addAssetFiles(dir + "/" + d, assetPrefix + d + "/", extension, out);
}
} // namespace

std::vector<AssetFile> listAssetFiles(const std::string& kind, const char* extension) {
    std::vector<AssetFile> out;
    const std::string project = findAsset("assets/" + kind);
    if (!project.empty()) addAssetFiles(project, kind + "/", extension, out);
    const std::string modules = findAsset("modules");
    if (!modules.empty())
        for (const std::string& m : listDirectories(modules)) {
            const std::string dir = modules + "/" + m + "/assets/" + kind;
            if (directoryExists(dir)) addAssetFiles(dir, "modules/" + m + "/" + kind + "/", extension, out);
        }
    return out;
}

std::string fileStem(const std::string& path) {
    const size_t slash = path.find_last_of("/\\");
    std::string name = slash == std::string::npos ? path : path.substr(slash + 1);
    const size_t dot = name.rfind('.');
    if (dot != std::string::npos && dot > 0) name.resize(dot);
    return name;
}

std::string assetFilePath(const std::string& assetPath) {
    constexpr std::string_view kModules = "modules/";
    if (assetPath.compare(0, kModules.size(), kModules) == 0) {
        const size_t slash = assetPath.find('/', kModules.size());
        if (slash != std::string::npos && slash > kModules.size())
            return assetPath.substr(0, slash) + "/assets" + assetPath.substr(slash);
    }
    return "assets/" + assetPath;
}

std::string findAssetFile(const std::string& assetPath) {
    if (assetPath.starts_with("textures/") && assetPath.find("..") == std::string::npos) {
        const std::vector<std::string>& overlays = assetOverlays();
        for (auto folder = overlays.rbegin(); folder != overlays.rend(); ++folder) {
            const std::string file = *folder + "/" + assetPath;
            if (fileExists(file)) return file;
        }
    }
    return findAsset(assetFilePath(assetPath));
}

std::string replacedAssetFile(const std::string& assetPath) {
    const std::vector<std::string>& overlays = assetOverlays();
    if (overlays.empty() || !assetPath.starts_with("textures/")) return {};
    const std::string shown = findAssetFile(assetPath);
    std::string first = findAsset(assetFilePath(assetPath));
    for (size_t i = 0; first.empty() && i < overlays.size(); ++i)
        if (const std::string file = overlays[i] + "/" + assetPath; fileExists(file)) first = file;
    return first == shown ? std::string() : first;
}

bool fileExists(const std::string& path) {
    if (pack::isFile(path)) return true;
    std::error_code ec;
    return fs::is_regular_file(fromUtf8(path), ec);
}

bool directoryExists(const std::string& path) {
    if (pack::isDirectory(path)) return true;
    std::error_code ec;
    return fs::is_directory(fromUtf8(path), ec);
}

std::string fileName(const std::string& path) { return toUtf8(fromUtf8(path).filename()); }

std::string parentDirectory(const std::string& path) { return toUtf8(fromUtf8(path).parent_path()); }

bool readTextFile(const std::string& path, std::string& out) {
    if (pack::read(path, out)) return true;
    FILE* f = openFile(path, "rb");
    if (!f) return false;
    out.clear();
    char buffer[16384];
    size_t n = 0;
    while ((n = fread(buffer, 1, sizeof(buffer), f)) > 0) out.append(buffer, n);
    const bool ok = !ferror(f);
    fclose(f);
    return ok;
}

bool readFileStart(const std::string& path, size_t bytes, std::string& out) {
    if (pack::readStart(path, bytes, out)) return true;
    FILE* f = openFile(path, "rb");
    if (!f) return false;
    out.resize(bytes);
    out.resize(fread(out.data(), 1, bytes, f));
    const bool ok = !ferror(f);
    fclose(f);
    return ok;
}

bool createDirectories(const std::string& path) {
    std::error_code ec;
    fs::create_directories(fromUtf8(path), ec);
    return directoryExists(path);
}

bool removeFile(const std::string& path) {
    std::error_code ec;
    return fs::remove(fromUtf8(path), ec);
}

bool moveFile(const std::string& from, const std::string& to) {
    std::error_code ec;
    if (fs::exists(fromUtf8(to), ec)) return false;
    fs::rename(fromUtf8(from), fromUtf8(to), ec);
    return !ec;
}

std::vector<std::string> listFiles(const std::string& directory, const char* extension) {
    std::vector<std::string> out;
    if (pack::list(directory, false, extension, out)) return out;
    std::error_code ec;
    for (const auto& entry : fs::directory_iterator(fromUtf8(directory), ec)) {
        if (!entry.is_regular_file(ec)) continue;
        if (extension && *extension && entry.path().extension() != fs::path(extension)) continue;
        out.push_back(toUtf8(entry.path().filename()));
    }
    std::sort(out.begin(), out.end());
    return out;
}

std::vector<std::string> listDirectories(const std::string& directory) {
    std::vector<std::string> out;
    if (pack::list(directory, true, nullptr, out)) return out;
    std::error_code ec;
    for (const auto& entry : fs::directory_iterator(fromUtf8(directory), ec))
        if (entry.is_directory(ec)) out.push_back(toUtf8(entry.path().filename()));
    std::sort(out.begin(), out.end());
    return out;
}

} // namespace mealkit
