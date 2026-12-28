#pragma once

#include "mealkit/editor/project/Project.h"
#include "mealkit/platform/Process.h"
#include "mealkit/render/Fwd.h"
#include "mealkit/sim/NavMesh.h"

#include <string>
#include <vector>

namespace mealkit::editor {

// [Scene] > Bake Navigation Mesh: runs <name>_headless --bake-navmesh, which starts a match on the scene and bakes the static collision the
// game itself made (asset/SceneNavMesh.h), building the program first when the code is newer. Also reads the result for the viewport
class NavMeshBaker {
public:
    // sceneAsset: relative to assets ("scenes/arena.scene"). False: `status` says why it didn't start
    bool run(const ProjectInfo& project, const std::string& sceneAsset, std::string& status);
    // Once per frame. True when it finished: `status` says how, `failed` whether it went wrong
    bool poll(const ProjectInfo& project, std::string& status, bool& failed);
    bool running() const { return m_stage != Stage::Idle; }

    // Edges of the scene's baked mesh for the viewport: the outline yellow, edges between polygons thin. The file is read again when it changes
    void draw(const std::string& sceneName, Vec3 eye, u32 boxMesh, render::DrawList& out);
    bool hasMesh() const { return !m_mesh.empty(); }

private:
    enum class Stage : u8 { Idle, Building, Baking };
    bool startBake(const ProjectInfo& project);

    ChildProcess m_process;
    Stage m_stage = Stage::Idle;
    std::string m_sceneAsset, m_output;
    std::string m_meshPath;
    unsigned long long m_meshTime = 0;
    sim::NavMesh m_mesh;
};

} // namespace mealkit::editor
