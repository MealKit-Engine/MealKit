// Broken project files, recordings, packs and archives into the engine's readers: nothing may crash or hang. Options in mkcontract/Fuzz.h
// (mealkit_fuzz --fuzz-seconds 600 for a longer run). The tools fuzz their own readers in their repositories.
#include <mealkit/asset/AnimStates.h>
#include <mealkit/asset/Cutscene.h>
#include <mealkit/core/Composition.h>
#include <mealkit/core/TextFormat.h>
#include <mealkit/core/Zip.h>
#include <mealkit/data/Tables.h>
#if MEALKIT_FUZZ_FRONT // not in the headless build (the blocks target still reads .feedback blocks there)
#include <mealkit/feedback/Feedback.h>
#endif
#include <mealkit/game/Gym.h>
#include <mealkit/game/InputRecord.h>
#include <mealkit/game/ProjectSettings.h>
#include <mealkit/game/Scenario.h>
#include <mealkit/loc/Strings.h>
#include <mealkit/platform/Pack.h>
#include <mealkit/platform/System.h>

#include <mkcontract/Files.h>
#include <mkcontract/Fuzz.h>

#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>

using namespace mealkit;

namespace {

// For the readers that only take a path
std::string onDisk(std::string_view in, const char* name) {
    static const std::filesystem::path folder = [] { // not where it was started, which can be the repository
        const std::filesystem::path f = std::filesystem::temp_directory_path() / ("mealkit_fuzz_" + std::to_string(processId()));
        std::filesystem::create_directories(f);
        std::atexit([] {
            std::error_code ec;
            std::filesystem::remove_all(std::filesystem::temp_directory_path() / ("mealkit_fuzz_" + std::to_string(processId())), ec);
        });
        return f;
    }();
    const std::string path = mkcontract::utf8Of(folder / name);
    if (!mkcontract::writeFile(path, in)) std::abort();
    return path;
}

void blocks(std::string_view in) {
    for (const text::Format& format : {text::kBindings, text::kFeedback}) {
        std::vector<text::Block> out;
        std::vector<std::string> errors;
        text::readBlocks(in, format, "a", format.kind == text::kBindings.kind ? "action" : "reaction", out, errors);
    }
}

#if MEALKIT_FUZZ_FRONT
void feedbackFile(std::string_view in) {
    std::vector<std::string> names, errors;
    std::vector<feedback::Reaction> reactions;
    feedback::readFeedback(in, "a.feedback", names, reactions, errors);
}
#endif

void compose(std::string_view in) {
    systems::Composition out;
    std::vector<std::string> errors;
    systems::parseComposition(in, "a.compose", out, errors);
}

void anim(std::string_view in) {
    asset::AnimStates sets;
    std::vector<std::string> errors;
    sets.parse(in, "a.anim", "a", errors);
}

void cutscene(std::string_view in) {
    asset::Cutscenes scenes;
    std::vector<std::string> errors;
    scenes.parse(in, "a.cutscene", "a", errors);
}

void recording(std::string_view in) {
    game::InputRecording out;
    std::string error;
    game::loadInputRecording(onDisk(in, "a.rec"), out, error);
}

void scenario(std::string_view in) {
    game::Scenario out;
    std::string error;
    game::loadScenario(onDisk(in, "a.scenario"), out, error);
}

void project(std::string_view in) {
    game::ProjectFile out;
    std::string error;
    game::loadProjectFile(onDisk(in, "mealkit.project"), out, &error);
}

void strings(std::string_view in) {
    std::vector<loc::StringEntry> out;
    std::string errors;
    loc::readStringsFile(onDisk(in, "strings.txt"), out, &errors);
}

void table(std::string_view in) {
    data::TableText out;
    std::string warnings;
    data::readTableText(onDisk(in, "a.table"), out, &warnings);
}

void zip(std::string_view in) {
    std::vector<ZipEntry> out;
    std::string error;
    readZip(onDisk(in, "a.zip"), out, error);
}

void packs(std::string_view in) {
    PackManifest out;
    std::string error;
    readPackManifest(onDisk(in, "a.mkpak"), out, error);
    readManifestFile(onDisk(in, "mod.txt"), "a", out, error);
}

void gym(std::string_view in) {
    game::gym::Request out;
    std::string error;
    game::gym::parseRequest(std::string(in), out, error);
}

} // namespace

std::vector<mkcontract::fuzz::Target> mkcontract::fuzz::targets() {
    return {{"blocks", blocks, {"@format bindings 1\naction jump button\n    key Space\n    pad A\naction move axis2\n    keys W S A D\n"}},
#if MEALKIT_FUZZ_FRONT
            {"feedback", feedbackFile, {"@format feedback 1\nreaction Hit\n    sound hit\n    shake 0.2 0.1\n    particles 8\n        color 0 #FFFFFF 1 #FF000000\n        size 0 1 1 0\n"}},
#endif
            {"compose", compose, {"@format compose 1\nkind Crate\n    use health\n        max 5\norder health\nflow door\n    when opened\n        do say hello\n"}},
            {"anim", anim, {"@format anim 1\nstate idle\n    clip Idle\n    loop\n    to run when speed > 0.1 blend 0.2\nstate run\n    clip Run\n    to idle when speed <= 0.1\n",
                           "@format anim 1\nstate idle\n  clip Idle\n  -> run if speed > 0.1 and !down\nstate run\n  blend speed\n    Walk 1\n    Run 3\n  event 0.5 Step\n  -> idle if speed < 0.1\n"
                           "layer upper\n  mask spine\n  mask head 0.5\n  weight aiming\nstate none\n  empty\n  -> shoot on fire\nstate shoot\n  clip Shoot\n  loop false\n  -> none if end\n"
                           "layer aim\n  additive Aim\nstate aim\n  blend yaw pitch\n    Left -1 0\n    Up 0 1\n"}},
            {"cutscene", cutscene, {"@format cutscene 1\nlength 4\ncamera 0 pos 0 1 2 look 0 0 0\ncamera 4 pos 2 1 2 look 0 0 0\nat 1 sound door\nat 2 caption hello 1.5\n"
                                    , "@format cutscene 2\nhidePlayers true\nactor Mina models/a.vrm\n  key 0 1 0 3 turn 0 180 0 scale 2\n  straight\n  anim 0 walk blend 0.3\n  face 2 happy 1\n"
                                      "object Big Gate\n  hide 3\n  show 5\nsound 0.5 door for 2 at Big Gate\nvoice 1 hi at Mina\neffect 2 spark for 3 at Mina\nsubtitle 3 2.5 Mina: cut.hello\n"}},
            {"recording", recording, {std::string("MKINPUT1\3\0\0\0\1\0\0\0", 16) + std::string(64, '\0')}},
            {"scenario", scenario, {"seed 4\nscene a.scene\nticks 100\ntick 10 slots[0].falls == 3\ntick 2s score >= 1\n"}},
            {"project", project, {"@format project 1\nname Game\nengine 0.9\nstartScene a.scene\n"}},
            {"strings", strings, {"@format strings 1\nmenu.play = Play\nmenu.back = Back {0}\\n\n"}},
            {"table", table, {"@format table 1\nname\tspeed\tpos\nhero\t2.5\t0 1 0\n", "name speed\nhero 2\n"}},
            {"zip", zip, {std::string("PK\5\6", 4) + std::string(18, '\0')}},
            {"pack", packs, {"name A\nversion 1\nengine 0.9\n", std::string("MKPACK\0\0", 8) + std::string(32, '\0')}},
            {"gym", gym, {R"({"cmd":"step","actions":[[0,1,0.5]],"repeat":2,"seed":7})"}}};
}

MKCONTRACT_FUZZ_MAIN
