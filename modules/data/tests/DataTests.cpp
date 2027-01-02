// Vendored copy of module-data v0.1.28; change it in that repo (tools\module.ps1 update), not here.
// Unit tests of the data module, built into the engine's mealkit_tests (engine repo builds only; docs/ENGINE_MODULES.md "Tests").
//   mealkit_tests --only data
#include <limits>
#include <atomic>

#include "mealkit/core/SystemRegistry.h"
#include "mealkit/core/Composition.h"
#include "mealkit/core/DetMath.h"
#include "mealkit/core/Hash.h"
#include "mealkit/core/Log.h"
#include "mealkit/core/Memory.h"
#include "mealkit/core/Random.h"
#include "mealkit/data/Tables.h"
#include "mealkit/data/TableCoedit.h"
#include "mealkit/data/TextTable.h"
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
#include "mealkit/sim/Commands.h"
#include "mealkit/sim/Movement.h"
#include "mealkit/sim/NavGrid.h"
#include "mealkit/sim/Pool.h"
#include "mealkit/sim/TickEvents.h"
#include "mealkit/sim/TickTimer.h"

#include "TestRegistry.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

using namespace mealkit;

namespace {

MEALKIT_STRUCT(TestKind) {
    MEALKIT_FIELD(f32, weight, 1.0f, "무게");
    MEALKIT_FIELD(std::string, title, "", "이름");
};

MEALKIT_STRUCT(TestItem) {
    MEALKIT_FIELD(u32, count, 1, "개수");
    MEALKIT_FIELD(RowRef<TestKind>, kind, "plain", "종류");
    MEALKIT_FIELD(Ticks, delay, Ticks::seconds(0.2f), "대기");
};

static_assert(reflect::hasStringField<TestItem>()); // RowRef contains an id string, so it isn't put in simulation state

MEALKIT_STRUCT(TestRanged) {
    MEALKIT_FIELD(f32, speed, 1.0f, "Speed|range=0..10");
    MEALKIT_FIELD(i32, level, 1, "Level|The level|range=1..5");
    MEALKIT_FIELD(Ticks, delay, Ticks::seconds(0.5f), "Delay|range=0..2");
    MEALKIT_FIELD(f32, plain, 99.0f, "Plain");
};

// Bulk edit by percentage: numbers are multiplied, everything else is left alone
TEST_CASE(data, table_scale) {
    data::TableData table;
    table.rowType = &reflect::typeOf<TestRanged>();
    table.ids = {"a"};
    table.rows.emplace_back(*table.rowType);
    TestRanged& row = *static_cast<TestRanged*>(table.rows[0].data());
    row.speed = 4.0f;
    row.level = 3;
    row.delay = Ticks::seconds(1.0f);
    std::string error;
    TEST_CHECK(data::scaleCell(table, 0, "speed", 1.25, &error) == data::ScaleResult::Changed && row.speed == 5.0f);
    TEST_CHECK(data::scaleCell(table, 0, "level", 1.5, &error) == data::ScaleResult::Changed && row.level == 5); // 4.5 rounds away from zero
    TEST_CHECK(data::scaleCell(table, 0, "delay", 0.5, &error) == data::ScaleResult::Changed && row.delay.toSeconds() == 0.5f);
    TEST_CHECK(data::scaleCell(table, 0, "speed", 1.0, &error) == data::ScaleResult::Unchanged);
    TEST_CHECK(data::scaleCell(table, 0, "level", 1.01, &error) == data::ScaleResult::Unchanged && row.level == 5); // 5.05 rounds back to 5
    TEST_CHECK(data::scaleCell(table, 0, "id", 2.0, &error) == data::ScaleResult::NotNumber);
    TEST_CHECK(data::scaleCell(table, 0, "nope", 2.0, &error) == data::ScaleResult::NotNumber);
    TEST_CHECK(data::scaleCell(table, 7, "speed", 2.0, &error) == data::ScaleResult::NotNumber);
}

// A field's range=min..max is checked on load and by the [Tables] panel's marks: warn only, the values stay as written
TEST_CASE(data, table_ranges) {
    const reflect::TypeInfo& type = reflect::typeOf<TestRanged>();
    double lo = 0.0, hi = 0.0;
    TEST_CHECK(data::fieldRange(*type.field("speed"), lo, hi) && lo == 0.0 && hi == 10.0);
    TEST_CHECK(data::fieldRange(*type.field("level"), lo, hi) && lo == 1.0 && hi == 5.0); // after a description
    TEST_CHECK(!data::fieldRange(*type.field("plain"), lo, hi));
    TestRanged row;
    TEST_CHECK(data::rowRangeWarnings(type, &row, "ok").empty());
    row.speed = 12.5f;
    row.level = 0;
    row.delay = Ticks::seconds(3.0f);
    row.plain = 1000.0f;
    const std::string text = data::rowRangeWarnings(type, &row, "bad");
    TEST_CHECK(text.find("bad: speed 12.5 is outside 0..10") != std::string::npos);
    TEST_CHECK(text.find("level 0 is outside 1..5") != std::string::npos);
    TEST_CHECK(text.find("delay 3 is outside 0..2") != std::string::npos);
    TEST_CHECK(text.find("plain") == std::string::npos);
    const f32 nan = std::numeric_limits<f32>::quiet_NaN();
    TEST_CHECK(!data::valueOutOfRange(*type.field("speed")->value, &nan, 0.0, 10.0));
    TEST_CHECK(row.speed == 12.5f); // nothing was clamped
}

// Asset path → project-relative file path. Source module assets are under that module's assets/ (docs/MODULES.md)
TEST_CASE(data, asset_file_path) {
    TEST_CHECK(assetFilePath("ui/hud.ui") == "assets/ui/hud.ui");
    TEST_CHECK(assetFilePath("modules/health/ui/bar.ui") == "modules/health/assets/ui/bar.ui");
    TEST_CHECK(assetFilePath("modules/inventory/tables/items.table") == "modules/inventory/assets/tables/items.table");
    TEST_CHECK(assetFilePath("modules/") == "assets/modules/");
    TEST_CHECK(assetFilePath("modules//x.ui") == "assets/modules//x.ui");
}

TEST_CASE(data, text_table) {
    using namespace mealkit::data;
    const std::string folder = nativePath(executableDirectory() + "/text_tables");
    removeFile(folder + "/hand/made.txt");
    createDirectories(folder);
    const std::string made = "# made by a tool\ncard/a\tname\t1\t2\ncard/a\tcost\t3\t4\ncard/b\tkeep\t5\t6\tone\ncard/b\tkeep\t7\t8\ttwo\ncard/c\tname\t9\t9\n";
    TEST_CHECK(writeTextFile(folder + "/made.txt", made));
    TEST_CHECK(writeTextFile(folder + "/own.txt", "# by hand\r\n1\tx\r\n\r\n2\ty\r\n"));
    std::string errors;
    const std::vector<TextTableInfo> infos = readTextTableInfos("@format text-tables 1\n# note\ntable\tmade.txt\ttools/make.py\tPlaces\nrows\t*\t2\ncolumn\tcard\t-\tits id\ncolumn\trole\n"
                                                                "column\tx\tpx\tleft\ntable\town.txt\t-\tOwn\nwhat\n", &errors);
    TEST_CHECK(infos.size() == 2 && errors == "9: expected table, rows or column (after a table and its rows): what");
    TEST_CHECK(infos[0].madeBy == "tools/make.py" && infos[0].kinds.size() == 1 && infos[0].kinds[0].keys == 2 && infos[0].kinds[0].columns[2].unit == "px");
    TEST_CHECK(infos[1].madeBy.empty() && infos[0].kinds[0].columns[0].unit.empty());
    TEST_CHECK(readTextTableInfos("table\tx\n", &errors).empty());

    TextTable t;
    TEST_CHECK(t.open(folder, infos[0]) && t.corrects() && !t.dirty() && t.rows().size() == 5 && !t.rows()[0].hand);
    TEST_CHECK(!t.canSet(0, 0) && !t.set(0, 1, "cost") && t.canSet(0, 2)); // the key stays
    TEST_CHECK(!t.set(0, 2, "1") && !t.dirty());                            // the same
    TEST_CHECK(t.set(1, 2, "3.5") && t.dirty() && t.text() == "key\t2\ncard/a\tcost\t3.5\t4\n");
    TEST_CHECK(t.rows().size() == 5 && t.rows()[1].hand && t.rows()[1].covers && t.rows()[1].cells[2] == "3.5" && !t.rows()[0].hand); // in its place
    TEST_CHECK(t.set(3, 3, "8\t8") && t.rows()[3].cells[3] == "8 8" && t.rows()[2].hand && t.rows()[2].cells[4] == "one"); // both rows of the key
    const std::string before = t.text();
    TEST_CHECK(t.remove(4) && t.rows().size() == 4 && t.removedCount() == 1 && t.restoreRemoved() && t.text() == before);
    TEST_CHECK(t.remove(2) && t.rows().size() == 4 && t.rows()[2].cells[4] == "two"); // one of two: the other stays
    TEST_CHECK(t.remove(2) && t.rows().size() == 3 && t.removedCount() == 1);         // the last one: a line leaves the made rows out
    TEST_CHECK(t.restoreRemoved() && t.rows().size() == 5 && !t.rows()[2].hand);
    TEST_CHECK(t.insert(t.rows().size(), {"card/d", "name", "1", "1"}) && t.rows().size() == 6 && t.rows()[5].hand && !t.rows()[5].covers);
    TEST_CHECK(t.set(5, 0, "card/e") && t.rows()[5].cells[0] == "card/e"); // a row of one's own has no key to keep
    TEST_CHECK(!t.set(5, 0, "#card"));
    TEST_CHECK(t.restore(1) && !t.rows()[1].hand && t.rows()[1].cells[2] == "3" && !t.restore(0));
    TEST_CHECK(t.save() && !t.dirty() && !t.changedOnDisk());
    std::string now;
    TEST_CHECK(readTextFile(folder + "/made.txt", now) && now == made); // the tool's file is never written
    TEST_CHECK(t.reload() && t.rows().size() == 6);
    t.setText(before); // undo
    TEST_CHECK(t.dirty() && t.rows()[1].cells[2] == "3.5" && t.text() == before);

    // Without a tool the table itself changes; comments, empty lines and line ends stay
    TEST_CHECK(t.open(folder, infos[1]) && !t.corrects() && t.set(0, 0, "3") && t.insert(0, {"5", "z"}) && t.remove(2));
    TEST_CHECK(t.text() == "# by hand\r\n3\tx\r\n5\tz\r\n\r\n");

    // The first cell can choose the key's length
    const std::vector<TextCells> rows{{"look", "a", "1", "x"}, {"look", "a", "2", "x"}, {"name", "n", "k"}}, hand{{"key", "look", "3"}, {"look", "a", "2", "y"}, {"name", "-"}};
    const std::vector<MergedRow> merged = mergeHandRows(rows, hand);
    TEST_CHECK(merged.size() == 2 && !merged[0].hand && merged[0].index == 0 && merged[1].hand && merged[1].index == 1);
}

// What the editor's crash recovery keeps of a text table (the changing file's path and text), put back after a restart
TEST_CASE(data, text_table_recovery) {
    using namespace mealkit::data;
    const std::string folder = nativePath(executableDirectory() + "/text_table_recovery");
    removeFile(folder + "/hand/made.txt");
    createDirectories(folder);
    const std::string made = "card/a\tcost\t3\ncard/b\tcost\t5\n";
    TEST_CHECK(writeTextFile(folder + "/made.txt", made));
    const TextTableInfo info = readTextTableInfos("@format text-tables 1\ntable\tmade.txt\ttools/make.py\tCosts\nrows\t*\t2\n")[0];
    TextTable before;
    TEST_CHECK(before.open(folder, info) && before.set(1, 2, "9") && before.dirty());
    const std::string file = before.path(), kept = before.text();
    TEST_CHECK(file == nativePath(folder + "/hand/made.txt") && !fileExists(file)); // nothing is written to keep it

    TextTable after; // the next start
    TEST_CHECK(after.open(folder, info) && !after.dirty() && after.path() == file && after.rows()[1].cells[2] == "5");
    after.setText(kept);
    TEST_CHECK(after.dirty() && after.rows().size() == 2 && after.rows()[1].hand && after.rows()[1].cells[2] == "9");
    std::string now;
    TEST_CHECK(after.save() && readTextFile(file, now) && now == kept);
    TEST_CHECK(readTextFile(folder + "/made.txt", now) && now == made);
}

TEST_CASE(data, table_coedit) {
    // Ops from the difference of two tables, applied to the first one, give the second (rows in the same order, cells the same)
    Pcg32 rng(7);
    const auto pick = [&](u32 n) { return static_cast<u32>(rng.next() % n); };
    const char* pool[] = {"a", "b", "c", "d", "e", "f", "g", "h"};
    const char* paths[] = {"weight", "title", "size.x", "size.y"};
    const auto randomTable = [&] {
        data::TableText t;
        for (const char* id : pool)
            if (pick(2)) {
                t.ids.push_back(id);
                t.rows.emplace_back();
                for (const char* p : paths)
                    if (pick(3)) t.rows.back().emplace_back(p, std::to_string(pick(5)));
            }
        for (size_t i = t.ids.size(); i > 1; --i) std::swap(t.ids[i - 1], t.ids[pick(static_cast<u32>(i))]); // order of rows changes (rows stay with their ids below)
        return t;
    };
    const auto cellsOf = [](const data::TableText& t, size_t i) {
        std::map<std::string, std::string> m;
        for (const auto& [p, v] : t.rows[i]) m[p] = v;
        return m;
    };
    int applied = 0;
    for (int round = 0; round < 300; ++round) {
        data::TableText before = randomTable(), after = randomTable();
        // rows keep their cells when only the order changes: build `after` rows from `before` where the id is shared half of the time
        for (size_t i = 0; i < after.ids.size(); ++i)
            for (size_t j = 0; j < before.ids.size(); ++j)
                if (after.ids[i] == before.ids[j] && pick(2)) after.rows[i] = before.rows[j];
        data::TableText now = before;
        const auto ops = data::diffTableOps("tables/t.table", before, after);
        bool allApplied = true;
        for (const auto& op : ops) allApplied = data::applyTableOp(now, op) && allApplied;
        TEST_CHECK(allApplied);
        TEST_CHECK(now.ids == after.ids);
        bool same = now.ids == after.ids && now.rows.size() == after.rows.size();
        for (size_t i = 0; same && i < after.ids.size(); ++i) same = cellsOf(now, i) == cellsOf(after, i);
        TEST_CHECK(same);
        applied += static_cast<int>(ops.size());
    }
    TEST_CHECK(applied > 300);
    // The rules drop what is not there; an open op is the server's, not the table's
    data::TableText t;
    t.ids = {"a"};
    t.rows = {{{"weight", "1"}}};
    TEST_CHECK(!data::applyTableOp(t, data::openTableOp("f", t)));
    data::TableText copy;
    TEST_CHECK(data::tableFromFileText("# x\n@format table 1\n\nrow a\nweight 1\n", copy) && copy.ids.size() == 1 && copy.rows[0][0].second == "1");
    TEST_CHECK(data::applyTableOp(t, data::replaceTableOp("f", copy)) && t.ids == copy.ids);
}

TEST_CASE(data, tuning_coedit) {
    // A tuning file is the lines outside any row: set and unset ops from the difference give the other file
    Pcg32 rng(11);
    const auto pick = [&](u32 n) { return static_cast<u32>(rng.next() % n); };
    const char* paths[] = {"speed", "gravity", "jump.height", "jump.count", "name", "tint.r"};
    const auto random = [&] {
        reflect::TextFields f;
        for (const char* p : paths)
            if (pick(2)) f.emplace_back(p, pick(4) ? std::to_string(pick(9)) : std::string());
        return f;
    };
    const auto asMap = [](const reflect::TextFields& f) { return std::map<std::string, std::string>(f.begin(), f.end()); };
    for (int round = 0; round < 200; ++round) {
        reflect::TextFields before = random(), after = random(), now = before;
        bool ok = true;
        for (const auto& op : data::diffTuningOps("game.tuning", before, after)) ok = data::applyTuningOp(now, op) && ok;
        TEST_CHECK(ok);
        TEST_CHECK(asMap(now) == asMap(after));
    }
    reflect::TextFields f = {{"speed", "3"}, {"name", ""}};
    TEST_CHECK(data::tuningFromDocText(data::tuningDocText(f)) == f);
}

TEST_CASE(data, tables) {
    const std::string dir = executableDirectory();
    // Files: writing and reading gives the same. Duplicate/invalid ids are dropped
    data::TableText text;
    text.ids = {"plain", "heavy"};
    text.rows = {{{"weight", "1"}, {"title", "Plain, \"basic\""}}, {{"weight", "4.5"}, {"title", "Heavy"}}};
    TEST_CHECK(data::writeTableText(dir + "/test_kinds.table", text, "TestKind"));
    std::string body;
    TEST_CHECK(readTextFile(dir + "/test_kinds.table", body));
    TEST_CHECK(writeTextFile(dir + "/test_kinds.table", body + "\nrow heavy\nweight 9\nrow bad id\nweight 2\n"));
    sim::Table<TestKind> kinds;
    TEST_CHECK(data::loadTable(kinds, "../build/does-not-exist.table") == false && kinds.size() == 0);
    data::TableData data;
    std::string warnings;
    TEST_CHECK(data::loadTableData(reflect::typeOf<TestKind>(), dir + "/test_kinds.table", data, &warnings));
    TEST_CHECK(data.ids.size() == 2 && data.ids[1] == "heavy" && !warnings.empty());
    TEST_CHECK(static_cast<const TestKind*>(data.rows[1].data())->weight == 4.5f);
    TEST_CHECK(static_cast<const TestKind*>(data.rows[0].data())->title == "Plain, \"basic\"");

    // Comments somebody wrote stay with their rows, and go with a deleted one
    {
        const std::string path = dir + "/test_kinds_comments.table";
        TEST_CHECK(writeTextFile(path, "# Mine\n@format table 1\n\n# one\n# more\nrow first\nweight 1\n# inside\ntitle A\n\n# two\nrow second\nweight 2\n\n# three\nrow third\nweight 3\n# end\n"));
        data::TableText table;
        TEST_CHECK(data::readTableText(path, table) && table.ids.size() == 3);
        table.ids = {"third", "first", "fresh"};
        table.rows = {{{"weight", "3"}}, {{"weight", "5"}}, {{"weight", "6"}}};
        TEST_CHECK(data::writeTableText(path, table, "TestKind") && readTextFile(path, body));
        TEST_CHECK(body == "# Mine\n@format table 1\n\n# three\nrow third\nweight 3\n\n# one\n# more\n# inside\nrow first\nweight 5\n\nrow fresh\nweight 6\n\n# end\n");
        TEST_CHECK(data::writeTableText(path, table, "TestKind") && readTextFile(path, warnings) && warnings == body);
        warnings.clear();
    }

    // A warning for a row names the line of its `row` line in the file
    {
        const std::string typoPath = dir + "/test_kinds_typo.table";
        TEST_CHECK(writeTextFile(typoPath, "# test\n\nrow first\nweight 1\n\nrow second\nweigth 2\n"));
        data::TableData typoData;
        std::string typoWarnings;
        TEST_CHECK(data::loadTableData(reflect::typeOf<TestKind>(), typoPath, typoData, &typoWarnings));
        TEST_CHECK(typoWarnings.find("row second (line 6): unknown field 'weigth'") != std::string::npos);
        data::TableText fromScratch; // built in memory: no line to name
        data::tableToText(typoData, fromScratch);
        TEST_CHECK(data::rowLabel("second", fromScratch.lines, 1) == "second");
    }

    // CSV: exporting and importing gives the same (cells with commas/quotes)
    TEST_CHECK(data::exportTableCsv(data, dir + "/test_kinds.csv"));
    data::TableData back;
    back.rowType = &reflect::typeOf<TestKind>();
    std::string error;
    TEST_CHECK(data::importTableCsv(back, dir + "/test_kinds.csv", &error));
    TEST_CHECK(back.ids == data.ids);
    for (size_t i = 0; i < back.rows.size(); ++i)
        TEST_CHECK(reflect::hashOf(*static_cast<const TestKind*>(back.rows[i].data())) ==
                   reflect::hashOf(*static_cast<const TestKind*>(data.rows[i].data())));
    // Matches by name even with different column order or unknown columns
    TEST_CHECK(writeTextFile(dir + "/test_kinds2.csv", "\xEF\xBB\xBFid,title,extra,weight\r\nx,\"multi\nline\",1,7\r\n"));
    TEST_CHECK(data::importTableCsv(back, dir + "/test_kinds2.csv", &error) && back.ids.size() == 1);
    TEST_CHECK(static_cast<const TestKind*>(back.rows[0].data())->weight == 7.0f);
    TEST_CHECK(static_cast<const TestKind*>(back.rows[0].data())->title == "multi\nline");
    TEST_CHECK(!data::importTableCsv(back, dir + "/test_kinds.table", &error)); // the first cell isn't id

    // Spreadsheet cells: TSV round trip with tabs, quotes and newlines in a cell; one cell set from text
    const std::vector<std::vector<std::string>> grid = {{"a\tb", "say \"hi\"", "line1\nline2"}, {"", "x", "y"}};
    TEST_CHECK(data::parseTsv(data::formatTsv(grid)) == grid);
    TEST_CHECK(data::parseTsv("1\t2\r\n3\t4").size() == 2 && data::parseTsv("1\t2\n").size() == 1); // Excel: CRLF, a last line without a newline
    TEST_CHECK(data::cellText(data, 1, "id") == "heavy" && data::cellText(data, 1, "weight") == "4.5");
    TEST_CHECK(data::setCellText(data, 1, "weight", "6", &error) && static_cast<const TestKind*>(data.rows[1].data())->weight == 6.0f);
    TEST_CHECK(!data::setCellText(data, 1, "weight", "abc", &error) && static_cast<const TestKind*>(data.rows[1].data())->weight == 6.0f);
    TEST_CHECK(!data::setCellText(data, 1, "id", "plain", &error) && data.ids[1] == "heavy"); // duplicate id
    TEST_CHECK(!data::setCellText(data, 1, "id", "bad id", &error) && data::setCellText(data, 1, "id", "heavier", &error) && data.ids[1] == "heavier");

    // CSV preview: changes by id, rows added and removed, and the traps of a spreadsheet save; nothing is changed by looking
    {
        const std::string before = data::cellText(data, 0, "weight");
        TEST_CHECK(writeTextFile(dir + "/test_kinds3.csv", "id,weight,title\r\nplain," + before + ",\"Plain, \"\"basic\"\"\"\r\nnew,1.13,fresh\r\n2-Jan,3,date\r\n"));
        data::CsvPreview preview;
        TEST_CHECK(data::previewTableCsv(data, dir + "/test_kinds3.csv", preview, &error));
        TEST_CHECK(preview.sameRows == 1 && preview.added.size() == 2 && preview.removed.size() == 1 && preview.removed[0] == "heavier");
        bool dateNote = false;
        for (const std::string& n : preview.notes) dateNote = dateNote || (n.find("2-Jan") != std::string::npos && n.find("date") != std::string::npos);
        TEST_CHECK(dateNote);
        TEST_CHECK(data.ids.size() == 2); // the preview left the table alone
        // a value rounded by the spreadsheet, and a number written another way
        TEST_CHECK(writeTextFile(dir + "/test_kinds4.csv", "id,weight,title\nplain,1.5,Plain\nheavier,6.00,Heavy\n"));
        TEST_CHECK(data::setCellText(data, 0, "weight", "1.4999", &error));
        TEST_CHECK(data::previewTableCsv(data, dir + "/test_kinds4.csv", preview, &error) && preview.changed.size() >= 1);
        bool rounded = false;
        for (const std::string& n : preview.notes) rounded = rounded || n.find("rounded") != std::string::npos;
        TEST_CHECK(rounded);
        // a file saved by a spreadsheet in the local code page is refused with the reason
        TEST_CHECK(writeTextFile(dir + "/test_kinds5.csv", "id,title\nx,\xC7\xD1\xB1\xDB\n"));
        TEST_CHECK(!data::previewTableCsv(data, dir + "/test_kinds5.csv", preview, &error) && error.find("UTF-8") != std::string::npos);
        TEST_CHECK(!data::importTableCsv(data, dir + "/test_kinds5.csv", &error));
    }

    // Row references: id → index, missing ids into the list
    sim::Table<TestKind> table;
    table.ids = {"plain", "heavy"};
    table.rows.resize(2);
    TestItem item;
    std::vector<std::string> missing;
    data::resolveRows(item, {data::tableIndex(table)}, &missing);
    TEST_CHECK(item.kind.index == 0 && missing.empty() && table.get(item.kind) == &table.rows[0]);
    TEST_CHECK(reflect::setFromText(reflect::typeOf<TestItem>(), &item, "kind", "heavy") && !item.kind.valid());
    data::resolveRows(item, {data::tableIndex(table)}, &missing);
    TEST_CHECK(item.kind.index == 1 && table.find("heavy") == 1 && table.find("nope") == kNoRow);
    item.kind.id = "nope";
    data::resolveRows(item, {data::tableIndex(table)}, &missing, "test: ");
    TEST_CHECK(!item.kind.valid() && missing.size() == 1 && missing[0].rfind("test: kind -> nope", 0) == 0);
    // Hashing by id (not by row index)
    TestItem a, b;
    b.kind.index = 5;
    TEST_CHECK(reflect::hashOf(a) == reflect::hashOf(b));
    b.kind.id = "heavy";
    TEST_CHECK(reflect::hashOf(a) != reflect::hashOf(b));
    reflect::ByteWriter w;
    reflect::saveStruct(reflect::typeOf<TestItem>(), &b, w);
    TestItem c;
    reflect::ByteReader r(w.data().data(), w.data().size());
    TEST_CHECK(reflect::loadStruct(reflect::typeOf<TestItem>(), &c, r) && c.kind.id == "heavy" && c.kind.index == 5);
}

} // namespace
