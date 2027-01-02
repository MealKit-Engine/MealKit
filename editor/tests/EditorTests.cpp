// Unit tests of the editor module, built into the engine's mealkit_tests (engine repo builds only; docs/ENGINE_MODULES.md "Tests").
//   mealkit_tests --only editor
#include <limits>
#include <atomic>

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
#include "mealkit/editor/BalanceRounds.h"
#include "mealkit/editor/CodeEditorCommand.h"
#include "mealkit/editor/EventGraph.h"
#include "mealkit/editor/RulesWatch.h"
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
