#pragma once

#include "mealkit/core/Reflect.h"
#include "mealkit/core/SystemRegistry.h"
#include "mealkit/platform/Paths.h"

#include <map>
#include <string>
#include <vector>

// The files a match reads its rules from: the simulation's tables, assets/game.compose and what composed systems read
// (dialogue scripts). While the editor plays solo it looks for saved changes here and puts them into the running match
// (GameInstance::reloadData), whoever saved them: the editor's pages, a text editor, a co-edit partner or an agent.
namespace mealkit::editor {

class RulesWatch {
public:
    // Takes the files as they are now (play starts: the match reads them itself)
    void start(const reflect::TableList* tables, const std::vector<systems::Info>* list) {
        m_tables = tables;
        m_systems = list;
        m_times = read();
    }
    // Asset paths of the files saved, added or deleted since the last call or start
    std::vector<std::string> changed() {
        std::vector<std::string> out;
        std::map<std::string, unsigned long long> now = read();
        for (const auto& [asset, time] : now) {
            const auto before = m_times.find(asset);
            if (before == m_times.end() || before->second != time) out.push_back(asset);
        }
        for (const auto& [asset, time] : m_times)
            if (now.find(asset) == now.end()) out.push_back(asset);
        m_times = std::move(now);
        return out;
    }

private:
    std::map<std::string, unsigned long long> read() const {
        std::map<std::string, unsigned long long> out;
        const auto add = [&out](const std::string& asset, const std::string& path) {
            if (!path.empty()) out[asset] = fileWriteTime(path);
        };
        add("game.compose", findAssetFile("game.compose"));
        if (m_tables)
            for (const reflect::TableInfo& table : *m_tables)
                if (!(table.flags & reflect::kTableView)) add(table.path, findAssetFile(table.path));
        if (m_systems)
            for (const systems::Info& system : *m_systems)
                if (system.fileFolder)
                    for (const AssetFile& file : listAssetFiles(system.fileFolder, system.fileExtension)) add(file.asset, file.path);
        return out;
    }

    const reflect::TableList* m_tables = nullptr;
    const std::vector<systems::Info>* m_systems = nullptr;
    std::map<std::string, unsigned long long> m_times;
};

} // namespace mealkit::editor
