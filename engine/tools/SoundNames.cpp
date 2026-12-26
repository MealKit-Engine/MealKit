// Writes a C++ header with the names of assets/sounds.events, so a misspelled sound is a build error.
//   mealkit_soundnames <stamp> <sounds.events> <header>
// mealkit_add_game calls this before building the game (the header is mealkit_sounds.h on the view code's include path, never in the project).
// The header is written only when its text changes: turning a volume rebuilds no game code. What a name becomes: mkaudio/Names.h.
// Lines of the file that can't be read are reported and don't stop the build; the game reports them too.
#include <mkaudio/Events.h>
#include <mkaudio/Names.h>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace {

bool readFile(const std::string& path, std::string& out) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    out.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    return true;
}

bool writeFile(const std::string& path, const std::string& text) {
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    f << text;
    f.close();
    return !f.fail();
}

} // namespace

int main(int argc, char** argv) {
    if (argc != 4) {
        std::printf("usage: mealkit_soundnames <stamp> <sounds.events> <header>\n");
        return 2;
    }
    const std::string stamp = argv[1], events = argv[2], header = argv[3];
    std::string text;
    if (!readFile(events, text)) {
        std::printf("%s: error: cannot read file\n", events.c_str());
        return 1;
    }
    mkaudio::EventFile file;
    std::vector<mkaudio::ParseMessage> messages;
    const bool read = mkaudio::parseEvents(text, file, &messages);
    for (const mkaudio::ParseMessage& m : messages)
        if (m.error) std::printf("%s(%u): %s: %s\n", events.c_str(), m.line, read ? "warning" : "error", m.text.c_str());
    if (!read) {
        std::printf("%s: error: not a sound event file\n", events.c_str());
        return 1;
    }
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(header).parent_path(), ec);
    const std::string names = mkaudio::namesHeader(file);
    std::string old;
    if ((!readFile(header, old) || old != names) && !writeFile(header, names)) {
        std::printf("%s: error: cannot write file\n", header.c_str());
        return 1;
    }
    return writeFile(stamp, "ok\n") ? 0 : 1;
}
