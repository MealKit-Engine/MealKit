// Vendored copy of module-script v0.1.0; change it in that repo (tools\module.ps1 update), not here.
#include "mealkit/script/Feedback.h"

namespace mealkit::script {

Api feedbackApi(feedback::Player& player) {
    Api api;
    api.playFeedback = [&player](std::string_view kind) { player.play(std::string(kind), Vec3{}); };
    api.playEffect = [&player](std::string_view name, Vec3 at, f32 strength) { player.playEffect(std::string(name), at, strength); };
    return api;
}

void listenTo(feedback::Player& player, Runtime& runtime) {
    player.setListener([&runtime](std::string_view kind, int who) { runtime.feedback(kind, who); });
}

FeedbackScripts::FeedbackScripts(feedback::Player& player, Api::LogFn log)
    : m_player(player), m_runtime([&] {
          Api api = feedbackApi(player);
          api.log = std::move(log);
          return api;
      }()) {
    listenTo(m_player, m_runtime);
    m_loaded = loadAssetScripts(m_runtime);
}

FeedbackScripts::~FeedbackScripts() { m_player.setListener({}); } // the player may outlive this

std::string FeedbackScripts::value(const std::string& name) const {
    const auto it = m_runtime.values().find(name);
    return it == m_runtime.values().end() ? std::string() : it->second;
}

} // namespace mealkit::script
