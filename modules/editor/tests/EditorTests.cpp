// Vendored copy of module-editor v0.2.71; change it in that repo (tools\module.ps1 update), not here.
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
#include "mealkit/editor/CodeEditorCommand.h"
#include "mealkit/editor/FuzzyMatch.h" // standard library only, so these two tests also run in the headless build
#include "mealkit/editor/UndoStack.h"

#include "TestRegistry.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

using namespace mealkit;

namespace {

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

} // namespace
