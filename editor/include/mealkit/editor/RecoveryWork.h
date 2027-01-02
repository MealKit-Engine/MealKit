#pragma once

// The parts of the editor's crash recovery (app/Recovery.cpp) that need no window: how a document's text is made, where a
// recovered file goes back to, and when what was kept may be removed. Header only, so the unit tests use it too.
#include "mealkit/game/ProjectSettings.h"
#include "mealkit/platform/Paths.h"

#include <mkkit/Recovery.h>

#include <cstdio>
#include <functional>
#include <string>
#include <vector>

namespace mealkit::editor {

inline constexpr const char* kRecoveryTuningFiles[] = {"assets/game.tuning", "assets/view.tuning"}; // [Tuning] pages 0 and 1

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

// The pages that can take a recovered file back as an unsaved edit; false from one: it can't take this file
struct RecoveryPages {
    std::function<bool(int which, const std::string& text)> tuning;
    std::function<bool(const std::string& text)> projectSettings;
    std::function<bool(const std::string& path, const std::string& text)> textTable; // path: under the project, with /
    std::function<bool(const std::string& path, const std::string& text)> table;
    std::function<void(const std::string& path, const std::string& text)> textEditor;
};

// Hands each file of `files` to its page and removes it from the list. gameCode false: tuning and definition tables have no
// types to be read with yet, so what nothing took of them stays in the list. Anything else no page takes goes to the text
// editor, so nothing is dropped
inline void restoreRecovered(std::vector<mkkit::RecoveryFile>& files, bool gameCode, const RecoveryPages& pages) {
    std::erase_if(files, [&](const mkkit::RecoveryFile& file) {
        for (int i = 0; i < 2; ++i)
            if (file.path == kRecoveryTuningFiles[i]) {
                if (pages.tuning(i, file.text)) return true;
                if (!gameCode) return false;
            }
        if (file.path == game::kProjectFileName && pages.projectSettings(file.text)) return true;
        if (pages.textTable(file.path, file.text)) return true;
        if (file.path.ends_with(".table")) {
            if (pages.table(file.path, file.text)) return true;
            if (!gameCode) return false;
        }
        pages.textEditor(file.path, file.text);
        return true;
    });
}

// Whether a clean end of the editor removes what was kept: only with the user's word on every change (saved, or "Don't
// save"), and not while a recovered file is still waiting to be put back
inline bool mayRemoveRecovery(bool waiting, bool discarded, bool unsaved) { return !waiting && (discarded || !unsaved); }

} // namespace mealkit::editor
