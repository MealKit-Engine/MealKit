#pragma once

// A file an editor page holds the values of, and what to do when it changes on disk ([Tuning]). Header only, for the unit tests.
#include "mealkit/core/Types.h"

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

} // namespace mealkit::editor
