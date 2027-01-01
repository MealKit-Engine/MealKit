#pragma once

#include <mkcontract/Write.h>

#include <string>
#include <string_view>
#include <vector>

// What is wrong with the text files the engine reads itself, found with the same readers the game uses: the [Text] window when it saves, and
// MkEditor --check-files, --check-file and --write. Tables have more to compare with (editor/TableFindings.h)
namespace mealkit::editor {

inline constexpr const char* kCheckedFiles[] = {".bindings", ".feedback", ".anim", ".cutscene", ".compose", ".luau"};

// label: the path the problems start with, "animation/pawn.anim"
void checkAssetText(std::string_view text, const std::string& label, std::vector<std::string>& problems);
// The same as findings: "<label>(<line>): <message>" gives the line
std::vector<mkcontract::Finding> assetTextFindings(std::string_view text, const std::string& label);

} // namespace mealkit::editor
