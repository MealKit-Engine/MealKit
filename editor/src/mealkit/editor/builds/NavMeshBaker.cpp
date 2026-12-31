#include "mealkit/editor/builds/NavMeshBaker.h"

#include "mealkit/asset/SceneNavMesh.h"
#include "mealkit/core/Log.h"
#include "mealkit/editor/Strings.h"
#include "mealkit/editor/builds/SharedBuild.h"
#include "mealkit/editor/play/GameModuleHost.h"
#include "mealkit/platform/Paths.h"
#include "mealkit/render/DrawList.h"

#include <algorithm>
#include <cmath>

namespace mealkit::editor {
namespace {

constexpr u32 kOutlineColor = 0xFF30D0F0u; // yellow (RGBA8)
constexpr u32 kInnerColor = 0xFFC09040u;   // blue
constexpr f32 kLift = 0.05f;               // above the floor it lies on (m)
constexpr f32 kFar = 250.0f;               // edges farther than this aren't drawn (m)

std::string headlessExe(const ProjectInfo& project) { return buildTreeDirectory(project.buildRoot(), "Release") + "/bin/" + project.name() + "_headless" + exeSuffix(); }

// The last line that starts with `prefix`, or the last [ERROR] line
std::string lastLine(const std::string& output, const char* prefix) {
    std::string found;
    for (size_t pos = 0; pos < output.size();) {
        size_t end = output.find('\n', pos);
        if (end == std::string::npos) end = output.size();
        const std::string line = output.substr(pos, end - pos);
        if (const size_t at = line.find(prefix); at != std::string::npos) found = line.substr(at + std::char_traits<char>::length(prefix));
        pos = end + 1;
    }
    while (!found.empty() && (found.back() == '\r' || found.back() == ' ')) found.pop_back();
    return found;
}

} // namespace

bool NavMeshBaker::run(const ProjectInfo& project, const std::string& sceneAsset, std::string& status) {
    if (running()) return true;
    m_sceneAsset = sceneAsset;
    m_output.clear();
    const std::string exe = headlessExe(project);
    const bool compiler = hasCompiler();
    if (fileExists(exe) && (!compiler || !GameModuleHost::olderThanSources(exe, project.directory))) {
        if (startBake(project)) return true;
        status = tr("Could not start the test program.");
    } else if (!compiler) {
        status = tr("No test program: ask a programmer to publish a Release build.");
    } else if (m_process.start(buildCommand(project.buildRoot(), ""), project.buildRoot())) {
        m_stage = Stage::Building;
        status = tr("Building the test program first (a few minutes the first time), then baking the navigation mesh...");
        return true;
    } else {
        status = tr("Could not start the build.");
    }
    return false;
}

bool NavMeshBaker::startBake(const ProjectInfo& project) {
    m_output.clear();
    const std::string command = "\"" + nativePath(headlessExe(project)) + "\" --bake-navmesh --scene \"assets/" + m_sceneAsset + "\"";
    if (!m_process.start(command, project.directory)) return m_stage = Stage::Idle, false;
    m_stage = Stage::Baking;
    return true;
}

bool NavMeshBaker::poll(const ProjectInfo& project, std::string& status, bool& failed) {
    if (m_stage == Stage::Idle || m_process.poll(m_output)) return false;
    failed = true;
    if (m_stage == Stage::Building) {
        m_stage = Stage::Idle;
        if (m_process.exitCode() != 0) {
            MEALKIT_ERROR("%s", m_output.c_str());
            status = tr("The test program didn't build: the game code needs fixing. See the output below.");
            return true;
        }
        if (startBake(project)) return false;
        status = tr("Could not start the test program.");
        return true;
    }
    m_stage = Stage::Idle;
    const std::string line = lastLine(m_output, "NAVMESH baked ");
    if (m_process.exitCode() != 0 || line.empty()) {
        const std::string reason = lastLine(m_output, "[ERROR] ");
        status = trf("Navigation mesh not baked: %s", reason.empty() ? tr("see the log") : reason.c_str());
        MEALKIT_WARN("%s", m_output.c_str());
        return true;
    }
    failed = false;
    status = trf("Navigation mesh baked: assets/%s", line.substr(0, line.find(' ')).c_str()); // "navmesh/<scene>.navmesh polygons ..."
    MEALKIT_INFO("Navigation mesh baked: %s", line.c_str());
    return true;
}

void NavMeshBaker::draw(const std::string& sceneName, Vec3 eye, u32 boxMesh, render::DrawList& out) {
    const std::string asset = asset::navMeshFileFor(sceneName), path = asset.empty() ? std::string() : findAssetFile(asset);
    const unsigned long long time = path.empty() ? 0 : fileWriteTime(path);
    if (path != m_meshPath || time != m_meshTime) {
        m_meshPath = path;
        m_meshTime = time;
        asset::NavMeshFile file;
        std::string bytes;
        if (time != 0 && readTextFile(path, bytes)) file.read(bytes);
        m_mesh = std::move(file.mesh);
    }
    for (u32 p = 0; p < m_mesh.polyCount(); ++p)
        for (u32 e = 0; e < m_mesh.polys[p].count; ++e) {
            const u32 other = m_mesh.link(p, e);
            if (other != sim::NavMesh::kNone && other < p) continue; // drawn with the other polygon
            const sim::NavVert &va = m_mesh.corner(p, e), &vb = m_mesh.corner(p, e + 1);
            const Vec3 a{sim::navToMeters(va.x), sim::navToMeters(va.y) + kLift, sim::navToMeters(va.z)};
            const Vec3 b{sim::navToMeters(vb.x), sim::navToMeters(vb.y) + kLift, sim::navToMeters(vb.z)};
            const Vec3 d = b - a;
            const f32 length = std::sqrt(lengthSq(d)), away = std::sqrt(lengthSq((a + b) * 0.5f - eye));
            if (away - length * 0.5f > kFar) continue;
            const bool outline = other == sim::NavMesh::kNone;
            const f32 thick = std::max(outline ? 0.04f : 0.02f, away * (outline ? 0.002f : 0.001f)); // stays visible from afar
            render::InstanceData line;
            line.position = (a + b) * 0.5f;
            line.rotation = quatFromAxisAngle({0, 1, 0}, std::atan2(d.x, d.z)) * quatFromAxisAngle({1, 0, 0}, -std::atan2(d.y, std::sqrt(d.x * d.x + d.z * d.z)));
            line.scale = {thick, thick, length + thick};
            line.color = outline ? kOutlineColor : kInnerColor;
            out.add(boxMesh, line);
        }
}

} // namespace mealkit::editor
