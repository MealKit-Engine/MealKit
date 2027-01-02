// Vendored copy of module-asset v0.39.0; change it in that repo (tools\module.ps1 update), not here.
#pragma once

#include "mealkit/asset/Terrain.h"
#include "mealkit/core/Math.h"

#include <cmath>
#include <string>
#include <vector>

// Scatter layers (scene kind scene::kTypeScatter): thousands of view-only copies of one model or a mix of several (grass, rocks, small props)
// painted onto terrain or floors in the editor. Not collision, not simulation state, not in the content hash.
// Instances live in a text file (assets/terrain/<scene>_<id>.scatter, "@format scatter 1", one "i x y z yaw scale" line each),
// grouped into square cells for drawing so far cells are skipped as a whole.
namespace mealkit::asset {

struct ScatterInstance {
    Vec3 position; // world
    f32 yaw = 0.0f;   // radians around y
    f32 scale = 1.0f; // uniform
};

inline constexpr f32 kScatterCellSize = 32.0f; // m

struct ScatterCell {
    Vec3 center; // xz center of the cell, y = mean height of its instances
    u32 first = 0, count = 0; // range in Scatter::order
};

struct Scatter {
    std::vector<ScatterInstance> items;
    // Draw grouping (rebuilt by groupScatter when items change)
    std::vector<u32> order; // item indices sorted by cell
    std::vector<ScatterCell> cells;
    bool grouped = false;
};

bool loadScatter(const std::string& file, Scatter& out, std::string& error);
bool saveScatter(const std::string& file, const Scatter& scatter, std::string& error);
void groupScatter(Scatter& scatter);

// Several models in one layer, and instances that lean with the ground (scene::ScatterFields models, modelWeight, align). Neither is in the
// instance file: both follow from where an instance stands. MkRender draws with the same sums (mkterrain, mkrender/Terrain.h): change both
struct ScatterModel {
    std::string model; // empty: the placeholder box (the first only)
    f32 weight = 1.0f; // its share against the others'; 0 or less: none
};
inline constexpr size_t kMaxScatterModels = 16; // the first one included
// The layer's `model` and `modelWeight`, then the entries of its `models`: "weight path|weight path|..." (a path alone weighs 1)
std::vector<ScatterModel> scatterModels(const std::string& first, f32 firstWeight, const std::string& more);
// Which of them stands there: by x and z to the millimeter the file has, so it stays when the heights change
size_t scatterPick(const std::vector<ScatterModel>& models, Vec3 position);

struct ScatterGround { // a terrain: its heights and box
    const Heightmap* map = nullptr;
    Vec3 center, size;
};
// The way up of an instance: straight up, turned toward the slope of the terrain it stands on by align (0..1). "Stands on": no more than
// 0.5 m above it, nor further under it than its size (1 m at least)
Vec3 scatterUp(const ScatterGround* grounds, size_t count, const ScatterInstance& at, f32 align);
Quat scatterRotation(Vec3 up, f32 yaw); // turned by yaw around y, then tipped until y is up

} // namespace mealkit::asset
