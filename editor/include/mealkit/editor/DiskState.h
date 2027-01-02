#pragma once

// A file an editor page holds the values of, and what to do when it changes on disk ([Tuning]). Header only, for the unit tests.
#include "mealkit/core/Reflect.h"
#include "mealkit/core/Types.h"

#include <map>

namespace mealkit::editor {

enum class DiskChange {
    None,
    Reload, // read it again
    Ask,    // there are unsaved edits: "Reload" or "Keep mine"
};

struct DiskState {
    u64 time = 0;        // the file's write time when it was last read or written here
    bool asking = false; // edited here and changed on disk, and not answered yet

    // The page read or wrote the file, or the user chose to keep their edits over what the file has now
    void synced(u64 fileTime) {
        time = fileTime;
        asking = false;
    }
    // fileTime: the file's write time now (0: it isn't there). held: not to be read now (simulation values of a running match)
    DiskChange look(u64 fileTime, bool dirty, bool held) {
        if (asking || held || fileTime == 0 || fileTime == time) return DiskChange::None;
        if (!dirty) return DiskChange::Reload;
        asking = true;
        return DiskChange::Ask;
    }
};

// The values play started with, after the file was read again during play: what was edited in the file is the user's own edit, not a
// play change, so those fields start from the file's new value. The others keep what play started with (also an unsaved edit made before).
// oldFile/newFile: the file's values at the previous and at this read
inline reflect::TextFields playStartAfterReload(const reflect::TextFields& playStart, const reflect::TextFields& oldFile,
                                                const reflect::TextFields& newFile) {
    const std::map<std::string, std::string> start(playStart.begin(), playStart.end());
    const std::map<std::string, std::string> before(oldFile.begin(), oldFile.end());
    const std::map<std::string, std::string> after(newFile.begin(), newFile.end());
    reflect::TextFields out;
    for (const auto& [path, value] : newFile) {
        const auto was = before.find(path);
        if (was == before.end() || was->second != value) out.emplace_back(path, value);
        else if (const auto kept = start.find(path); kept != start.end()) out.emplace_back(path, kept->second);
    }
    for (const auto& entry : playStart) // added before play and not in the file
        if (!after.count(entry.first) && !before.count(entry.first)) out.push_back(entry);
    return out;
}

} // namespace mealkit::editor
