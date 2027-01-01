#include "app/GameSession.h"
#include "app/Headless.h"

#include "mealkit/feedback/Feedback.h"
#include "mealkit/game/GameData.h"
#include "mealkit/game/Save.h"
#include "mealkit/core/Log.h"
#include "mealkit/platform/Window.h"
#include "mealkit/render/SceneLights.h"
#include "mealkit/settings/Settings.h"
#include "mealkit/ui/Ui.h"

#include <algorithm>
#include <cstring>

using namespace mealkit;

namespace sandbox {

void GameSession::loadSave(const std::string& userFolder) {
    if (m_saveLoaded) return;
    game::readSave(m_save, userFolder, "progress", kSaveVersion);
    m_saveLoaded = true;
}

// Before the match: match start data (mealkit/game/Loadout.h) goes here, e.g. game::setLoadout(session, loadout) from a lobby choice
void GameSession::lobby(session::Session& session, const game::PlayOptions& options, const std::string& userFolder) {
    (void)session;
    (void)options;
    loadSave(userFolder);
}

void GameSession::setScene(const scene::Scene& scene) {
    m_scene = scene::flattened(scene); // flattens the parent/child hierarchy to world coordinates
    m_sceneSource = &scene;
    m_sceneDraw.load(m_scene, &reflect::moduleObjectTypes());
}

void GameSession::start(game::GameContext& ctx, const scene::Scene& scene, const game::PlayOptions& options) {
    setScene(scene);
    m_options = options;
    Tuning tuning;
    game::loadTuning(reflect::typeOf<Tuning>(), &tuning, options.tuningPath);
    const game::MatchInfo match = game::matchInfo(ctx.session); // seed, player count, match data, per-player loadouts
    sim().start(options, game::tickDt(), [&](World& world, u32 physicsThreads) {
        Headless::startWorld(world, match, tuning, m_scene, ctx.models, physicsThreads); // same match start as headless
    });
    m_camera.load(m_scene, ctx.viewTuning<ViewTuning>().camera);
    m_input.clearLatches();
    m_characters.start();
    m_hudVm = {};
    m_rulesTime = rules::sourcesWriteTime();
    m_rulesError.clear();
    loadSave(ctx.userFolder);
    ++m_save.matchesStarted;
    game::writeSave(m_save, ctx.userFolder, "progress", kSaveVersion);
    if (!ctx.ui.isOpen(m_hud)) m_hud = ctx.ui.open("ui/hud.ui");
    ctx.ui.bind(m_hud, m_hudVm);
}

// Match end (back to lobby, left, disconnected): discard the World and close match screens
void GameSession::stop(game::GameContext& ctx) {
    sim().stop();
    if (m_hud) ctx.ui.close(m_hud);
    m_hud = 0;
    game::writeSave(m_save, ctx.userFolder, "progress", kSaveVersion);
}

void GameSession::update(game::GameContext& ctx, f64 dt) {
    session::Session& session = ctx.session;
    loadSave(ctx.userFolder);
    if (!sim().started()) {
        if (ctx.scene && ctx.scene != m_sceneSource) { // the scene shown behind the menu
            setScene(*ctx.scene);
        }
        return;
    }

    m_input.poll(ctx.actions);
    if (ctx.actions.pressed("menu.settings")) ctx.settings.open(); // standard settings screen
    m_viewTime += dt;
    m_characters.update(dt);

    // Every confirmed tick: build and send local input, and pass tick events to the feedback table (sound, shake, flash)
    auto sample = [&](u32 tick) {
        GameInput gi = m_input.sample(ctx.actions, m_camera);
        m_input.clearLatches();
        if (m_options.bot) return Headless::botInput(tick, session.localPlayer());
        session::PlayerInput pi;
        std::memcpy(pi.bytes, &gi, sizeof(gi));
        return pi;
    };
    auto onTick = [&](const World& world) {
        for (const GameEvent& e : world.events) {
            ctx.feedback.trigger(e, session.localPlayer());
            m_characters.hear(world, e);
        }
        if (!world.rules.loaded()) return;
        for (const rules::Event& e : world.rules.events()) { // emit() in the rules: sounds and effects, and animations ("-> attack on Attack")
            ctx.feedback.trigger(world.rules.view(e), session.localPlayer());
            m_characters.hear(world, e);
        }
    };
    sim().update(session, dt, sample, onTick);
    reloadRules(session, dt);
    fillHud(sim().world(), session.localPlayer(), m_rulesError, m_hudVm);
}

// Saving a file in assets/rules/ while playing alone changes the running game; what the rules remember is kept
void GameSession::reloadRules(session::Session& session, f64 dt) {
    m_rulesCheck += dt;
    if (m_rulesCheck < 0.2 || !session.isOffline()) return; // const-ok: how often the files are looked at (s)
    m_rulesCheck = 0.0;
    const u64 time = rules::sourcesWriteTime();
    if (time == m_rulesTime) return;
    m_rulesTime = time;
    rules::Sources sources;
    rules::readSources(sources);
    bool ok = true;
    sim().modifyWorlds([&](World& world) { ok = world.reloadRules(sources) && ok; });
    m_rulesError = ok ? "" : sim().world().rules.error();
    if (ok) MEALKIT_INFO("Rules changed at tick %u", sim().world().state.tick);
    else MEALKIT_WARN("Rules not changed: %s", m_rulesError.c_str());
}

void GameSession::buildFrame(game::GameContext& ctx, f64 now, render::FrameParams& frame, render::DrawList& out) {
    const ViewTuning& look = ctx.viewTuning<ViewTuning>();
    if (!sim().started()) { // before the match starts: slowly circles the scene
        camera::Brain& menu = m_menuCamera.brain;
        menu.setFallback(look.camera.menu);
        camera::BrainInput in;
        in.dt = static_cast<f32>(std::clamp(now - m_menuTime, 0.0, 0.1));
        in.defaultFov = ctx.settings.values().display.fov;
        m_menuTime = now;
        menu.update(in);
        menu.apply(ctx.viewport, look.camera.nearPlane, look.camera.farPlane, frame);
    } else {
        // The scene's cameras or CameraTuning::fallback follow my character. While waiting to respawn it stays at the last spot
        const WorldState& previous = sim().previous();
        const WorldState& current = sim().world().state;
        const Pawn* mine = playerPawn(current, ctx.session.localPlayer());
        Vec3 target;
        if (mine) {
            const Pawn* before = playerPawn(previous, ctx.session.localPlayer());
            target = lerp(before ? before->position : mine->position, mine->position, sim().alpha());
        }
        const f32 dt = static_cast<f32>(std::clamp(now - m_cameraTime, 0.0, 0.1)); // first frame / stalls: no jumps
        m_cameraTime = now;
        m_camera.update(sim().world(), mine, mine ? &target : nullptr, dt, ctx.settings.values().display.fov);
        m_camera.apply(ctx.viewport, look.camera, frame);
    }
    applyEnvironment(m_scene.environment, ctx.models, frame);
    render::applyPostAreas(m_sceneDraw.undrawn(), frame); // exposure, bloom, lens and fog of the area the camera is in
    applyProbes(m_sceneDraw.undrawn(), ctx.models, m_probes, frame);
    if (!m_sprites) m_sprites = std::make_unique<render::SpriteTextures>(ctx.renderer);
    applyLights(m_sceneDraw.undrawn(), m_lights, *m_sprites, frame);
    m_characters.begin(m_viewTime, asset::windVelocity(frame.windDirection, frame.windStrength));
    m_sceneDraw.draw(ctx.models, frame, m_viewTime, out, {.deforms = &m_characters.deforms()}); // solids, decorations, terrain, scatter (spawn points and areas aren't drawn)
    if (!sim().started()) return;
    drawWorld(sim().world(), sim().previous(), sim().world().state, sim().alpha(), look, ctx.models, m_characters, out);
    for (const auto& [reaction, position] : m_characters.events()) ctx.feedback.play(reaction, position); // "event 0.25 Footstep" in an .anim file
}

} // namespace sandbox
