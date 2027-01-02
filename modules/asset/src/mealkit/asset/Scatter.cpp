// Vendored copy of module-asset v0.39.0; change it in that repo (tools\module.ps1 update), not here.
#include "mealkit/asset/Scatter.h"

#include "mealkit/core/TextFormat.h"
#include "mealkit/platform/Paths.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace mealkit::asset {

bool loadScatter(const std::string& file, Scatter& out, std::string& error) {
    FILE* f = openFile(file, "rb");
    if (!f) {
        error = "cannot open " + file;
        return false;
    }
    out = {};
    char line[256];
    bool format = false;
    while (fgets(line, sizeof(line), f)) {
        if (line[0] == '#' || line[0] == '\n' || line[0] == '\r') continue;
        if (!format) {
            u32 version = 0;
            std::string_view text(line);
            while (!text.empty() && (text.back() == '\n' || text.back() == '\r')) text.remove_suffix(1);
            if (!text::readFormatLine(text, text::kScatter, file, version)) {
                fclose(f);
                error = "not a scatter file";
                return false;
            }
            format = true;
            continue;
        }
        ScatterInstance s;
        if (std::sscanf(line, "i %f %f %f %f %f", &s.position.x, &s.position.y, &s.position.z, &s.yaw, &s.scale) == 5)
            out.items.push_back(s);
    }
    fclose(f);
    return true;
}

bool saveScatter(const std::string& file, const Scatter& scatter, std::string& error) {
    FILE* f = openFile(file, "wb");
    if (!f) {
        error = "cannot write " + file;
        return false;
    }
    fprintf(f, "# MealKit scatter layer: i x y z yaw scale (painted in the editor, view only)\n%s\n",
            text::formatLine(text::kScatter).c_str());
    for (const ScatterInstance& s : scatter.items)
        fprintf(f, "i %.3f %.3f %.3f %.3f %.3f\n", s.position.x, s.position.y, s.position.z, s.yaw, s.scale);
    const bool ok = fflush(f) == 0;
    fclose(f);
    if (!ok) error = "cannot write " + file;
    return ok;
}

void groupScatter(Scatter& scatter) {
    auto key = [](const ScatterInstance& s) {
        const i64 cx = static_cast<i64>(std::floor(s.position.x / kScatterCellSize));
        const i64 cz = static_cast<i64>(std::floor(s.position.z / kScatterCellSize));
        return (cz << 32) ^ (cx & 0xFFFFFFFF);
    };
    scatter.order.resize(scatter.items.size());
    for (u32 i = 0; i < scatter.order.size(); ++i) scatter.order[i] = i;
    std::sort(scatter.order.begin(), scatter.order.end(),
              [&](u32 a, u32 b) { return key(scatter.items[a]) < key(scatter.items[b]); });
    scatter.cells.clear();
    for (u32 i = 0; i < scatter.order.size();) {
        const i64 k = key(scatter.items[scatter.order[i]]);
        ScatterCell cell;
        cell.first = i;
        f32 y = 0.0f;
        while (i < scatter.order.size() && key(scatter.items[scatter.order[i]]) == k) y += scatter.items[scatter.order[i++]].position.y;
        cell.count = i - cell.first;
        const ScatterInstance& s = scatter.items[scatter.order[cell.first]];
        cell.center = {(std::floor(s.position.x / kScatterCellSize) + 0.5f) * kScatterCellSize, y / static_cast<f32>(cell.count),
                       (std::floor(s.position.z / kScatterCellSize) + 0.5f) * kScatterCellSize};
        scatter.cells.push_back(cell);
    }
    scatter.grouped = true;
}

namespace {
u64 mixBits(u64 v) { // splitmix64
    v += 0x9E3779B97F4A7C15ull;
    v = (v ^ (v >> 30)) * 0xBF58476D1CE4E5B9ull;
    v = (v ^ (v >> 27)) * 0x94D049BB133111EBull;
    return v ^ (v >> 31);
}
} // namespace

std::vector<ScatterModel> scatterModels(const std::string& first, f32 firstWeight, const std::string& more) {
    std::vector<ScatterModel> out{{first, firstWeight}};
    for (size_t at = 0; at < more.size() && out.size() < kMaxScatterModels;) {
        const size_t end = std::min(more.find('|', at), more.size());
        std::string one = more.substr(at, end - at);
        at = end + 1;
        one.erase(0, one.find_first_not_of(" \t"));
        one.erase(one.find_last_not_of(" \t\r\n") + 1);
        if (one.empty()) continue;
        ScatterModel m{one, 1.0f};
        const size_t space = one.find(' ');
        if (space != std::string::npos) {
            char* stop = nullptr;
            const f32 weight = std::strtof(one.c_str(), &stop);
            if (stop == one.c_str() + space) m = {one.substr(one.find_first_not_of(' ', space)), weight};
        }
        out.push_back(std::move(m));
    }
    return out;
}

size_t scatterPick(const std::vector<ScatterModel>& models, Vec3 position) {
    if (models.size() < 2) return 0;
    double total = 0.0;
    for (const ScatterModel& m : models) total += m.weight > 0.0f ? static_cast<double>(m.weight) : 0.0;
    const auto millimeters = [](f32 v) { return static_cast<u64>(std::llrint(static_cast<double>(v) * 1000.0)); }; // as "%.3f" rounds
    const u64 hash = mixBits(mixBits(millimeters(position.x)) ^ millimeters(position.z));
    const double spot = static_cast<double>(hash >> 40) / 16777216.0 * total;
    double sum = 0.0;
    size_t last = 0;
    for (size_t i = 0; i < models.size(); ++i) {
        if (!(models[i].weight > 0.0f)) continue;
        sum += static_cast<double>(models[i].weight);
        last = i;
        if (spot < sum) return i;
    }
    return last;
}

Vec3 scatterUp(const ScatterGround* grounds, size_t count, const ScatterInstance& at, f32 align) {
    Vec3 up{0.0f, 1.0f, 0.0f};
    if (!(align > 0.0f)) return up;
    const Vec3 p = at.position;
    const ScatterGround* on = nullptr;
    f32 height = 0.0f, nearest = 0.0f;
    for (size_t i = 0; i < count; ++i) {
        const ScatterGround& g = grounds[i];
        f32 y = 0.0f;
        if (!g.map || !terrainHeightAt(*g.map, g.center, g.size, p.x, p.z, &y)) continue;
        const f32 above = p.y - y;
        if (above > 0.5f || -above > std::max(1.0f, at.scale) || (on && std::fabs(above) >= nearest)) continue;
        on = &g;
        height = y;
        nearest = std::fabs(above);
    }
    if (!on) return up;
    const f32 step = std::max(on->size.x / static_cast<f32>(on->map->size), 0.01f);
    f32 left = height, right = height, back = height, front = height; // stays so past the edge and over a hole
    terrainHeightAt(*on->map, on->center, on->size, p.x - step, p.z, &left);
    terrainHeightAt(*on->map, on->center, on->size, p.x + step, p.z, &right);
    terrainHeightAt(*on->map, on->center, on->size, p.x, p.z - step, &back);
    terrainHeightAt(*on->map, on->center, on->size, p.x, p.z + step, &front);
    const Vec3 normal = normalize(Vec3{left - right, 2.0f * step, back - front});
    return normalize(up + (normal - up) * std::min(align, 1.0f));
}

Quat scatterRotation(Vec3 up, f32 yaw) {
    const f32 s = std::sin(yaw * 0.5f), c = std::cos(yaw * 0.5f);
    // The shortest turn from +y to up: around a level axis
    f32 tx = up.z, tz = -up.x, tw = 1.0f + up.y;
    const f32 length = std::sqrt(tx * tx + tz * tz + tw * tw);
    if (length < 1e-6f) return {0.0f, s, 0.0f, c};
    tx /= length, tz /= length, tw /= length;
    return {tx * c - tz * s, tw * s, tz * c + tx * s, tw * c};
}

} // namespace mealkit::asset
