#pragma once

#include "mealkit/platform/Paths.h"

#include <cstdio>
#include <functional>
#include <string>

// For crash recovery: documents are kept as the text their file would get
namespace mealkit::editor {

inline std::string recoveryScratchFile(const std::string& projectDir) {
    const std::string dir = projectDir + MEALKIT_SEP "build" MEALKIT_SEP "editor";
    createDirectories(dir);
    return dir + MEALKIT_SEP "recovery.tmp";
}

// The text `path` would have after save(scratch): save runs on a copy, so comments stay and the real file isn't touched
inline bool textAfterSave(const std::string& projectDir, const std::string& path, std::string& out,
                          const std::function<bool(const std::string&)>& save) {
    const std::string scratch = recoveryScratchFile(projectDir);
    std::string current;
    if (fileExists(path) && readTextFile(path, current)) {
        if (!writeTextFile(scratch, current)) return false;
    } else {
        std::remove(scratch.c_str());
    }
    const bool ok = save(scratch) && readTextFile(scratch, out);
    std::remove(scratch.c_str());
    return ok;
}

} // namespace mealkit::editor
