#pragma once

// Opening the project's start scene (Editor::init). A scene that isn't there is never replaced by a default one written in its
// place. Header only, for the unit tests.
#include "mealkit/platform/Paths.h"

#include <functional>
#include <string>

namespace mealkit::editor {

enum class StartScene {
    Loaded,
    Broken,  // there, but it can't be read: a placeholder, with no path to save over the file
    Missing, // a placeholder that keeps the path, so the file is read as soon as it is back. Play refuses (missingScene)
};

// load reads the file into the editor (false: it can't). Nothing is written here
inline StartScene openStartScene(const std::string& path, const std::function<bool(const std::string&)>& load) {
    if (!fileExists(path)) return StartScene::Missing;
    return load(path) ? StartScene::Loaded : StartScene::Broken;
}

// The scene the editor shows as `path` isn't there ("" = none: a broken or untitled scene)
inline bool missingScene(const std::string& path) { return !path.empty() && !fileExists(path); }

} // namespace mealkit::editor
