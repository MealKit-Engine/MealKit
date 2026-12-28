#pragma once

#include <cstdio>
#include <string>
#include <vector>

// Path separator as a string literal, for joining paths with literal concatenation: dir + MEALKIT_SEP "build" MEALKIT_SEP "editor"
// ("\\" on Windows, "/" elsewhere). Windows also accepts '/', but paths shown to users and compared as text stay in one notation.
#if defined(_WIN32)
#define MEALKIT_SEP "\\"
#else
#define MEALKIT_SEP "/"
#endif

// Files/folders (UTF-8 paths). The implementation is split into what std::filesystem can do (platform/Paths.cpp) and
// what needs OS calls (platform/win32/Paths.cpp, platform/posix/Paths.cpp).
namespace mealkit {

inline constexpr char kPathSeparator = MEALKIT_SEP[0];
// Both '/' and '\\' turned into this OS's separator
inline std::string nativePath(std::string path) {
    for (char& c : path)
        if (c == '/' || c == '\\') c = kPathSeparator;
    return path;
}
// "C:\\x", "C:/x", "\\\\server\\x" on Windows; "/x" elsewhere
inline bool isAbsolutePath(const std::string& path) {
#if defined(_WIN32)
    return (path.size() > 1 && path[1] == ':') || (path.size() > 1 && path[0] == '\\' && path[1] == '\\');
#else
    return !path.empty() && path[0] == '/';
#endif
}

// Folder containing the executable (UTF-8, no trailing separator)
std::string executableDirectory();

// Searches for relative in the executable folder and its parents, and the current folder.
// During development the repo's assets folder is found even when running from build/<os>/Release/bin. Empty string if not found.
std::string findAsset(const std::string& relative);

// Asset path (relative to assets, "ui/hud.ui") → project-relative path ("assets/ui/hud.ui"). Everything that turns asset paths into files uses this.
// Source module assets "modules/<name>/ui/x.ui" are under that module's assets/: "modules/<name>/assets/ui/x.ui" (docs/MODULES.md).
// Only kind folders and folders named like an installed module sit directly under assets/, so paths starting with modules/ don't collide with project assets.
std::string assetFilePath(const std::string& assetPath);
// findAsset(assetFilePath(assetPath)), an overlay's picture first (setAssetOverlays)
std::string findAssetFile(const std::string& assetPath);
// Folders laid over the project's assets (a mod's folder, on disk or in a pack), full paths, later ones win over earlier ones and all of them over the
// project: findAssetFile finds "<folder>/textures/..." for "textures/...", and loc::Strings reads "<folder>/strings/<language>.txt" too. Only
// pictures and text: what the simulation reads (scenes, tables, tuning) and paths that go up ("..") are never looked up there. Main thread
void setAssetOverlays(std::vector<std::string> folders);
const std::vector<std::string>& assetOverlays();
// The picture an overlay's one stands in for: the project's, or the first overlay's that has the path. Empty when findAssetFile finds no
// replacement. A replacement is drawn at the size of the picture it stands in for, whatever its own (render::SpriteTextures, ui)
std::string replacedAssetFile(const std::string& assetPath);
// Every file of a kind folder with this extension, the project's (assets/<kind>/, subfolders too) then each source module's
// (modules/<name>/assets/<kind>/), each part sorted by path: the same order on every machine. asset = "animation/pawn.anim" or
// "modules/dialogue/dialogue/guard.dialogue", path = the file to open.
struct AssetFile {
    std::string asset;
    std::string path;
};
std::vector<AssetFile> listAssetFiles(const std::string& kind, const char* extension);
// File name without folder and extension ("animation/pawn.anim" → "pawn")
std::string fileStem(const std::string& path);

// Sets the project folder (when the general-purpose editor opens a project). Once set, findAsset searches only this folder
// (so it doesn't mistakenly pick up the engine repo's assets above the editor executable).
void setProjectRoot(const std::string& directory);
const std::string& projectRoot();

bool fileExists(const std::string& path);
bool directoryExists(const std::string& path);
std::string fileName(const std::string& path);        // just the file name from a path
std::string parentDirectory(const std::string& path); // just the folder part of a path

// Reads/writes a whole file (UTF-8 paths). Writes go to a temp file in the same folder and are swapped in, so the original isn't corrupted if power is lost midway.
bool readTextFile(const std::string& path, std::string& out);
// Its first bytes, at most this many (what a picture's header says, without reading all of it)
bool readFileStart(const std::string& path, size_t bytes, std::string& out);
bool writeTextFile(const std::string& path, const std::string& text);
bool createDirectories(const std::string& path);
bool removeFile(const std::string& path);
// Rename/move a file (to's folder must exist; fails if to exists)
bool moveFile(const std::string& from, const std::string& to);
// File names in a folder (excluding subfolders, sorted by name). With extension (".txt"), only that extension
std::vector<std::string> listFiles(const std::string& directory, const char* extension = nullptr);
// Subfolder names in a folder (sorted by name)
std::vector<std::string> listDirectories(const std::string& directory);
// fopen with a UTF-8 path (mode "rb", "wb" etc.). nullptr on failure.
FILE* openFile(const std::string& path, const char* mode);
// Last modified/created time (OS units, for comparison and formatFileTime; 0 if missing)
unsigned long long fileWriteTime(const std::string& path);
unsigned long long fileCreationTime(const std::string& path);
// The time above as local time "2026-10-18" or "2026-10-18 14:05". "-" for 0.
std::string formatFileTime(unsigned long long time, bool withTime);

// Base of the per-user app data folder (Windows %LOCALAPPDATA%, Linux $XDG_DATA_HOME or ~/.local/share,
// macOS ~/Library/Application Support). The engine and games make their own folders under it. The executable folder if unknown.
std::string userDataDirectory();
// User documents folder (default location for new projects). Empty string if unknown.
std::string documentsDirectory();

} // namespace mealkit
