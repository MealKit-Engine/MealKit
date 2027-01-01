#pragma once

#include "app/ProjectSettings.h"
#include "app/SaveData.h"
#include "sim/World.h"
#include "view/Camera.h"
#include "view/Characters.h"
#include "view/Draw.h"
#include "view/Hud.h"
#include "view/LocalInput.h"
#include "view/ViewTuning.h"

#include "mealkit/game/SimulationGame.h"
#include "mealkit/render/DrawList.h"
#include "mealkit/render/Renderer.h"
#include "mealkit/render/SceneDraw.h"
#include "mealkit/scene/Scene.h"

#include <memory>
#include <string>
#include <vector>

// Running one match: runs the simulation (sim/) every confirmed tick, sends local input, and draws the view (view/).
// The shipping game (main.cpp) uses this class directly, and the general-purpose editor uses it through the game DLL (GameModule.cpp).
namespace sandbox {

class GameSession final : public mealkit::game::SimulationGame<World> {
public:
    using ProjectSettingsType = ProjectSettings; // game items in the editor [Project Settings] window
    using ViewTuningType = ViewTuning;           // assets/view.tuning, "View" tab of the [Tuning] panel
    using EventType = GameEvent;                 // tick events ([Feedback] panel, assets/feedback.table)

    GameSession() = default;
    GameSession(const GameSession&) = delete;
    GameSession& operator=(const GameSession&) = delete;

    void start(mealkit::game::GameContext& ctx, const mealkit::scene::Scene& scene,
               const mealkit::game::PlayOptions& options) override;
    void stop(mealkit::game::GameContext& ctx) override;
    void update(mealkit::game::GameContext& ctx, mealkit::f64 dt) override;
    void buildFrame(mealkit::game::GameContext& ctx, mealkit::f64 now, mealkit::render::FrameParams& frame,
                    mealkit::render::DrawList& out) override;
    void lobby(mealkit::session::Session& session, const mealkit::game::PlayOptions& options,
               const std::string& userFolder) override;

private:
    void loadSave(const std::string& userFolder);
    void setScene(const mealkit::scene::Scene& scene);

    mealkit::scene::Scene m_scene;                        // the flattened match scene (also drawn behind menus)
    const mealkit::scene::Scene* m_sceneSource = nullptr; // the source m_scene was made from
    mealkit::render::SceneDraw m_sceneDraw;               // draws m_scene
    mealkit::game::PlayOptions m_options;
    GameCamera m_camera;     // the match: virtual cameras of the scene, or following my character
    GameCamera m_menuCamera; // behind the menu/lobby
    Characters m_characters; // models, animation states and weapons of players and things
    LocalInput m_input;
    std::vector<mealkit::render::ReflectionProbe> m_probes; // filled every frame
    std::vector<mealkit::render::PointLight> m_lights;      // filled every frame
    std::unique_ptr<mealkit::render::SpriteTextures> m_sprites; // cookies of spot lights (render/Sprites.h), made on the first draw
    mealkit::f64 m_cameraTime = 0.0, m_menuTime = 0.0;      // last buildFrame times (camera dt)
    mealkit::f64 m_viewTime = 0.0;                          // clock for view animation (sum of update dt)
    mealkit::u32 m_hud = 0;
    HudVm m_hudVm;
    void reloadRules(mealkit::session::Session& session, mealkit::f64 dt);
    mealkit::f64 m_rulesCheck = 0.0; // since the files in assets/rules/ were last looked at
    mealkit::u64 m_rulesTime = 0;
    std::string m_rulesError;        // of the last change, shown on the HUD until it is right
    SaveData m_save; // saves/progress.save
    bool m_saveLoaded = false;
};

} // namespace sandbox
