#pragma once

#include "mealkit/core/Types.h"

#include <string>
#include <string_view>
#include <vector>

// Format line of MealKit text formats (docs/CODING_MODEL.md "When a text file format changes", contract between tools).
// In every format the first line after the comment header is "@format <kind> <N>":
//   # MealKit table (SoundEvent). Edit it in the editor's [Tables] panel or import a CSV there.
//   @format table 1
// No line means version 1. Writers always write the latest version; when a format changes, bump N and add a migrate on the reading side.
// MealKit tools in other repos also recognize files by this line (even feedback.table/input.bindings that share extensions).
// Formats defined by a tool (MkAudio's assets/sounds.events = "audio-events") are read and written by that tool's runtime with the same rules.
namespace mealkit::text {

struct Format {
    const char* kind;
    u32 version; // latest version this engine writes
};

inline constexpr Format kProject{"project", 1};   // mealkit.project
inline constexpr Format kTuning{"tuning", 1};     // game.tuning, view.tuning
inline constexpr Format kSettings{"settings", 1}; // player settings settings.ini
inline constexpr Format kTable{"table", 1};       // *.table (rows of the same shape only, docs/DECISIONS.md 2026-11-28)
inline constexpr Format kScene{"scene", 6};       // *.scene (version 2: parent-relative values, 3: sky HDRI line, 4: post line, 5: folder line, 6: layer, prefab and override lines. Old "version N" lines are also read)
inline constexpr Format kPrefab{"prefab", 2};   // assets/prefabs/*.prefab (scene entity blocks only, scene/Scene.h savePrefab. 2: layer, prefab and override lines)
inline constexpr Format kScatter{"scatter", 1}; // assets/terrain/*.scatter (scatter brush instances, asset/Scatter.h)
inline constexpr Format kEffect{"effect", 2};     // assets/effects/*.fx (particle effects; read and written by mkfx, third_party/mkfx mkfx/Effect.h)
inline constexpr Format kUi{"ui", 1};             // *.ui, theme.ui
inline constexpr Format kStrings{"strings", 1};   // strings/<language>.txt
inline constexpr Format kTool{"tool", 1};         // tool manifest mealkit-tool.txt
inline constexpr Format kDesync{"desync", 1};     // desync dumps desync_*.txt (game/DesyncDump.h, tools\desync_diff.ps1)
inline constexpr Format kBindings{"bindings", 1}; // input.bindings and the player's changed bindings (input/Actions.h)
inline constexpr Format kFeedback{"feedback", 1}; // game.feedback (feedback/Feedback.h)
inline constexpr Format kAnim{"anim", 1};         // assets/animation/<set>.anim (asset/AnimStates.h)
inline constexpr Format kCutscene{"cutscene", 2}; // assets/cutscenes/<name>.cutscene (asset/Cutscene.h. 2: actors, objects, sounds, voice, effects, subtitles)
inline constexpr Format kDialogue{"dialogue", 1}; // assets/dialogue/*.dialogue (the dialogue source module reads them)
inline constexpr Format kCompose{"compose", 1};   // assets/game.compose (core/Composition.h)
inline constexpr Format kModelImport{"import", 1}; // <model file>.import (asset/CollisionImport.h; written by MkRender)

// "@format <kind> <N>" (no newline)
std::string formatLine(const Format& format);

// If line (trimmed) starts with "@", reads it as a format line and returns true. Puts the file's version in version.
// Warns with path if the kind differs, the version is newer than this engine, or the shape is wrong (for a newer version, reads only known keys).
bool readFormatLine(std::string_view line, const Format& expected, const std::string& path, u32& version);

// Floats written to text files: the shortest representation that reads back to the same float (0.4, 1e-05). Doesn't become 0.400000006 like %.9g.
// Writes values joined by spaces to out and returns the end (position of the null terminator). 16 bytes per value is enough for out.
char* writeFloats(char* out, size_t capacity, const f32* values, u32 count);
inline char* writeFloat(char* out, size_t capacity, f32 value) { return writeFloats(out, capacity, &value, 1); }

// ---------------------------------------------------------------- Line formats

// Reader for the line formats (bindings, feedback, anim, cutscene, dialogue): one statement per line, nesting by indentation.
// Skips blank lines, whole-line "#" comments and the "@format" line (checked against `format`). Tabs count as 4 spaces.
// Problems go to errors() as "path(line): message" so the editor can list them; loaders log them.
struct Line {
    u32 number = 0;        // 1-based line in the file
    u32 indent = 0;        // leading spaces
    std::string_view text; // without the indentation and trailing spaces
};

class LineReader {
public:
    LineReader(std::string_view source, const Format& format, std::string path);
    // Next statement line; false at the end
    bool next(Line& out);
    // Looks at the next statement line without taking it
    bool peek(Line& out);
    u32 version() const { return m_version; }
    const std::string& path() const { return m_path; }
    void error(const Line& line, const std::string& message);
    void error(u32 lineNumber, const std::string& message);
    std::vector<std::string>& errors() { return m_errors; }

private:
    std::string_view m_source;
    size_t m_pos = 0;
    u32 m_number = 0;
    Format m_format;
    std::string m_path;
    u32 m_version = 1;
    bool m_formatSeen = false;
    std::vector<std::string> m_errors;
};

// Named blocks, the shape of bindings and feedback files:
//   <keyword> <name> [args]
//     <field> <value>
// Fields keep file order. A later block with the same name replaces the earlier one (with an error). Returns false if there were problems.
struct Block {
    std::string name;
    std::string args; // rest of the header line after the name ("" if none)
    std::vector<std::pair<std::string, std::string>> fields;
    u32 line = 0;
};
bool readBlocks(std::string_view source, const Format& format, const std::string& path, std::string_view keyword, std::vector<Block>& out,
                std::vector<std::string>& errors);
// header: comment lines written before the format line ("" for none). Empty field values are left out.
std::string writeBlocks(const std::vector<Block>& blocks, const Format& format, std::string_view keyword, std::string_view header);

// First word of text (split at spaces); rest gets what follows, trimmed
std::string_view firstWord(std::string_view text, std::string_view& rest);
// Words split at spaces
void splitWords(std::string_view text, std::vector<std::string_view>& out);
bool parseNumber(std::string_view text, f32& out);
std::string_view trim(std::string_view text);

} // namespace mealkit::text
