// Files let go on the editor from the file manager: the state of their import (FileImport.cpp; the rules are editor/AssetImport.h)
#pragma once

#include "mealkit/core/Types.h"
#include "mealkit/editor/AssetImport.h"
#include "mealkit/platform/Process.h"

#include <deque>
#include <string>
#include <utility>
#include <vector>

namespace mealkit::editor {

struct FileImport {
    struct Queued {
        assetimport::Item item;
        std::string folder; // of the Assets window it was let go on, "" none
    };
    enum class Choice : u8 { Ask, Replace, KeepBoth, Skip };
    std::deque<Queued> queue;
    Choice forAll = Choice::Ask;
    std::string asking;                   // the taken name the question is about, "" no question
    std::vector<std::string> imported;    // asset paths
    std::vector<std::string> notes;       // what the person has to know, already translated
    std::vector<std::string> characters;  // models with a skeleton, offered to Character Setup one by one
    std::string reveal;                   // shown in the Assets window when all is done
    bool report = false;                  // the notes' window is open

    // Character Setup (MkRender --setup-character) of characters.front()
    enum class Step : u8 { Offer, Checking, Preview, Applying, Done };
    Step step = Step::Offer;
    ChildProcess tool;
    std::string output;
    bool failed = false;

    // The Assets window's rows and folders of the last frame: where a drop lands
    struct Spot {
        f32 x0, y0, x1, y1;
        std::string folder;
    };
    std::vector<Spot> spots;

    std::string folderAt(f32 x, f32 y) const {
        for (const Spot& s : spots)
            if (x >= s.x0 && x < s.x1 && y >= s.y0 && y < s.y1) return s.folder;
        return {};
    }
};

} // namespace mealkit::editor
