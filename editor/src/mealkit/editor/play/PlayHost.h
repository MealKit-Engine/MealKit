#pragma once

#include "mealkit/core/Reflect.h"
#include "mealkit/game/FrameStats.h"
#include "mealkit/render/Fwd.h"

#include <string>
#include <vector>

namespace mealkit::game {
class SimDebug;
}
namespace mealkit::scene {
struct Scene;
}
namespace mealkit::ui {
class System;
}

namespace mealkit::editor {

struct ProjectInfo;

// What a play session (PlaySession) needs from the editor that runs it. The Editor implements it; PlaySession sees only this,
// so play code doesn't depend on Editor.h (the editor's panels, members and their headers) and an Editor layout change
// doesn't rebuild it.
class PlayHost {
public:
    // Project and scene being played
    virtual const ProjectInfo& project() const = 0;
    virtual const scene::Scene& scene() const = 0;
    virtual render::Viewport viewport() const = 0;
    virtual bool showEventLights() const = 0; // draw the feedback lights' ranges over the game

    // Tuning: copies the game reads at start, and edits made while playing
    virtual std::string writePlayTuning() = 0;
    virtual std::string writePlayViewTuning() = 0;
    virtual bool takeTuningChanged() = 0;
    virtual bool takeViewTuningChanged() = 0;
    virtual const void* tuningData() const = 0;
    virtual reflect::View viewTuning() const = 0;
    virtual void saveTablesForPlay() = 0;
    // true once when rule files (tables, game.compose, dialogue) were saved during solo play and a match would take them
    virtual bool takeRulesChanged() = 0;
    // What the running match said to them (GameInstance::reloadData)
    virtual void rulesReloaded(bool applied, const std::vector<std::string>& errors) = 0;

    // Input: whether the game gets the keyboard and mouse this frame (not while an editor window uses them)
    virtual bool gameKeyboardAllowed() const = 0;
    virtual bool gameMouseAllowed() const = 0;

    // What the editor shows about the running game
    virtual void showMessage(const std::string& text) = 0;
    virtual void setPlayStatus(const std::string& text) = 0;
    virtual void setPlaySample(const game::FrameSample& sample) = 0;
    virtual void setSimDebug(game::SimDebug* debug, bool canPause) = 0;
    virtual void setStateView(reflect::View view) = 0;
    virtual void setGameUi(ui::System* gameUi) = 0;

protected:
    ~PlayHost() = default;
};

} // namespace mealkit::editor
