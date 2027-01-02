// Unit tests of the editor module, built into the engine's mealkit_tests (engine repo builds only; docs/ENGINE_MODULES.md "Tests").
//   mealkit_tests --only editor
#include <limits>
#include <atomic>
#include <filesystem>

#include "mealkit/core/SystemRegistry.h"
#include "mealkit/core/Composition.h"
#include "mealkit/core/DetMath.h"
#include "mealkit/core/Hash.h"
#include "mealkit/core/Log.h"
#include "mealkit/core/Memory.h"
#include "mealkit/core/Random.h"
#if MEALKIT_TEST_FRONT // front end (bug reports, audio): not in the Linux/macOS headless build
#include "mealkit/platform/ProcessPool.h"
#include <chrono>
#include <thread>
#endif
#include "mealkit/core/Zip.h"
#include "mealkit/jobs/Jobs.h"
#include "mealkit/core/Clock.h"
#include "mealkit/platform/Socket.h"
#include "mealkit/core/Reflect.h"
#include "mealkit/core/TextFormat.h"
#include "mealkit/platform/Input.h"
#include "mealkit/platform/Pack.h"
#include "mealkit/platform/Paths.h"
#include "mealkit/editor/AssetImport.h"
#include "mealkit/platform/UriList.h"
#include "mealkit/editor/BalanceRounds.h"
#include "mealkit/editor/CodeEditorCommand.h"
#include "mealkit/editor/DiskState.h"
#include "mealkit/editor/EventGraph.h"
#include "mealkit/editor/RecoveryWork.h"
#include "mealkit/editor/RulesWatch.h"
#include "mealkit/editor/StartScene.h"
#include "mealkit/editor/FuzzyMatch.h" // standard library only, so these two tests also run in the headless build
#include "mealkit/editor/PortraitPose.h"
#include "mealkit/editor/TableFindings.h"
#include "mealkit/editor/UndoStack.h"

#include "TestRegistry.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

using namespace mealkit;

namespace write_test { // tables for write_findings
MEALKIT_STRUCT(Kind) {
    MEALKIT_FIELD(f32, weight, 1.0f, "Weight|kilograms|range=0..20");
    MEALKIT_FIELD(std::string, title, {}, "Title");
};
MEALKIT_STRUCT(Drop) {
    MEALKIT_FIELD(RowRef<Kind>, kind, {}, "Kind");
};
} // namespace write_test

namespace {

TEST_CASE(editor, balance_rounds) {
    editor::BalanceRounds r;
    TEST_CHECK(!r.add("STATE tick 5") && !r.add("ROUND 1") && r.finished == 0 && r.average() == 0.0 && r.rate(0) == 0.0);
    TEST_CHECK(r.add("ROUND 1 ticks 300 winner 0") && r.add("ROUND 2 ticks 100 winner 2\r") && r.add("ROUND 3 ticks 200 winner -") && r.add("ROUND 1 ticks 400 winner 0"));
    TEST_CHECK(r.finished == 4 && r.unwon == 1 && r.won(0) == 2 && r.won(1) == 0 && r.won(2) == 1);
    TEST_CHECK(r.average() == 250.0 && r.shortest == 100 && r.longest == 400 && r.rate(r.won(0)) == 50.0);
}

TEST_CASE(editor, balance_matches) {
    editor::BalanceRounds r;
    r.addMatch({"PICK 0 body 1", "PICK 1 body 2", "ROUND 1 ticks 300 winner 1", "ROUND 2 ticks 300 winner 0 slots 3", "EVENT Jump 4 2,2", "EVENT Break 0 0,0"});
    r.addMatch({"PICK 0 body 2", "ROUND 1 ticks 300 winner -", "EVENT Jump 0 0", "EVENT Break 0 0"});
    TEST_CHECK(r.matches == 2 && r.finished == 3 && r.choices["body 1"].picked == 1 && r.choices["body 1"].rounds == 2 && r.choices["body 1"].won == 1);
    TEST_CHECK(r.choices["body 2"].picked == 2 && r.choices["body 2"].rounds == 3 && r.choices["body 2"].won == 2);
    TEST_CHECK(r.events["Jump"].times == 4 && r.events["Jump"].matches == 1 && r.events["Break"].times == 0);
}

// A file edited on disk during play: its fields are not counted as play changes and Revert leaves them; the rest stay as they were
TEST_CASE(editor, play_start_after_reload) {
    const reflect::TextFields file = {{"a", "1"}, {"b", "2"}, {"list[0]", "3"}};
    const reflect::TextFields start = {{"a", "1"}, {"b", "20"}, {"list[0]", "3"}, {"list[1]", "4"}}; // b and list[1]: unsaved before play
    const reflect::TextFields edited = {{"a", "10"}, {"b", "2"}, {"list[0]", "3"}};
    const reflect::TextFields want = {{"a", "10"}, {"b", "20"}, {"list[0]", "3"}, {"list[1]", "4"}};
    TEST_CHECK(editor::playStartAfterReload(start, file, edited) == want);
    TEST_CHECK(editor::playStartAfterReload(start, file, file) == start);
    const reflect::TextFields shorter = {{"a", "1"}, {"b", "2"}}; // the file lost an element
    const reflect::TextFields kept = {{"a", "1"}, {"b", "20"}, {"list[1]", "4"}};
    TEST_CHECK(editor::playStartAfterReload(start, file, shorter) == kept);
}

// Which saved files a running match has to read again
TEST_CASE(editor, rules_watch) {
    const std::string dir = executableDirectory() + "/test_rules";
    createDirectories(dir + "/assets/tables");
    createDirectories(dir + "/assets/talk");
    writeTextFile(dir + "/assets/game.compose", "@format compose 1\n");
    writeTextFile(dir + "/assets/tables/a.table", "@format table 1\n");
    writeTextFile(dir + "/assets/tables/look.table", "@format table 1\n");
    writeTextFile(dir + "/assets/talk/one.talk", "1");
    const std::string before = projectRoot();
    setProjectRoot(dir);
    const reflect::TableList tables = {{&reflect::typeOf<write_test::Kind>(), "tables/a.table", 0},
                                       {&reflect::typeOf<write_test::Kind>(), "tables/look.table", reflect::kTableView}};
    systems::Info talk;
    talk.name = "talk";
    talk.fileFolder = "talk";
    talk.fileExtension = ".talk";
    const std::vector<systems::Info> list = {talk};
    editor::RulesWatch watch;
    watch.start(&tables, &list);
    TEST_CHECK(watch.changed().empty());
    const auto later = [&dir](const char* file, const char* text) { // file times can be as coarse as the system clock's tick
        const unsigned long long old = fileWriteTime(dir + file);
        for (int i = 0; i < 200 && fileWriteTime(dir + file) == old; ++i) {
            sleepSeconds(0.01);
            writeTextFile(dir + file, text);
        }
    };
    later("/assets/tables/look.table", "@format table 1\n\n"); // a view table: the game reads it by itself
    TEST_CHECK(watch.changed().empty());
    later("/assets/tables/a.table", "@format table 1\n\n");
    TEST_CHECK((watch.changed() == std::vector<std::string>{"tables/a.table"}) && watch.changed().empty());
    writeTextFile(dir + "/assets/talk/two.talk", "2");
    TEST_CHECK((watch.changed() == std::vector<std::string>{"talk/two.talk"}));
    std::remove((dir + "/assets/talk/one.talk").c_str());
    TEST_CHECK((watch.changed() == std::vector<std::string>{"talk/one.talk"}));
    setProjectRoot(before);
}

// A portrait of an avatar after Character Setup stands in its idle clip, not in the T pose it was modeled in
TEST_CASE(editor, portrait_pose) {
    asset::Model model;
    TEST_CHECK(editor::portraitPose(model, "").empty()); // no clips: as modeled
    model.clips.resize(2);
    model.clips[0].name = "run";
    model.clips[1].name = "wave";
    TEST_CHECK(editor::portraitPose(model, "").empty());
    model.clips[1].name = "Idle"; // a file's own spelling
    TEST_CHECK(editor::portraitPose(model, "") == "Idle");
    model.clips[0].name = "idle";
    TEST_CHECK(editor::portraitPose(model, "") == "idle");
    TEST_CHECK(editor::portraitPose(model, "wave 0.5") == "wave 0.5"); // what was asked for wins
}

TEST_CASE(editor, fuzzy_match) {
    using editor::fuzzyScore;
    TEST_CHECK(fuzzyScore("Save Scene", "") == 0);
    TEST_CHECK(fuzzyScore("Save Scene", "svsc") > 0);
    TEST_CHECK(fuzzyScore("Save Scene", "SAVE") > fuzzyScore("Save Scene", "ave"));
    TEST_CHECK(fuzzyScore("Save Scene", "xyz") == -1);
    TEST_CHECK(fuzzyScore("Save Scene", "cs") == -1); // order matters
    TEST_CHECK(fuzzyScore("\xEC\x94\xAC \xEC\xA0\x80\xEC\x9E\xA5", "\xE3\x85\x86\xE3\x85\x88") > 0); // ssi-eun jeo-jang by initials
}

TEST_CASE(editor, code_editor_command) {
    using editor::codeEditorCommand;
    const std::string f = "/p/a.cpp";
    TEST_CHECK(codeEditorCommand("", f, 7).program == "code");
    TEST_CHECK(codeEditorCommand("", f, 7).args == "-g \"/p/a.cpp:7\"");
    TEST_CHECK(codeEditorCommand("C:\\Tools\\Cursor.exe", f, 7).args == "-g \"/p/a.cpp:7\"");
    TEST_CHECK(codeEditorCommand("devenv.exe", f, 7).args == "/Edit \"/p/a.cpp\" /Command \"Edit.GoTo 7\"");
    TEST_CHECK(codeEditorCommand("C:\\JetBrains\\rider64.exe", f, 7).args == "--line 7 \"/p/a.cpp\"");
    TEST_CHECK(codeEditorCommand("/opt/clion/bin/clion.sh", f, 7).args == "--line 7 \"/p/a.cpp\"");
    TEST_CHECK(codeEditorCommand("zed", f, 7).args == "\"/p/a.cpp:7\"");
    TEST_CHECK(codeEditorCommand("kate", f, 7).args == "-l 7 \"/p/a.cpp\"");
    TEST_CHECK(codeEditorCommand("Notepad++.exe", f, 7).args == "-n7 \"/p/a.cpp\"");
    TEST_CHECK(codeEditorCommand("/usr/bin/rider", f, 7).program == "/usr/bin/rider"); // the program is kept as written
}

TEST_CASE(editor, undo_stack_steps) {
    editor::UndoStack<int> undo;
    undo.reset(1);
    int value = 2;
    undo.mark();
    undo.settle(true, [&] { return value; }); // still dragging: no step yet
    TEST_CHECK(!undo.canStep(true));
    undo.settle(false, [&] { return value; });
    TEST_CHECK(undo.canStep(true));
    int out = 0;
    TEST_CHECK(undo.step(true, out) && out == 1);
    TEST_CHECK(undo.step(false, out) && out == 2);
    TEST_CHECK(!undo.step(false, out));
    TEST_CHECK(undo.step(true, out) && out == 1);
    value = 3; // a new edit drops the redo side
    undo.mark();
    undo.settle(false, [&] { return value; });
    TEST_CHECK(!undo.canStep(false));
}

// What MkEditor --write says about a table's new text
TEST_CASE(editor, write_findings) {
    const std::string path = executableDirectory() + "/write_findings.table";
    const auto read = [&](const std::string& body, std::string* warnings = nullptr) {
        data::TableText text;
        TEST_CHECK(writeTextFile(path, "@format table 1\n" + body) && data::readTableText(path, text, warnings));
        return text;
    };
    std::string warnings;
    read("weight 1\nrow a\nrow a\nrow b!\n", &warnings);
    const auto lines = editor::tableLineFindings(warnings);
    TEST_CHECK(lines.size() == 3 && lines[0].line == 2 && lines[1].line == 4 && lines[2].line == 5 && lines[2].error);
    TEST_CHECK(editor::tableLineFindings("").empty());

    const std::string kinds = "row crate\nweight 2\nrow barrel\nweight 4\n";
    const std::vector<editor::ProjectTable> tables = {{{&reflect::typeOf<write_test::Kind>(), "tables/kinds.table", 0}, read(kinds)},
                                                      {{&reflect::typeOf<write_test::Drop>(), "tables/drops.table", 0}, read("row first\nkind barrel\n")}};
    const auto findings = [&](size_t table, const std::string& body) { return editor::tableRowFindings(tables, table, read(body)); };
    TEST_CHECK(findings(0, kinds).empty() && findings(1, "row first\nkind crate\nrow none\n").empty());
    const auto typo = findings(0, "row crate\nwieght 2\nrow barrel\n");
    TEST_CHECK(typo.size() == 1 && typo[0].error && typo[0].line == 2 && typo[0].text.find("wieght") != std::string::npos);
    const auto heavy = findings(0, "row crate\nweight 21\nrow barrel\n");
    TEST_CHECK(heavy.size() == 1 && !heavy[0].error);
    const auto gone = findings(0, "row crate\n"); // another table still names the barrel
    TEST_CHECK(gone.size() == 1 && gone[0].error && gone[0].text.find("tables/drops.table row first") != std::string::npos);
    TEST_CHECK(findings(1, "row first\nkind box\n").size() == 1);
}

// Crash recovery keeps a document as the text its file would get (mealkit/editor/RecoveryWork.h)
TEST_CASE(editor, recovery_keep) {
    const std::string project = nativePath(executableDirectory() + "/recovery_keep");
    createDirectories(project);
    const std::string file = nativePath(project + "/view.tuning"), none = nativePath(project + "/new.tuning");
    TEST_CHECK(writeTextFile(file, "# a comment\n"));
    std::remove(none.c_str());
    std::string scratch, out, now;
    const auto save = [&](const std::string& path) { // as the pages do: the file's own lines stay, values change
        scratch = path;
        std::string text;
        if (fileExists(path) && !readTextFile(path, text)) return false;
        return writeTextFile(path, text + "speed 2\n");
    };
    TEST_CHECK(editor::textAfterSave(project, file, out, save) && out == "# a comment\nspeed 2\n");
    TEST_CHECK(scratch != file && !fileExists(scratch));
    TEST_CHECK(readTextFile(file, now) && now == "# a comment\n"); // the project isn't touched
    TEST_CHECK(editor::textAfterSave(project, none, out, save) && out == "speed 2\n" && !fileExists(none));
    TEST_CHECK(!editor::textAfterSave(project, file, out, [](const std::string&) { return false; }));

    // A clean end removes what was kept only when nothing is waiting and every change was answered
    TEST_CHECK(editor::mayRemoveRecovery(false, false, false) && editor::mayRemoveRecovery(false, true, true));
    TEST_CHECK(!editor::mayRemoveRecovery(false, false, true) && !editor::mayRemoveRecovery(true, false, false) &&
               !editor::mayRemoveRecovery(true, true, false));
}

// Where each recovered file goes back to
TEST_CASE(editor, recovery_restore) {
    std::vector<std::string> got;
    bool typesLoaded = false;
    editor::RecoveryPages pages;
    pages.tuning = [&](int which, const std::string& text) {
        if (!typesLoaded || text == "unreadable") return false;
        got.push_back("tuning " + std::to_string(which) + " " + text);
        return true;
    };
    pages.projectSettings = [&](const std::string& text) {
        got.push_back("project " + text);
        return text != "unreadable";
    };
    pages.textTable = [&](const std::string& path, const std::string& text) {
        if (path != "content/hand/icons.txt") return false;
        got.push_back("text table " + text);
        return true;
    };
    pages.table = [&](const std::string& path, const std::string& text) {
        if (!typesLoaded || path != "assets/tables/items.table") return false;
        got.push_back("table " + text);
        return true;
    };
    pages.textEditor = [&](const std::string& path, const std::string& text) { got.push_back("editor " + path + " " + text); };

    std::vector<mkkit::RecoveryFile> files = {{"assets/game.tuning", "g"},          {"assets/view.tuning", "v"},
                                              {"assets/tables/items.table", "i"},   {"content/hand/icons.txt", "h"},
                                              {"mealkit.project", "p"},             {"assets/ui/hud.ui", "u"},
                                              {"content/hand/gone.txt", "x"}};
    editor::restoreRecovered(files, false, pages);
    // Before the game code: tuning and definition tables wait, everything else is back
    TEST_CHECK(files.size() == 3 && files[0].path == "assets/game.tuning" && files[1].path == "assets/view.tuning" && files[2].path == "assets/tables/items.table");
    TEST_CHECK(got == std::vector<std::string>({"text table h", "project p", "editor assets/ui/hud.ui u", "editor content/hand/gone.txt x"}));
    got.clear();
    typesLoaded = true;
    editor::restoreRecovered(files, true, pages);
    TEST_CHECK(files.empty() && got == std::vector<std::string>({"tuning 0 g", "tuning 1 v", "table i"}));

    // What no page can take is not dropped: into the text editor
    got.clear();
    files = {{"assets/game.tuning", "unreadable"}, {"assets/tables/old.table", "o"}, {"mealkit.project", "unreadable"}};
    editor::restoreRecovered(files, true, pages);
    TEST_CHECK(files.empty() && got == std::vector<std::string>({"editor assets/game.tuning unreadable", "editor assets/tables/old.table o",
                                                                 "project unreadable", "editor mealkit.project unreadable"}));
}

// A tuning file changed on disk (mealkit/editor/DiskState.h)
TEST_CASE(editor, disk_change) {
    using editor::DiskChange;
    editor::DiskState disk;
    disk.synced(10);
    TEST_CHECK(disk.look(10, false, false) == DiskChange::None && disk.look(10, true, false) == DiskChange::None);
    TEST_CHECK(disk.look(0, false, false) == DiskChange::None); // the file is gone
    TEST_CHECK(disk.look(11, false, false) == DiskChange::Reload);
    disk.synced(11);
    // Held (simulation values of a running match): read once the match ends
    TEST_CHECK(disk.look(12, false, true) == DiskChange::None && disk.look(12, false, false) == DiskChange::Reload);
    disk.synced(12);
    // With unsaved edits: asked once, and nothing is read until answered
    TEST_CHECK(disk.look(13, true, false) == DiskChange::Ask && disk.asking);
    TEST_CHECK(disk.look(13, true, false) == DiskChange::None && disk.look(14, false, false) == DiskChange::None && disk.asking);
    disk.synced(14); // "Keep mine" (or "Reload", or a save): the question is answered
    TEST_CHECK(!disk.asking && disk.look(14, true, false) == DiskChange::None);
    TEST_CHECK(disk.look(15, true, false) == DiskChange::Ask); // a later change asks again
}

// A start scene that isn't there (mealkit/editor/StartScene.h)
TEST_CASE(editor, missing_start_scene) {
    const std::string path = nativePath(executableDirectory() + "/missing_start.scene");
    std::remove(path.c_str());
    int loads = 0;
    bool readable = false;
    const auto load = [&](const std::string&) {
        ++loads;
        return readable;
    };
    TEST_CHECK(editor::openStartScene(path, load) == editor::StartScene::Missing && loads == 0);
    TEST_CHECK(!fileExists(path)); // no default scene in its place
    TEST_CHECK(editor::missingScene(path) && !editor::missingScene(""));
    TEST_CHECK(writeTextFile(path, "x"));
    TEST_CHECK(!editor::missingScene(path)); // back: Play is no longer refused
    TEST_CHECK(editor::openStartScene(path, load) == editor::StartScene::Broken && loads == 1);
    readable = true;
    TEST_CHECK(editor::openStartScene(path, load) == editor::StartScene::Loaded && loads == 2);
}

} // namespace

// The flow rows as a graph (mealkit/editor/EventGraph.h): one box per event, and edits of the table's text
TEST_CASE(editor, event_graph) {
    std::vector<systems::FlowRow> made(4);
    made[0].when = "matchflow.roundStart", made[0].run = "quest.start", made[0].with = "lanterns";
    made[1].when = "matchflow.roundStart", made[1].run = "dialogue.start", made[1].with = "guide.offer";
    made[2].when = "quest.completed", made[2].from = "lanterns", made[2].run = "quest.start", made[2].with = "return_home";
    made[3].when = "dialogue.event", made[3].from = "accept", made[3].run = "quest.count", made[3].with = "lanterns.1";
    std::vector<const systems::FlowRow*> rows;
    for (const systems::FlowRow& row : made) rows.push_back(&row);
    const editor::EventGraph graph = editor::buildEventGraph(rows, {{"quest.completed", "return_home"}, {"quest.completed", "lanterns"}},
                                                             [](const std::string& system, const std::string& with, const std::string& from) {
                                                                 return system == "dialogue" && with == "guide.offer" && from == "accept";
                                                             });
    TEST_CHECK(graph.events.size() == 4);
    TEST_CHECK(graph.events[0].rows == std::vector<size_t>({0, 1}) && graph.events[3].rows.empty());
    const auto leads = [&](size_t row, size_t event) {
        for (const editor::EventGraph::FollowUp& f : graph.followUps)
            if (f.row == row && f.event == event) return true;
        return false;
    };
    TEST_CHECK(graph.followUps.size() == 4);
    TEST_CHECK(leads(0, 1) && leads(1, 2) && leads(2, 3) && leads(3, 1)); // the last one: lanterns.1 is about lanterns

    // The same system alone is no reason for a line: scoring doesn't deal the teams again
    std::vector<systems::FlowRow> teams(3);
    teams[0].when = "matchflow.roundStart", teams[0].run = "teams.deal";
    teams[1].when = "teams.dealt", teams[1].run = "teams.score";
    teams[2].when = "teams.dealt", teams[2].run = "teams.score", teams[2].with = "red";
    TEST_CHECK(editor::buildEventGraph({&teams[0], &teams[1], &teams[2]}, {}, {}).followUps.empty());

    TEST_CHECK(editor::systemOf("objects.trigger.enter") == "objects.trigger" && editor::lastPart("objects.trigger.enter") == "enter");
    TEST_CHECK(editor::hasWord("<<event accept>>", "accept") && !editor::hasWord("accepted accept_1", "accept") && !editor::hasWord("x", ""));

    data::TableText table;
    TEST_CHECK(editor::addRow(table, "quest.completed", "lanterns", "quest.start", "return_home") == "lanterns_start");
    TEST_CHECK(editor::addRow(table, "matchflow.roundEnd", "", "matchflow.finishRound", "") == "roundEnd_finishRound");
    TEST_CHECK(editor::addRow(table, "quest.completed", "lanterns", "quest.start", "other") == "lanterns_start_2");
    TEST_CHECK(table.ids == std::vector<std::string>({"lanterns_start", "lanterns_start_2", "roundEnd_finishRound"})); // beside the same event's
    TEST_CHECK(table.rows[2].size() == 2);                                                                             // empty cells stay out
    TEST_CHECK(editor::setCell(table, "lanterns_start", "also", "a.b") && table.rows[0].size() == 5);
    TEST_CHECK(editor::setCell(table, "lanterns_start", "also", "") && table.rows[0].size() == 4 && !editor::setCell(table, "none", "also", "x"));
    TEST_CHECK(editor::removeRow(table, "lanterns_start") && !editor::removeRow(table, "lanterns_start") && table.rows.size() == 2);
}

namespace {

// A folder of its own under the system's temporary folder, with non-ASCII names, removed afterwards
struct DropSandbox {
    std::filesystem::path root, outside, assets;
    DropSandbox() {
        root = std::filesystem::temp_directory_path() / mkcontract::pathOf("mealkit_drop_한글_" + std::to_string(nowSeconds()));
        outside = root / "outside";
        assets = root / mkcontract::pathOf("project 프로젝트") / "assets";
        std::filesystem::create_directories(outside);
        std::filesystem::create_directories(assets);
    }
    ~DropSandbox() {
        std::error_code ec;
        std::filesystem::remove_all(root, ec);
    }
    std::string write(const std::string& name, const std::string& text) const {
        const std::string path = mkcontract::utf8Of(outside / mkcontract::pathOf(name));
        mkcontract::writeFile(path, text);
        return path;
    }
    std::string assetsDir() const { return mkcontract::utf8Of(assets); }
    std::string read(const std::string& asset) const {
        std::string text;
        mkcontract::readFile(mkcontract::utf8Of(assets / mkcontract::pathOf(asset)), text);
        return text;
    }
};

std::string glbOf(std::string json) {
    while (json.size() % 4) json += ' ';
    std::string glb = "glTF";
    const auto word = [&](size_t v) {
        for (int i = 0; i < 4; ++i) glb += static_cast<char>((v >> (8 * i)) & 0xFF);
    };
    word(2), word(20 + json.size() + 12), word(json.size()), word(0x4E4F534A);
    glb += json;
    word(4), word(0x004E4942);
    glb += "BINS";
    return glb;
}

} // namespace

TEST_CASE(editor, drop_target_folders) {
    namespace in = editor::assetimport;
    TEST_CHECK(in::homeFolder("a/Tree.GLB") == "models" && in::homeFolder("x.vrm") == "models" && in::homeFolder("x.JPG") == "textures");
    TEST_CHECK(in::homeFolder("sky.hdr") == "textures" && in::homeFolder("a.ogg") == "sounds" && in::homeFolder("a.ttf") == "fonts");
    TEST_CHECK(in::homeFolder("a.cube") == "lut" && in::homeFolder("a.prefab") == "prefabs");
    for (const char* no : {"a.fbx", "a.mp3", "a.txt", "a.bin", "noextension", "a.scene"}) TEST_CHECK(in::homeFolder(no).empty());
    TEST_CHECK(in::targetFolder("a.png", "ui/icons") == "ui/icons" && in::targetFolder("a.png", "sounds") == "textures");
    TEST_CHECK(in::targetFolder("a.jpg", "ui") == "textures" && in::targetFolder("a.wav", "voices/ko") == "voices/ko");
    TEST_CHECK(in::targetFolder("a.glb", "models/characters") == "models/characters" && in::targetFolder("a.glb", "") == "models");
}

TEST_CASE(editor, drop_uri_list) {
    unsigned other = 0;
    const std::vector<std::string> files = filesFromUriList("# comment\r\nfile:///tmp/a%20b/%ED%95%9C.png\r\nfile://localhost/x\r\nfile://here/y\r\nfile:/z\r\n"
                                                            "file://elsewhere/w\r\nhttps://example.com/a.png\r\n", "here", other);
    TEST_CHECK((files == std::vector<std::string>{"/tmp/a b/한.png", "/x", "/y", "/z"}) && other == 2);
}

TEST_CASE(editor, drop_copies_and_never_overwrites) {
    namespace in = editor::assetimport;
    const DropSandbox box;
    const std::string source = box.write("나무 그림.png", "first");
    box.write("나무 그림.png.import", "texturesize 512\n");
    in::Plan p = in::plan(source, box.assetsDir(), "");
    TEST_CHECK(p.asset == "textures/나무 그림.png" && p.taken.empty() && p.copies.size() == 2);
    TEST_CHECK(in::apply(p, box.assetsDir(), false).empty() && box.read("textures/나무 그림.png") == "first" && box.read("textures/나무 그림.png.import") == "texturesize 512\n");
    TEST_CHECK(std::filesystem::exists(mkcontract::pathOf(source))); // never moved
    TEST_CHECK(in::plan(source, box.assetsDir(), "").taken.empty()); // the same content: nothing to ask

    box.write("나무 그림.png", "second");
    p = in::plan(source, box.assetsDir(), "");
    TEST_CHECK(p.taken == std::vector<std::string>{"textures/나무 그림.png"});
    TEST_CHECK(!in::apply(p, box.assetsDir(), false).empty() && box.read("textures/나무 그림.png") == "first");
    const in::Plan both = in::plan(source, box.assetsDir(), "", {}, true);
    TEST_CHECK(both.asset == "textures/나무 그림_2.png" && both.taken.empty() && in::apply(both, box.assetsDir(), false).empty());
    TEST_CHECK(box.read("textures/나무 그림.png") == "first" && box.read("textures/나무 그림_2.png") == "second");
    TEST_CHECK(in::apply(p, box.assetsDir(), true).empty() && box.read("textures/나무 그림.png") == "second");
}

TEST_CASE(editor, drop_model_brings_its_files) {
    namespace in = editor::assetimport;
    const DropSandbox box;
    box.write("tree.bin", "buffer");
    box.write("textures/껍질 1.png", "bark");
    box.write("secret.key", "secret");
    const std::string source = box.write("tree.gltf", R"({"buffers":[{"uri":"tree.bin"},{"uri":"gone.bin"}],
        "images":[{"uri":"textures/%EA%BB%8D%EC%A7%88%201.png"},{"uri":"../secret.key"}], "asset":{"version":"2.0"}})");
    const in::Plan p = in::plan(source, box.assetsDir(), "");
    TEST_CHECK(p.asset == "models/tree.gltf" && !p.character && !p.badModel);
    TEST_CHECK(p.missing == std::vector<std::string>{"gone.bin"} && p.refused == std::vector<std::string>{"../secret.key"});
    TEST_CHECK(in::apply(p, box.assetsDir(), false).empty());
    TEST_CHECK(box.read("models/tree.bin") == "buffer" && box.read("textures/tree/껍질 1.png") == "bark");
    TEST_CHECK(box.read("models/tree.gltf").find("\"../textures/tree/껍질 1.png\"") != std::string::npos);
    TEST_CHECK(box.read("models/tree.gltf").find("\"tree.bin\"") != std::string::npos);

    // Another tree with the same file names: every taken name is asked about, and "keep both" changes the names inside the model too
    box.write("tree.bin", "other buffer");
    box.write("textures/껍질 1.png", "other bark");
    TEST_CHECK(in::plan(source, box.assetsDir(), "").taken.size() >= 2);
    const in::Plan both = in::plan(source, box.assetsDir(), "", {}, true);
    TEST_CHECK(both.asset == "models/tree_2.gltf" && both.taken.empty() && in::apply(both, box.assetsDir(), false).empty());
    TEST_CHECK(box.read("models/tree.bin") == "buffer" && box.read("models/tree_2.bin") == "other buffer" && box.read("textures/tree_2/껍질 1.png") == "other bark");
    TEST_CHECK(box.read("models/tree_2.gltf").find("\"tree_2.bin\"") != std::string::npos);
    TEST_CHECK(box.read("models/tree_2.gltf").find("\"../textures/tree_2/껍질 1.png\"") != std::string::npos);

    // A .glb that names a file, with a skeleton: the chunk lengths follow the new name
    box.write("skin.png", "skin");
    const std::string hero = box.write("hero.glb", glbOf(R"({"skins":[{"joints":[0]}],"images":[{"uri":"skin.png"}]})"));
    const in::Plan h = in::plan(hero, box.assetsDir(), "models/characters");
    TEST_CHECK(h.asset == "models/characters/hero.glb" && h.character && in::apply(h, box.assetsDir(), false).empty());
    const std::string glb = box.read(h.asset);
    std::vector<in::Named> named;
    bool skinned = false;
    TEST_CHECK(in::namedFiles(glb, named, skinned) && skinned && named.size() == 1 && named[0].uri == "../../textures/characters/hero/skin.png");
    size_t total = 0;
    for (int i = 0; i < 4; ++i) total |= static_cast<size_t>(static_cast<unsigned char>(glb[8 + static_cast<size_t>(i)])) << (8 * i);
    TEST_CHECK(total == glb.size() && glb.size() % 4 == 0 && glb.ends_with("BINS"));
}

TEST_CASE(editor, drop_folders_and_unsupported) {
    namespace in = editor::assetimport;
    const DropSandbox box;
    box.write("pack/trees/oak.gltf", R"({"buffers":[{"uri":"oak.bin"}],"images":[{"uri":"oak.png"}]})");
    box.write("pack/trees/oak.bin", "b");
    box.write("pack/trees/oak.png", "p");
    box.write("pack/readme.md", "r");
    box.write("pack/.hidden.png", "h");
    const std::string fbx = box.write("old.fbx", "f");
    const in::Batch b = in::gather({mkcontract::utf8Of(box.outside / "pack"), fbx, fbx + ".none"}, box.assetsDir());
    TEST_CHECK(b.items.size() == 1 && b.items[0].sub == "pack/trees" && !b.tooMany);
    TEST_CHECK((b.unsupported == std::vector<std::string>{"old.fbx", "readme.md"} || b.unsupported == std::vector<std::string>{"readme.md", "old.fbx"}));
    TEST_CHECK(b.unreadable.size() == 1 && b.inProject.empty());
    const in::Plan p = in::plan(b.items[0].source, box.assetsDir(), "", b.items[0].sub);
    TEST_CHECK(p.asset == "models/pack/trees/oak.gltf" && in::apply(p, box.assetsDir(), false).empty() && box.read("textures/pack/trees/oak/oak.png") == "p");
    const in::Batch again = in::gather({mkcontract::utf8Of(box.assets / "models")}, box.assetsDir());
    TEST_CHECK(again.items.empty() && again.inProject == std::vector<std::string>{"models"});
    for (size_t i = 0; i <= in::kMaxFiles; ++i) box.write("many/" + std::to_string(i) + ".png", "x");
    TEST_CHECK(in::gather({mkcontract::utf8Of(box.outside / "many")}, box.assetsDir()).tooMany);
}

TEST_CASE(editor, drop_command_quoting) {
    std::string out;
    TEST_CHECK(editor::assetimport::quoteArgument("a b$(x)'y", false, out) && out == "'a b$(x)'\\''y'");
    TEST_CHECK(editor::assetimport::quoteArgument("C:\\a b\\", true, out) && out == "\"C:\\a b\\\\\"");
    TEST_CHECK(!editor::assetimport::quoteArgument("%PATH%.glb", true, out));
}
