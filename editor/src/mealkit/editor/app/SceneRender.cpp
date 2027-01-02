#include "mealkit/game/EffectWorld.h"
#include "mealkit/editor/app/Editor.h"
#include "mealkit/editor/app/Look.h"
#include "mealkit/editor/builds/SharedBuild.h"
#include "mealkit/editor/app/EditorColors.h"
#include "mealkit/core/Log.h"
#include "mealkit/core/Memory.h"
#include "mealkit/core/Profile.h"
#include "mealkit/core/Version.h"
#include "mealkit/editor/play/CodeLink.h"
#include "mealkit/editor/FieldEditor.h"
#include "mealkit/editor/ImGuiLayer.h"
#include "mealkit/editor/Strings.h"
#include "mealkit/game/InputRecord.h"
#include "mealkit/game/Scenario.h"
#include "mealkit/platform/FileDialog.h"
#include "mealkit/platform/Paths.h"
#include "mealkit/platform/Process.h"
#include "mealkit/platform/System.h"
#include "mealkit/platform/Window.h"
#include "mealkit/feedback/Feedback.h"
#include "mealkit/render/Environment.h"
#include "mealkit/render/ModelDraw.h"
#include "mealkit/render/SceneDecals.h"
#include "mealkit/render/SceneLights.h"
#include "mealkit/rhi/GpuCapture.h"
#include "mealkit/render/ModelDraw.h" // asset::ModelCache + its drawing
#include "mealkit/editor/app/EditorShared.h"

#include <algorithm>
#include <functional>
#include <cctype>
#include <filesystem>
#include <cmath>
#include <cstring>
#include <unordered_map>
#include <imgui.h>
#include <imgui_internal.h>
#include <cstdio>
#include <cstdlib>
#include <set>

// What the 3D view draws: environment, scene objects, look dev and camera previews
namespace mealkit::editor {
namespace {

using scene::Entity;

constexpr f32 kAreaEdgeDraw = 0.0025f; // area edge thickness (fraction of camera distance, so it's visible from afar)
constexpr u32 kCollisionEdgeColor = 0xFF70D890u; // collision-only box edges: green (RGBA8, A unused)

} // namespace

void Editor::renderUi(bool frameActive) { m_imgui.render(*m_renderer, frameActive); }

void Editor::drawLoading() {
    followLook();
    m_imgui.newFrame();
    const ImGuiViewport* view = ImGui::GetMainViewport();
    ImDrawList* draw = ImGui::GetBackgroundDrawList();
    draw->AddRectFilled(view->Pos, ImVec2(view->Pos.x + view->Size.x, view->Pos.y + view->Size.y), ImGui::GetColorU32(ImGuiCol_WindowBg));
    const char* text = tr("Loading project...");
    const ImVec2 size = ImGui::CalcTextSize(text);
    draw->AddText(ImVec2(view->Pos.x + (view->Size.x - size.x) * 0.5f, view->Pos.y + (view->Size.y - size.y) * 0.5f),
                  ImGui::GetColorU32(ImGuiCol_Text), text);
    const bool active = !m_window->minimized() && m_renderer->beginFrame(render::FrameParams{});
    m_imgui.render(*m_renderer, active);
    if (active) m_renderer->endFrame();
}

void Editor::fillEnvironment(render::FrameParams& frame) const {
    const scene::Environment& env = m_scene.environment;
    frame.sunDirection = env.sunDirection;
    frame.sunColor = env.sunColor;
    frame.skyColor = env.skyColor;
    frame.groundColor = env.groundColor;
    frame.fogColor = env.fogColor;
    frame.fogDensity = env.fogDensity;
    frame.environment = m_models->environment(env.hdri);
    frame.environmentIntensity = env.hdriIntensity;
    frame.environmentRotation = env.hdriRotation * (3.14159265f / 180.0f);
    frame.post = render::postParams(*m_models, env.post);
    render::heightFog(frame, env.post);
    applyViewStyle(frame);
    m_lightList.clear();
    render::addSceneLights(m_scene, m_lightList, m_sprites.get());
    frame.lights = m_lightList.data();
    frame.lightCount = static_cast<u32>(m_lightList.size());
}

void Editor::holdPlacedEffects(game::AttachedEffects& effects) const {
    const bool editing = m_mode == Mode::Edit;
    game::holdSceneEffects(effects, m_scene, [&](const Entity& e) { return editing && isHidden(e); });
}

void Editor::addDecals(feedback::Player& feedback, Vec3 eye, render::DrawList& out) const {
    if (!m_renderer || !m_sprites) return;
    m_renderer->setDecals(m_project.settings.decals || render::hasDecals(m_scene)); // decal objects need no project setting
    if (m_project.settings.decals) feedback.addDecals(out);
    const bool editing = m_mode == Mode::Edit;
    render::addSceneDecals(m_scene, *m_sprites, eye, out, [&](const Entity& e) { return editing && isHidden(e); });
}

void Editor::addWater(u32 view, render::FrameParams& frame, render::DrawList& out) const {
    if (!m_renderer) return;
    const bool editing = m_mode == Mode::Edit;
    m_water.add(m_scene, *m_renderer, view, frame, out, [&](const Entity& e) { return editing && isHidden(e); });
}

u32 Editor::probeMaxCount() const { return std::clamp<u32>(m_project.settings.probeMaxCount, 1, render::kMaxReflectionProbes); }

void Editor::buildSceneView(render::FrameParams& frame, render::DrawList& out) const {
    frame.viewport = m_viewport;
    frame.viewProj = m_view * m_proj;
    frame.cameraPos = previewing() ? m_previewPose.position : m_cameraPos;
    fillEnvironment(frame);
    render::applyPostAreas(m_scene, frame); // the view only: a probe is baked without them
    render::probes(*m_models, m_scene, m_probeList);
    frame.probes = m_probeList.data();
    frame.probeCount = static_cast<u32>(m_probeList.size());
    frame.debugView = m_debugView;
    addSceneObjects(out, m_cameraPos, false);
    if (m_showNavMesh && m_mode == Mode::Edit) m_navMeshBaker.draw(m_scene.name, frame.cameraPos, m_models->boxMesh(), out);
    if (m_showGrid && m_mode == Mode::Edit && !m_automated) addGrid(out); // automated captures/golden images have no grid
}

void Editor::addSceneObjects(render::DrawList& out, Vec3 eye, bool gameView) const {
    if (gameView) render::addSceneOccluders(m_scene, out); // while editing everything stays drawn
    const render::MeshId box = m_models->boxMesh();
    if (m_deforms.seconds() != m_animTime) m_deforms.begin(m_animTime, asset::windVelocity(render::FrameParams{}.windDirection, 1.0f));
    const asset::StageFrame* stage = gameView ? nullptr : previewStage();
    if (stage) render::addActors(out, *m_models, *stage, &m_deforms, eye);
    for (const Entity& e : m_scene.entities) {
        if (gameView && !scene::visibleInGame(e, m_gameTypes)) continue;
        if (!gameView && isHidden(e)) continue;
        const asset::StageObject* staged = stage && !e.name.empty() ? stage->stage->find(e.name) : nullptr;
        if (staged && staged->actor()) staged = nullptr;
        if (staged && !staged->visible(stage->seconds)) continue;
        const bool collisionOnly = isCollisionOnly(e);
        if (collisionOnly && (gameView || (!m_showCollision && !isSelected(e.id)))) continue; // the game doesn't draw it either
        scene::Transform world = scene::worldTransform(m_scene, e);
        if (asset::StageKey at; staged && staged->place(stage->seconds, at))
            world.position = at.position, world.rotation = at.rotation, world.scale = world.scale * at.scale;
        if (isArea(e) || collisionOnly) { // invisible area / collision box: only edges, so the inside (and the model it stands for) isn't hidden
            Vec3 centers[12], halves[12];
            const f32 thickness = std::max(0.05f, length(world.position - eye) * kAreaEdgeDraw);
            areaEdges(world.scale * 0.5f, thickness, centers, halves);
            for (int i = 0; i < 12; ++i) {
                render::InstanceData edge;
                edge.position = world.position + rotate(world.rotation, centers[i]);
                edge.rotation = world.rotation;
                edge.scale = halves[i] * 2.0f;
                edge.color = collisionOnly ? kCollisionEdgeColor : e.color;
                edge.flags = isSelected(e.id) ? render::kInstanceHighlight : 0u;
                out.add(box, edge);
            }
            continue;
        }
        if (e.is(scene::kTypeScatter)) { // instances only (the layer object itself has no shape)
            std::vector<asset::ScatterGround> grounds; // for a layer whose instances lean with the terrain
            if (scene::readObject<scene::ScatterFields>(e).align > 0.0f)
                for (const scene::Entity& t : m_scene.entities)
                    if (t.is(scene::kTypeTerrain))
                        if (asset::Terrain* terrain = terrainOf(t)) {
                            const scene::Transform at = scene::worldTransform(m_scene, t);
                            grounds.push_back({&terrain->map, at.position, at.scale});
                        }
            render::addScatter(out, *m_models, e, eye, !gameView && isSelected(e.id) ? render::kInstanceHighlight : 0u, grounds);
            continue;
        }
        if (e.is(scene::kTypeSprite)) { // image quad (render/Sprites.h)
            if (m_sprites) render::addSprite(out, *m_sprites, e, world);
            continue;
        }
        if (e.is(scene::kTypeTilemap)) { // painted grid of sheet cells; the whole grid (up to kMaxSpritesPerFrame) when no view rect is known
            if (m_sprites) render::addTilemap(out, *m_sprites, e, world);
            continue;
        }
        if (e.is(scene::kTypeTerrain)) { // axis-aligned, rotation ignored (like the collision)
            if (asset::Terrain* terrain = terrainOf(e))
                render::addTerrain(out, *m_models, *terrain, scene::readObject<scene::TerrainFields>(e), world.position, world.scale, e.color,
                                     !gameView && isSelected(e.id) ? render::kInstanceHighlight : 0u, eye);
            continue;
        }
        render::InstanceData inst;
        inst.position = world.position;
        inst.rotation = world.rotation;
        inst.scale = isMarker(e) ? kSpawnSize : world.scale;
        inst.color = e.color;
        inst.flags = e.flags;
        if (e.is(scene::kTypePointLight)) { // point light: a small box in the light's color (so it doesn't block the light)
            inst.scale = {0.2f, 0.2f, 0.2f};
            inst.color = scene::readObject<scene::PointLightFields>(e).color.value;
        }
        if (!gameView && isSelected(e.id)) inst.flags |= render::kInstanceHighlight;
        const asset::Model* model = e.model.empty() ? nullptr : m_models->withMaterial(e.model, scene::materialField(e));
        const render::MeshId mesh = model ? m_models->pickLod(*model, eye, world.position, world.scale) : box;
        if (model && m_debugView != render::DebugView::None && !gameView) { // view modes: drawn LOD level
            for (u32 lod = 0; lod < model->lodCount; ++lod)
                if (model->lods[lod] == mesh) inst.flags |= lod << render::kInstanceLodShift;
        }
        if (model && staged && (!staged->clips.empty() || !staged->faces.empty())) render::addStaged(out, *m_models, *model, *stage, *staged, inst, &m_deforms, e.id, eye);
        else if (model) render::addModel(out, *model, mesh, inst, scene::animField(e), m_animTime, m_deforms, e.id); // the clip from the anim field, shape keys, cloth
        else out.add(mesh, inst);
    }
}

void Editor::renderLookdev(render::Renderer& renderer, f64 dt) {
    if (m_models) m_thumbnails.render(renderer, *m_models);
    if (!m_lookdev || !m_lookdevOpen || !m_models) return;
    // Follows the model picked in [Assets] (picking another kind of file keeps the previous model)
    const size_t extDot = m_assetSelected.find_last_of('.'); // a file without an extension (or a folder) has none
    const std::string ext = extDot != std::string::npos ? m_assetSelected.substr(extDot) : std::string();
    if (ext == ".glb" || ext == ".gltf" || ext == ".vrm") m_lookdev->setModel(m_assetSelected);
    m_lookdev->render(renderer, *m_models, static_cast<render::LightingModel>(m_project.settings.lightingModel), dt);
}

bool Editor::previewCutscene(const std::string& name) {
    if (m_previewCutscenes.count() == 0) m_previewCutscenes.load();
    m_previewBrain.load(scene::Scene{});
    if (!m_previewBrain.playCutscene(m_previewCutscenes, name)) {
        setStatus(trf("Cutscene '%s' can't be played (see the log)", name.c_str()), true);
        return false;
    }
    m_previewStrings.load(m_project.settings.language, m_project.settings.language);
    m_lookThrough = 0;
    m_cutscenePreview = name;
    m_previewSeconds = 0.0f;
    return true;
}

void Editor::updateCameraPreview(f64 dt, f32 aspect) {
    if (m_mode != Mode::Edit || m_looking || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
        m_lookThrough = 0;
        m_cutscenePreview.clear();
    }
    if (m_lookThrough && !m_scene.find(m_lookThrough)) m_lookThrough = 0;
    struct Cues { // whatever way this frame goes: the sounds and effects of the running cutscene, or the end of those it held
        Editor& e;
        ~Cues() {
            if (e.m_feedback) e.m_previewCues.update(e.previewStage(), &e.m_scene, *e.m_feedback, e.m_audio);
        }
    } cues{*this};
    if (!previewing()) return;
    camera::BrainInput in;
    in.defaultFov = kFovY * (180.0f / 3.14159265f);
    if (!m_cutscenePreview.empty()) {
        in.dt = static_cast<f32>(std::min(dt, 0.1));
        std::vector<std::string> events;
        m_previewBrain.update(in, &events);
        m_previewSeconds += in.dt;
        if (m_feedback)
            for (const std::string& row : events) m_feedback->play(row, m_previewBrain.pose().position);
        if (!m_previewBrain.cutscenePlaying()) m_cutscenePreview.clear(); // the end: back to the editor camera
    } else {
        // Only this camera active, in a flattened copy (edits to its fields show at once)
        scene::Scene flat = scene::flattened(m_scene);
        for (scene::Entity& e : flat.entities) {
            if (!e.is(scene::kTypeVirtualCamera)) continue;
            std::erase_if(e.fields, [](const auto& f) { return f.first == "active"; });
            e.fields.emplace_back("active", e.id == m_lookThrough ? "true" : "false");
        }
        m_previewBrain.load(flat);
        m_previewBrain.update(in);
    }
    if (!previewing()) return;
    if (!m_lookThrough && !m_previewBrain.cutsceneMovesCamera()) { // it leaves the camera to the game: here to the editor
        m_previewPose.position = m_cameraPos;
        drawCameraPreviewLabel();
        return;
    }
    m_previewPose = m_previewBrain.pose();
    const Vec3 forward = m_previewPose.forward();
    m_view = lookAtLH(m_previewPose.position, m_previewPose.position + forward, rotate(m_previewPose.rotation, Vec3{0, 1, 0}));
    m_proj = perspectiveReversedZ(m_previewPose.fovDegrees * (3.14159265f / 180.0f), aspect, 0.1f, 2000.0f);
    drawCameraPreviewLabel();
}

// Who speaks and what, like the game's subtitle screen (game::Frontend) finds the text
void Editor::drawPreviewSubtitles() {
    f32 bottom = m_viewport.y + m_viewport.height - 24.0f; // const-ok: pixels, above the view's edge
    ImDrawList& list = *ImGui::GetForegroundDrawList();
    const auto& lines = m_previewCues.subtitles();
    for (size_t i = lines.size(); i-- > 0;) {
        const auto text = [&](const std::string& key) { return m_previewStrings.has(key) ? m_previewStrings.get(key) : key; };
        const std::string who = m_previewStrings.has("speaker." + lines[i].first) ? m_previewStrings.get("speaker." + lines[i].first) : lines[i].first;
        const std::string line = who.empty() ? text(lines[i].second) : who + ": " + text(lines[i].second);
        const ImVec2 size = ImGui::CalcTextSize(line.c_str());
        const ImVec2 at{m_viewport.x + (m_viewport.width - size.x) * 0.5f, bottom - size.y};
        list.AddRectFilled({at.x - 8.0f, at.y - 4.0f}, {at.x + size.x + 8.0f, bottom + 4.0f}, IM_COL32(0, 0, 0, 160), 4.0f);
        list.AddText(at, IM_COL32_WHITE, line.c_str());
        bottom -= size.y + 12.0f;
    }
}

void Editor::drawCameraPreviewLabel() {
    if (!m_cutscenePreview.empty()) drawPreviewSubtitles();
    if (m_automated) return; // captures show only the camera's picture
    char text[200];
    if (!m_cutscenePreview.empty())
        std::snprintf(text, sizeof(text), tr("Cutscene %s  %.1f s  (Esc stops)"), m_cutscenePreview.c_str(),
                      static_cast<double>(m_previewSeconds));
    else {
        const scene::Entity* e = m_scene.find(m_lookThrough);
        std::snprintf(text, sizeof(text), tr("Looking through %s  (Esc stops)"), e ? e->name.c_str() : "?");
    }
    ImGui::GetForegroundDrawList()->AddText(ImVec2(m_viewport.x + 12.0f, m_viewport.y + 40.0f), IM_COL32(255, 220, 90, 255), text);
}

} // namespace mealkit::editor
