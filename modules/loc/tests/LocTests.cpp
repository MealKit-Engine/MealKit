// Vendored copy of module-loc v0.2.5; change it in that repo (tools\module.ps1 update), not here.
// Unit tests of the loc module, built into the engine's mealkit_tests (engine repo builds only; docs/ENGINE_MODULES.md "Tests").
//   mealkit_tests --only loc
#include <limits>
#include <atomic>
#include <chrono>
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
#include "mealkit/loc/Strings.h"
#include "mealkit/core/Clock.h"
#include "mealkit/platform/Socket.h"
#include "mealkit/core/Reflect.h"
#include "mealkit/core/TextFormat.h"
#include "mealkit/platform/Input.h"
#include "mealkit/platform/Pack.h"
#include "mealkit/platform/Paths.h"

#include "TestRegistry.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

using namespace mealkit;

namespace {

TEST_CASE(loc, strings_table) {
    const std::string oldRoot = projectRoot();
    const std::string dir = executableDirectory() + "/test_strings";
    createDirectories(dir + "/assets/strings");
    TEST_CHECK(writeTextFile(dir + "/assets/strings/ko.txt",
                             "# comment\nmenu.start = 시작\nhud.score = 점수 <1>{score}</1>점\nmulti = 한 줄\\n두 줄\nbad line\n"));
    TEST_CHECK(writeTextFile(dir + "/assets/strings/en.txt", "menu.start = Start\nhud.score = Score <1>{score}</1>\n"));
    setProjectRoot(dir);

    std::vector<loc::StringEntry> entries;
    std::string errors;
    TEST_CHECK(loc::readStringsFile(dir + "/assets/strings/ko.txt", entries, &errors) && entries.size() == 3);
    TEST_CHECK(errors.find("line 5") != std::string::npos && entries[2].value == "한 줄\n두 줄" && entries[2].line == 4);

    TEST_CHECK(writeTextFile(dir + "/assets/strings/editor.ko.txt", "Jump power (m/s) = 점프 힘 (m/s)\n")); // the editor's, not a language of the game

    loc::Strings s;
    s.load("en", "ko");
    TEST_CHECK(s.language() == "en" && s.get("menu.start") == "Start");
    TEST_CHECK(s.format("hud.score", {{"score", "12"}}) == "Score <1>12</1>");
    TEST_CHECK(s.get("multi") == "한 줄\n두 줄"); // if missing in en, the default language (ko)
    TEST_CHECK(s.get("no.such") == "no.such" && !s.has("no.such") && s.has("multi")); // the key name if missing
    const std::vector<std::string> langs = s.languages();
    TEST_CHECK(langs.size() == 2 && langs[0] == "en" && langs[1] == "ko");
    TEST_CHECK(loc::validStringKey("menu.start") && loc::validStringKey("Layer_1-b") && !loc::validStringKey("1abc") &&
               !loc::validStringKey("a b"));
    // Asset overlays: their text over the project's, the later folder first; pictures too, but nothing else
    const std::vector<std::string> oldOverlays = assetOverlays();
    for (const char* mod : {"/mod_a", "/mod_b"}) createDirectories(dir + mod + "/strings"), createDirectories(dir + mod + "/textures/x");
    createDirectories(dir + "/assets/textures/x");
    TEST_CHECK(writeTextFile(dir + "/mod_a/strings/en.txt", "menu.start = A\nmod.only = From A\n"));
    TEST_CHECK(writeTextFile(dir + "/mod_b/strings/en.txt", "menu.start = B\n"));
    for (const char* file : {"/assets/textures/x/p.png", "/assets/textures/x/q.png", "/mod_a/textures/x/p.png", "/mod_a/textures/x/new.png", "/mod_a/ui.txt", "/assets/ui.txt"})
        TEST_CHECK(writeTextFile(dir + file, file));
    setAssetOverlays({dir + "/mod_a", dir + "/mod_b"});
    s.update(1.0); // the running table takes them up by itself
    TEST_CHECK(s.get("menu.start") == "B" && s.get("mod.only") == "From A" && s.get("multi") == "한 줄\n두 줄");
    TEST_CHECK(findAssetFile("textures/x/p.png") == dir + "/mod_a/textures/x/p.png" && findAssetFile("textures/x/new.png") == dir + "/mod_a/textures/x/new.png");
    TEST_CHECK(findAssetFile("textures/x/q.png").find("/assets/textures/x/q.png") != std::string::npos);
    TEST_CHECK(findAssetFile("ui.txt").find("/assets/ui.txt") != std::string::npos && findAssetFile("textures/../ui.txt").find("mod_") == std::string::npos);
    setAssetOverlays({dir + "/mod_a"});
    s.update(1.0);
    TEST_CHECK(s.get("menu.start") == "A");
    TEST_CHECK(writeTextFile(dir + "/mod_a/strings/en.txt", "menu.start = A, saved again\n"));
    std::filesystem::last_write_time(dir + "/mod_a/strings/en.txt", std::filesystem::file_time_type::clock::now() + std::chrono::seconds(5)); // Windows can give both writes the same time
    s.update(1.0);
    TEST_CHECK(s.get("menu.start") == "A, saved again" && !s.has("mod.only"));
    setAssetOverlays({});
    s.update(1.0);
    TEST_CHECK(s.get("menu.start") == "Start");
    setAssetOverlays(oldOverlays);
    setProjectRoot(oldRoot);
}

} // namespace
