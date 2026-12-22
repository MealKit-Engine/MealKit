// Vendored copy of module-editor v0.2.75; change it in that repo (tools\module.ps1 update), not here.
#pragma once

// Which command line opens a file at a line in a code editor. Standard library only, so unit tests use it without the editor.
#include <cctype>
#include <initializer_list>
#include <string>

namespace mealkit::editor {

// The command line that opens file at line in a code editor, by the program's name (path and .exe/.cmd/.sh/"64" ignored):
//   devenv (Visual Studio)              /Edit "file" /Command "Edit.GoTo N"
//   rider, clion, idea, pycharm, ...    --line N "file"
//   zed, subl, sublime_text             "file:N"
//   kate                                -l N "file"
//   notepad++                           -nN "file"
//   anything else (code, codium, cursor, windsurf, ...)   -g "file:N"
struct CodeEditorCommand {
    std::string program; // the editor as set in preferences ("code" when empty)
    std::string args;
};
inline CodeEditorCommand codeEditorCommand(const std::string& editor, const std::string& file, int line) {
    CodeEditorCommand out;
    out.program = editor.empty() ? std::string("code") : editor;
    // Program name without folders and extension, lower case, no trailing "64" (rider64.exe)
    std::string name = out.program;
    if (const size_t slash = name.find_last_of("/\\"); slash != std::string::npos) name = name.substr(slash + 1);
    if (const size_t dot = name.rfind('.'); dot != std::string::npos && dot > 0) {
        std::string ext = name.substr(dot);
        for (char& ch : ext) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        if (ext == ".exe" || ext == ".cmd" || ext == ".bat" || ext == ".sh") name.resize(dot);
    }
    for (char& ch : name) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    if (name.size() > 2 && name.compare(name.size() - 2, 2, "64") == 0) name.resize(name.size() - 2);

    const std::string n = std::to_string(line);
    const std::string quoted = "\"" + file + "\"";
    auto oneOf = [&](std::initializer_list<const char*> names) {
        for (const char* candidate : names)
            if (name == candidate) return true;
        return false;
    };
    if (name == "devenv") out.args = "/Edit " + quoted + " /Command \"Edit.GoTo " + n + "\"";
    else if (oneOf({"rider", "clion", "idea", "pycharm", "webstorm", "goland", "rustrover", "phpstorm"})) out.args = "--line " + n + " " + quoted;
    else if (oneOf({"zed", "subl", "sublime_text"})) out.args = "\"" + file + ":" + n + "\"";
    else if (name == "kate") out.args = "-l " + n + " " + quoted;
    else if (name == "notepad++") out.args = "-n" + n + " " + quoted;
    else out.args = "-g \"" + file + ":" + n + "\""; // VS Code and its forks
    return out;
}

} // namespace mealkit::editor
