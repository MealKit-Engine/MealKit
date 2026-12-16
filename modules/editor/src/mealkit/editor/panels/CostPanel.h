// Vendored copy of module-editor v0.2.61; change it in that repo (tools\module.ps1 update), not here.
#pragma once

#include "mealkit/core/Types.h"
#include "mealkit/editor/project/Project.h"
#include "mealkit/platform/Process.h"

#include <string>
#include <vector>

namespace mealkit::editor {

// [Debug] > [Cost]: runs the game's `--benchmark` twice (A, then B) and shows the difference per render::GpuPass, plus frame time,
// simulation time and draw calls, and which GPU the numbers came from. What differs between the runs is each side's extra options:
// a project setting flipped for one run (`--project-set forwardPlus true`), another scene (`--scene ...`), `--render-scale 0.5`, ...
// Both runs use the same seed and bot input, so the match is the same. The reports are read back from the text benchmark.txt writes.
class CostPanel {
public:
    void run(const ProjectInfo& project);
    void poll(const ProjectInfo& project);
    void drawContent(const ProjectInfo& project);
    bool running() const { return m_stage != Stage::Idle; }

    // Reads one benchmark report (text of benchmark.txt) into a Report. false if it has no numbers.
    struct Report {
        std::string adapter, api;
        // name, value, unit ("ms" etc.); GPU passes are the rows with group == 1
        struct Row {
            std::string name, unit;
            f64 value = 0.0;
            int group = 0; // 0 = frame numbers, 1 = GPU passes
        };
        std::vector<Row> rows;
    };
    static bool parseReport(const std::string& text, Report& out);

private:
    enum class Stage : u8 { Idle, Building, RunA, RunB };
    void startRun(const ProjectInfo& project);
    void finishRun(const ProjectInfo& project);

    ChildProcess m_process;
    Stage m_stage = Stage::Idle;
    f32 m_seconds = 10.0f;
    std::string m_options[2] = {"", "--project-set forwardPlus true"}; // extra command line of A and B
    Report m_report[2];
    bool m_have[2] = {false, false};
    std::string m_output, m_status;
};

} // namespace mealkit::editor
