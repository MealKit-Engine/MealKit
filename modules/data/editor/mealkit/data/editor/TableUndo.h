// Vendored copy of module-data v0.1.24; change it in that repo (tools\module.ps1 update), not here.
#pragma once

#include "mealkit/data/SnapshotUndo.h"
#include "mealkit/data/Tables.h"

namespace mealkit::editor {

using TableUndo = data::SnapshotUndo<data::TableText>;

} // namespace mealkit::editor
