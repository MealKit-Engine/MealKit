// Files let go on the editor's window from the file manager: copied into assets/ (editor/AssetImport.h), asking before anything is written
// over, and a character is handed to MkRender's Character Setup.
#include "FileImport.h"

#include "mealkit/editor/app/Editor.h"
#include "mealkit/editor/app/EditorColors.h"
#include "mealkit/editor/Strings.h"

#include "mealkit/core/Log.h"
#include "mealkit/platform/Paths.h"

#include <mkcontract/User.h>

#include <imgui.h>

#include <algorithm>
#include <string_view>

namespace mealkit::editor {
namespace {

std::string joined(const std::vector<std::string>& names) {
    std::string out;
    for (size_t i = 0; i < names.size() && i < 12; ++i) out += (i ? ", " : "") + names[i];
    if (names.size() > 12) out += ", ...";
    return out;
}

const ToolInfo* mkRender(const std::vector<ToolInfo>& tools) {
    for (const ToolInfo& t : tools)
        if (t.name == "MkRender" && t.problem == ToolInfo::Problem::None) return &t;
    return nullptr;
}

#if defined(_WIN32)
constexpr bool kWindowsShell = true;
#else
constexpr bool kWindowsShell = false;
#endif

// "MkRender --setup-character <asset> --project <folder>" in the editor's language. false: a name the shell can't be given
bool startSetup(ChildProcess& process, const ToolInfo& tool, const std::string& project, const std::string& asset, bool dryRun) {
    std::string exe, model, folder, language;
    if (!assetimport::quoteArgument(tool.exe, kWindowsShell, exe) || !assetimport::quoteArgument(asset, kWindowsShell, model) ||
        !assetimport::quoteArgument(project, kWindowsShell, folder) || !assetimport::quoteArgument(currentLanguage(), kWindowsShell, language))
        return false;
    return process.start(exe + " --setup-character " + model + " --project " + folder + " --lang " + language + (dryRun ? " --dry-run" : ""), tool.folder);
}

// What the tool printed, as headed lists. Lines it wrote for a log stay as they are
void drawSetupOutput(const std::string& output, bool preview) {
    struct Section {
        const char* prefix;
        const char* head;
    };
    const Section sections[] = {
        {"CHARACTER FAIL ", tr("MkRender could not set it up:")},
        {"BY HAND ", tr("Left for you to do by hand")},
        {preview ? "would write " : "wrote ", preview ? tr("Files that will be written") : tr("Files written")},
        {"done ", preview ? tr("What will be done") : tr("Done")},
        {"note ", tr("Good to know")},
    };
    ImGui::BeginChild("##setupOutput", ImVec2(ImGui::GetFontSize() * 40.0f, ImGui::GetFontSize() * 18.0f), ImGuiChildFlags_Borders);
    bool any = false;
    for (const Section& section : sections) {
        const std::string_view prefix = section.prefix;
        bool headed = false;
        for (size_t at = 0; at < output.size();) {
            size_t end = output.find('\n', at);
            if (end == std::string::npos) end = output.size();
            std::string_view line = std::string_view(output).substr(at, end - at);
            at = end + 1;
            if (!line.starts_with(prefix)) continue;
            line.remove_prefix(prefix.size());
            if (line.starts_with("[")) { // "[id] text": the id is for MkRender's window
                const size_t close = line.find("] ");
                if (close != std::string_view::npos) line.remove_prefix(close + 2);
            }
            if (!headed) ImGui::SeparatorText(section.head);
            headed = any = true;
            ImGui::Bullet();
            ImGui::SameLine();
            ImGui::TextWrapped("%.*s", static_cast<int>(line.size()), line.data());
        }
    }
    if (!any) ImGui::TextWrapped("%s", output.c_str()); // an MkRender that doesn't know the option, or that stopped
    ImGui::EndChild();
}

} // namespace

void Editor::takeFileDrops() {
    FileDrop drop;
    while (m_window->takeFileDrop(drop)) {
        FileImport& in = *m_fileImport;
        if (m_mode != Mode::Edit) {
            m_message = tr("Stop play first, then drop the files again.");
            continue;
        }
        const std::string assets = asset::ModelCache::assetsRoot();
        const assetimport::Batch batch = assetimport::gather(drop.files, assets);
        if (drop.unreadable) in.notes.push_back(tr("Only files and folders on this computer can be dropped here."));
        if (batch.tooMany) {
            in.notes.push_back(trf("Nothing was imported: one drop can have up to %zu files.", assetimport::kMaxFiles));
        } else {
            const std::string folder = in.folderAt(static_cast<f32>(drop.x), static_cast<f32>(drop.y));
            for (const assetimport::Item& item : batch.items) in.queue.push_back({item, folder});
            if (!batch.unsupported.empty()) in.notes.push_back(trf("Not imported, the editor doesn't take this kind of file: %s", joined(batch.unsupported).c_str()));
            if (std::any_of(batch.unsupported.begin(), batch.unsupported.end(), [](const std::string& name) {
                    const std::string e = assetimport::extensionOf(name);
                    return e == ".fbx" || e == ".obj" || e == ".blend";
                }))
                in.notes.push_back(tr("Models come in as glTF (.glb, .gltf) or VRM: export them as glTF first."));
            if (!batch.unreadable.empty()) in.notes.push_back(trf("Could not be read: %s", joined(batch.unreadable).c_str()));
            if (batch.items.empty() && batch.unsupported.empty() && batch.unreadable.empty() && batch.inProject.empty() && !drop.unreadable)
                in.notes.push_back(tr("There was no file to import."));
            if (!batch.inProject.empty() && in.reveal.empty()) in.reveal = batch.inProject.front(); // already here: shown
        }
        if (in.queue.empty()) finishFileImport();
    }
}

// One file: copied, or asked about when another file has its name
void Editor::stepFileImport() {
    FileImport& in = *m_fileImport;
    const std::string assets = asset::ModelCache::assetsRoot();
    while (!in.queue.empty() && in.asking.empty()) {
        const FileImport::Queued& next = in.queue.front();
        const std::string name = assetimport::nameOf(next.item.source);
        assetimport::Plan plan = assetimport::plan(next.item.source, assets, next.folder, next.item.sub);
        FileImport::Choice choice = in.forAll;
        if (!plan.unreadable && !plan.taken.empty() && choice == FileImport::Choice::Ask) {
            in.asking = plan.taken.front();
            return;
        }
        const bool taken = !plan.taken.empty();
        if (taken && choice == FileImport::Choice::Skip) {
            in.notes.push_back(trf("Skipped: %s", name.c_str()));
        } else {
            if (taken && choice == FileImport::Choice::KeepBoth) plan = assetimport::plan(next.item.source, assets, next.folder, next.item.sub, true);
            const std::string failed = plan.unreadable ? name : assetimport::apply(plan, assets, taken && choice == FileImport::Choice::Replace);
            if (!failed.empty()) {
                in.notes.push_back(trf("Could not import %s: %s can't be read or written", name.c_str(), failed.c_str()));
            } else {
                MEALKIT_INFO("Imported %s -> assets/%s (%zu files)", next.item.source.c_str(), plan.asset.c_str(), plan.copies.size());
                in.imported.push_back(plan.asset);
                in.reveal = plan.asset;
                const std::string home = assetimport::targetFolder(next.item.source, next.folder);
                if (!next.folder.empty() && home != next.folder) in.notes.push_back(trf("%s doesn't belong in %s, so it is at %s", name.c_str(), next.folder.c_str(), plan.asset.c_str()));
                if (plan.badModel) in.notes.push_back(trf("%s could not be read as glTF: files it uses were not brought along", name.c_str()));
                if (!plan.missing.empty()) in.notes.push_back(trf("%s uses files that are not there: %s", name.c_str(), joined(plan.missing).c_str()));
                if (!plan.refused.empty()) in.notes.push_back(trf("%s uses files that were not brought along (not a picture or buffer beside it): %s", name.c_str(), joined(plan.refused).c_str()));
                if (plan.character) in.characters.push_back(plan.asset);
            }
        }
        in.queue.pop_front();
        if (in.queue.empty()) finishFileImport();
        break; // a frame per file: the window keeps drawing through a large drop
    }
}

void Editor::finishFileImport() {
    FileImport& in = *m_fileImport;
    in.forAll = FileImport::Choice::Ask;
    m_assetScanTime = -1000.0; // the Assets window reads the folders again
    if (!in.reveal.empty()) revealAsset(in.reveal);
    in.reveal.clear();
    if (!in.imported.empty()) setStatus(trf("Imported %zu: %s", in.imported.size(), joined(in.imported).c_str()));
    if (in.notes.empty()) in.imported.clear();
    else in.report = true;
}

void Editor::drawFileImport() {
    FileImport& in = *m_fileImport;
    const ImGuiPopupFlags any = ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel;
    // Files can be dropped while one of these windows is open: it is answered first, then the new files are taken
    const char* reportTitle = trl("Import Files###ImportReport");
    const char* characterTitle = trl("Character Setup###ImportCharacter");
    const bool reportOpen = ImGui::IsPopupOpen(reportTitle), characterOpen = ImGui::IsPopupOpen(characterTitle);
    if (!in.queue.empty() && !reportOpen && !characterOpen) {
        stepFileImport();
        if (!in.queue.empty() && !in.asking.empty()) {
            const char* title = trl("Import Files###ImportClash");
            if (!ImGui::IsPopupOpen(title) && !ImGui::IsPopupOpen("", any)) ImGui::OpenPopup(title);
            ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
            if (ImGui::BeginPopupModal(title, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
                ImGui::TextUnformatted(trf("assets/%s is already there and is different.", in.asking.c_str()).c_str());
                ImGui::TextDisabled("%s", tr("Replacing can't be undone here."));
                static bool all = false;
                if (ImGui::IsWindowAppearing()) all = false;
                if (in.queue.size() > 1) ImGui::Checkbox(tr("Do the same for the other files of this drop"), &all);
                FileImport::Choice choice = FileImport::Choice::Ask;
                if (ImGui::Button(tr("Keep Both"))) choice = FileImport::Choice::KeepBoth;
                ImGui::SameLine();
                if (ImGui::Button(tr("Replace"))) choice = FileImport::Choice::Replace;
                ImGui::SameLine();
                if (ImGui::Button(tr("Skip")) || ImGui::IsKeyPressed(ImGuiKey_Escape)) choice = FileImport::Choice::Skip;
                if (choice != FileImport::Choice::Ask) {
                    const FileImport::Choice before = all ? choice : FileImport::Choice::Ask;
                    in.forAll = choice;
                    in.asking.clear();
                    const size_t left = in.queue.size();
                    stepFileImport(); // this file, with the answer
                    if (left > 1) in.forAll = before;
                    ImGui::CloseCurrentPopup();
                }
                ImGui::EndPopup();
            }
        }
        return;
    }

    if (in.report && !characterOpen) {
        const char* title = reportTitle;
        if (!ImGui::IsPopupOpen(title) && !ImGui::IsPopupOpen("", any)) ImGui::OpenPopup(title);
        ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
        if (ImGui::BeginPopupModal(title, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
            ImGui::PushTextWrapPos(ImGui::GetFontSize() * 38.0f);
            if (!in.imported.empty()) ImGui::TextWrapped("%s", trf("Imported %zu: %s", in.imported.size(), joined(in.imported).c_str()).c_str());
            for (const std::string& note : in.notes) {
                ImGui::Bullet();
                ImGui::SameLine();
                ImGui::TextUnformatted(note.c_str());
            }
            ImGui::PopTextWrapPos();
            if (ImGui::Button(tr("OK"), ImVec2(120, 0)) || ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
                in.report = false;
                in.notes.clear();
                in.imported.clear();
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
        return;
    }

    if (in.characters.empty() || m_mode != Mode::Edit) return;
    const std::string model = in.characters.front();
    const char* title = characterTitle;
    if (!ImGui::IsPopupOpen(title)) {
        if (ImGui::IsPopupOpen("", any)) return;
        m_tools = findTools(m_toolPaths); // MkRender may have been installed since the project opened
        in.step = FileImport::Step::Offer;
        in.failed = false;
        ImGui::OpenPopup(title);
    }
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    if (!ImGui::BeginPopupModal(title, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) return;
    bool close = false;
    const ToolInfo* tool = mkRender(m_tools);
    const bool running = in.step == FileImport::Step::Checking || in.step == FileImport::Step::Applying;
    if (running && !in.tool.poll(in.output)) {
        const bool ok = in.tool.exitCode() == 0 && in.output.find("CHARACTER ok") != std::string::npos;
        in.failed = !ok;
        in.step = in.step == FileImport::Step::Checking && ok ? FileImport::Step::Preview : FileImport::Step::Done;
    }
    const auto start = [&](bool dryRun) {
        in.output.clear();
        if (startSetup(in.tool, *tool, m_project.directory, model, dryRun)) {
            in.step = dryRun ? FileImport::Step::Checking : FileImport::Step::Applying;
        } else {
            in.output = std::string("CHARACTER FAIL ") + tr("MkRender could not be started with this file name. Set the model up in MkRender.");
            in.failed = true;
            in.step = FileImport::Step::Done;
        }
    };
    ImGui::TextUnformatted(trf("%s has a skeleton: it can be a character of the game.", model.c_str()).c_str());
    if (!tool) {
        ImGui::TextColored(color::kWarning, "%s", tr("Character Setup is part of MkRender, which is not installed. The model is in the project."));
        if (!mkcontract::installedManager().empty()) {
            if (ImGui::Button(tr("Install with MkManager"))) openManagerTools(), close = true;
            ImGui::SameLine();
        } else {
            ImGui::TextUnformatted(tr("Install MkRender with MkManager, then right-click the model in MkRender's Assets and choose Set up as a character."));
        }
        if (ImGui::Button(tr("Close"))) close = true;
    } else if (in.step == FileImport::Step::Offer) {
        ImGui::TextDisabled("%s", tr("MkRender's Character Setup makes it the player's character. It shows what it would change before it does."));
        if (ImGui::Button(tr("Check What Setup Would Change"))) start(true);
        ImGui::SameLine();
        if (ImGui::Button(tr("Not Now")) || ImGui::IsKeyPressed(ImGuiKey_Escape)) close = true;
    } else if (running) {
        ImGui::TextDisabled("%s", tr("MkRender is working..."));
    } else {
        drawSetupOutput(in.output, in.step == FileImport::Step::Preview);
        if (in.step == FileImport::Step::Preview) {
            const bool unsaved = m_tuningPanel.dirty();
            if (unsaved) ImGui::TextColored(color::kWarning, "%s", tr("Save the tuning first (Ctrl+S): the setup writes the same files."));
            ImGui::BeginDisabled(unsaved);
            if (ImGui::Button(tr("Set Up Character"))) start(false);
            ImGui::EndDisabled();
            ImGui::SameLine();
        }
        if (ImGui::Button(tr("Open in MkRender"))) launchTool(*tool, m_project.directory, model), close = true;
        ImGui::SameLine();
        if (ImGui::Button(in.step == FileImport::Step::Preview ? tr("Cancel") : tr("Close"))) close = true;
    }
    if (close) {
        if (in.tool.running()) in.tool.terminate();
        in.characters.erase(in.characters.begin());
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

} // namespace mealkit::editor
