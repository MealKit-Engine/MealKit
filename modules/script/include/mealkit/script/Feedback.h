// Vendored copy of module-script v0.1.1; change it in that repo (tools\module.ps1 update), not here.
#pragma once

#include "mealkit/script/Script.h"

#include "mealkit/feedback/Feedback.h"

// Glue between scripts and the feedback table (docs/DECISIONS.md 2026-12-16 "Scripting"): a script hears every tick event the player receives
// (mk_on_feedback) and may play a reaction (play_feedback) or an effect (play_effect). The player and the runtime must outlive each other's use
namespace mealkit::script {

// The Api whose playFeedback/playEffect go to the feedback player (position of a reaction: the origin; hitstop, shake and sound follow the table).
// log is left to the caller
Api feedbackApi(feedback::Player& player);
// Routes the player's tick events to the runtime's scripts
void listenTo(feedback::Player& player, Runtime& runtime);

// What a game does with scripts, in one object: a runtime wired to the feedback player, with every assets/scripts/*.wasm (the game's and its mods')
// loaded. Make it after the packs are mounted (view side, once per game), call update(dt) each frame, read value(name) where the UI needs a text
class FeedbackScripts {
public:
    FeedbackScripts(feedback::Player& player, Api::LogFn log = {});
    ~FeedbackScripts();
    void update(f64 dt) { m_runtime.frame(dt); }
    u32 loaded() const { return m_loaded; }
    Runtime& runtime() { return m_runtime; }
    std::string value(const std::string& name) const;

private:
    feedback::Player& m_player;
    Runtime m_runtime;
    u32 m_loaded = 0;
};

} // namespace mealkit::script
