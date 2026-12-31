#include "mealkit/editor/project/TableWrite.h"

#include "mealkit/asset/AnimIk.h"
#include "mealkit/editor/FieldEditor.h"
#include "mealkit/editor/TableFindings.h"
#include "mealkit/editor/play/GameModuleHost.h"
#include "mealkit/editor/project/FileCheck.h"
#include "mealkit/editor/project/Project.h"
#include "mealkit/platform/System.h"

#include <mkcontract/Files.h>

#include <algorithm>
#include <cstdio>
#include <filesystem>

namespace mealkit::editor {

int writeTable(mkcontract::WriteJob& job, const std::string& engineDirectory) {
    ProjectInfo project;
    std::string error;
    if (!loadProject(job.project, project, &error)) {
        if (job.file.empty()) std::printf("CHECK FAIL %s\n  error: cannot open the project: %s\n", job.project.c_str(), error.c_str());
        else std::printf("WRITE FAIL %s: cannot open the project: %s\n", job.file.c_str(), error.c_str());
        return 1;
    }
    setProjectRoot(project.directory);

    GameModuleHost host; // keeps the row types alive until the checks are done
    std::vector<ProjectTable> tables;
    std::string unchecked; // why the rows are not compared with the game's code
    if (!job.undo) {
        const std::string dll = project.gameDllPath();
        reflect::TableList list;
        if (!project.settings.view2d) list = asset::engineTables();
        if (host.load(dll, error)) {
            const reflect::TableList* game = host.module()->tables ? host.module()->tables() : nullptr;
            if (game) list.insert(list.end(), game->begin(), game->end());
            if (GameModuleHost::olderThanSources(dll, project.directory) || GameModuleHost::olderThanEngine(dll, engineDirectory))
                unchecked = "the game code was changed after its last build: new fields and tables aren't known to this check until it is built";
        } else unchecked = "the fields weren't checked, because the game code isn't built for the editor (" + error + ")";
        tables = readProjectTables(list, project.directory);
    }

    bool linesOnly = false; // a table that only the game's code knows, without that code
    const auto check = [&](const std::string& text) {
        std::vector<mkcontract::Finding> out;
        if (!job.file.ends_with(".table")) return assetTextFindings(text, job.file);
        // The reader takes a file
        const std::filesystem::path temp = std::filesystem::temp_directory_path() / ("mealkit_table_" + std::to_string(processId()) + ".table");
        const std::string path = mkcontract::utf8Of(temp);
        data::TableText rows;
        std::string warnings;
        const bool read = mkcontract::writeFile(path, text) && data::readTableText(path, rows, &warnings);
        std::error_code ec;
        std::filesystem::remove(temp, ec);
        if (!read) return std::vector<mkcontract::Finding>{{true, 0, "cannot read it through " + path}};
        out = tableLineFindings(warnings);
        const auto at = std::find_if(tables.begin(), tables.end(), [&](const ProjectTable& t) { return job.file == t.info.path; });
        if (at == tables.end()) {
            if (!host.loaded()) {
                linesOnly = true;
                return out;
            }
            std::string names;
            for (const ProjectTable& t : tables) names += (names.empty() ? "" : ", ") + std::string(t.info.path);
            out.push_back({true, 0, "the game has no table " + job.file + (names.empty() ? "" : ", it has " + names)});
            return out;
        }
        for (mkcontract::Finding& f : tableRowFindings(tables, static_cast<size_t>(at - tables.begin()), rows)) out.push_back(std::move(f));
        for (size_t i = 0; i < rows.rows.size(); ++i) {
            reflect::Instance row(*at->info.rowType);
            reflect::fromText(*at->info.rowType, row.data(), rows.rows[i]);
            std::vector<std::string> empty;
            collectRequired(*at->info.rowType, row.data(), "row " + rows.ids[i] + ": ", empty);
            for (std::string& e : empty) out.push_back({false, rows.lines[i], std::move(e)});
        }
        return out;
    };
    std::vector<std::string> extensions{".table"};
    extensions.insert(extensions.end(), std::begin(kCheckedFiles), std::end(kCheckedFiles));
    const int code = mkcontract::runWrite(job, {extensions, check});
    if (!unchecked.empty() && (host.loaded() || linesOnly)) std::printf("  note: %s\n", unchecked.c_str());
    std::fflush(stdout);
    return code;
}

} // namespace mealkit::editor
