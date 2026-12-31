#pragma once

#include <mkcontract/Write.h>

#include <string>

namespace mealkit::editor {

// MkEditor --write <tables/x.table> --from <text file> and --undo-write: a table changed without a window, after a check with the project's game
// code (docs/CONTRACT.md of MealKit-Contract, "Writing asset files"). --check-files and --check-file: the same check of the tables that are there
// ("Checking files"). The files of project/FileCheck.h too: input.bindings, game.feedback, *.anim, *.cutscene and game.compose. Gives the exit code
int writeTable(mkcontract::WriteJob& job, const std::string& engineDirectory);

} // namespace mealkit::editor
