#include "core/terrain_lod.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <unordered_map>

namespace lm {
namespace {

int stride_of(int level) { return 1 << level; }

double range_m(const LodView& view, int level) { return std::ldexp(view.range0_m, level); }

// Where a patch's ground starts and ends along each axis, in cells, inside the grid.
struct CellBox {
    vec2 first;
    vec2 last;
};

CellBox cells_of(PatchId patch, const MapExtent& map) {
    const auto cell = [&](int index, int n) {
        return level_vertex_cell(index * patch_quads, n, patch.level);
    };
    return {{cell(patch.x, map.nx), cell(patch.y, map.ny)},
            {cell(patch.x + 1, map.nx), cell(patch.y + 1, map.ny)}};
}

// The LOD distance of the nearest ground of a box of cells.
double distance_to(const LodView& view, const MapExtent& map, const CellBox& box) {
    const WorldPoint low = cell_place(map, box.first);
    const WorldPoint high = cell_place(map, box.last);
    return lod_distance(view, {std::clamp(view.eye.x, low.x, high.x),
                               std::clamp(view.eye.y, low.y, high.y)});
}

bool has_quads(PatchId patch, const MapExtent& map) {
    if (patch.x < 0 || patch.y < 0) {
        return false;
    }
    const CellBox box = cells_of(patch, map);
    return box.first.x < box.last.x && box.first.y < box.last.y;
}

// Whether CHOICE goes into a square.
bool near_enough(const LodView& view, const MapExtent& map, PatchId square) {
    return square.level > view.floor_level &&
           patch_distance(view, map, square) < range_m(view, square.level - 1);
}

// The squares of one level lower that a square is made of.
std::array<PatchId, 4> quarters_of(PatchId square) {
    const int level = square.level - 1;
    const int x = 2 * square.x;
    const int y = 2 * square.y;
    return {{{level, x, y}, {level, x + 1, y}, {level, x, y + 1}, {level, x + 1, y + 1}}};
}

// The square of the top node.
PatchId whole_map(const LodView& view) { return {view.top_level + 1, 0, 0}; }

// Calls use(patch) for what is drawn of a square that is gone into, the quarters nearest
// to the eye first. shown says whether a square has quads and is in view, and gone_into
// whether one that is shown is split further.
template <typename Shown, typename GoneInto, typename Use>
void walk(const LodView& view, const MapExtent& map, PatchId square, const Shown& shown,
          const GoneInto& gone_into, const Use& use) {
    const std::array<PatchId, 4> quarters = quarters_of(square);
    const WorldPoint middle = cell_place(map, cells_of(quarters[3], map).first);
    const std::size_t east = view.eye.x > middle.x ? 1 : 0;
    const std::size_t north = view.eye.y > middle.y ? 2 : 0;
    const std::size_t nearest = north + east;
    for (const std::size_t across : {0u, 1u, 2u, 3u}) {  // east or west, then north or south
        const PatchId quarter = quarters[nearest ^ across];
        if (!shown(quarter)) {
            continue;
        }
        if (gone_into(quarter)) {
            walk(view, map, quarter, shown, gone_into, use);
        } else {
            use(quarter);
        }
    }
}

// Whether a square has quads and is in view. An empty test holds for every square.
auto shown_in(const MapExtent& map, const std::function<bool(PatchId)>& in_view) {
    return [&](PatchId square) { return has_quads(square, map) && (!in_view || in_view(square)); };
}

// The steps to the eight squares around one.
constexpr std::array<CellIndex, 8> around = {
    {{-1, -1}, {0, -1}, {1, -1}, {-1, 0}, {1, 0}, {-1, 1}, {0, 1}, {1, 1}}};

// The squares that are THERE, and whether each is GONE INTO (HELD BACK).
using Squares = std::unordered_map<PatchId, bool, PatchIdHash>;

// Whether the square one step beside one that is THERE is in the picture but not THERE.
template <typename Shown>
bool coarser_beside(const Squares& there, const Shown& shown, PatchId square, CellIndex step) {
    const PatchId beside{square.level, square.x + step.i, square.y + step.j};
    // Those of the same square above are there with it. An index of -1 counts as one of
    // them, and has no quads.
    return above(beside) != above(square) && !there.contains(beside) && shown(beside);
}

template <typename Shown>
Squares squares_there(const LodView& view, const MapExtent& map, const Shown& shown,
                      const std::function<bool(PatchId)>& ready) {
    Squares there;
    there.reserve(8192);  // twice what a low view has
    // Level by level from the top: all of one level are there before the first of them is
    // asked about the squares beside it.
    std::vector<PatchId> queue;
    const auto add_quarters = [&](PatchId square) {
        for (const PatchId quarter : quarters_of(square)) {
            if (shown(quarter)) {
                there.emplace(quarter, false);
                queue.push_back(quarter);
            }
        }
    };
    const auto quarters_ready = [&](PatchId square) {
        return square.level > 0 || !ready ||
               std::ranges::all_of(quarters_of(square), [&](PatchId quarter) {
                   return ready(quarter) || !shown(quarter);
               });
    };
    add_quarters(whole_map(view));
    for (std::size_t k = 0; k < queue.size(); ++k) {
        const PatchId square = queue[k];  // a copy: the queue grows
        if (near_enough(view, map, square) && quarters_ready(square) &&
            std::ranges::none_of(around, [&](CellIndex step) {
                return coarser_beside(there, shown, square, step);
            })) {
            there.at(square) = true;
            add_quarters(square);
        }
    }
    return there;
}

// The vertex of the mesh of one level with these indices, not slid.
PatchVertex level_vertex(const Field2D<double>& z, const Field2D<double>& water,
                         const Field2D<double>& sediment, const Field2D<double>& gravel, int stride,
                         CellIndex index, double sea_m) {
    const int i = mesh_vertex_cell(index.i, z.nx(), stride);
    const int j = mesh_vertex_cell(index.j, z.ny(), stride);
    const vec2 slopes = mesh_slopes(z, i, j, stride);
    return {.cell = {static_cast<double>(i), static_cast<double>(j)},
            .elevation_m = z(i, j),
            .level_m = drawn_level(z(i, j), water(i, j), sea_m),
            .water_depth_m = vertex_water_depth(z, water, index.i, index.j, stride, sea_m),
            .slope_x = slopes.x,
            .slope_y = slopes.y,
            .sand = sand_share(sediment(i, j)),
            .gravel = gravel.empty() ? 0.0 : gravel(i, j)};
}

}  // namespace

std::size_t PatchIdHash::operator()(const PatchId& patch) const {
    std::uint64_t hash = 0;
    for (const int part : {patch.level, patch.x, patch.y}) {
        hash = (hash ^ static_cast<std::uint32_t>(part)) * 0x9e3779b97f4a7c15ULL;
        hash ^= hash >> 32;
    }
    return static_cast<std::size_t>(hash);
}

PatchId above(PatchId patch) { return {patch.level + 1, patch.x / 2, patch.y / 2}; }

int level_vertices(int n, int level) {
    return level >= 0 ? mesh_vertices(n, stride_of(level)) : (n - 1) * stride_of(-level) + 1;
}

double level_vertex_cell(int k, int n, int level) {
    if (level >= 0) {
        return mesh_vertex_cell(k, n, stride_of(level));
    }
    return static_cast<double>(std::min(k, level_vertices(n, level) - 1)) / stride_of(-level);
}

WorldPoint cell_place(const MapExtent& map, vec2 cell) {
    return {map.origin_x + (cell.x + 0.5) * map.dx, map.origin_y + (cell.y + 0.5) * map.dx};
}

int top_level(int nx, int ny) {
    int level = 0;
    while (2 * patch_quads * stride_of(level) < std::max(nx, ny) - 1) {
        ++level;
    }
    return level;
}

LodView lod_view(const OrbitCamera& camera, const MapExtent& map, HeightRange drawn_heights,
                 ViewportPx viewport) {
    const vec3 eye = eye_position(camera);
    const double quads = std::max(
        lod_min_range_quads, 1.0 / (orbit_metres_per_pixel(1.0, viewport) * lod_quad_pixels));
    return {.eye = {eye.x, eye.y},
            .height_m = std::max({eye.z - drawn_heights.max_m, drawn_heights.min_m - eye.z, 0.0}),
            .range0_m = quads * map.dx,
            .top_level = top_level(map.nx, map.ny)};
}

double lod_distance(const LodView& view, WorldPoint at) {
    return length(vec3{at.x - view.eye.x, at.y - view.eye.y, view.height_m});
}

double patch_distance(const LodView& view, const MapExtent& map, PatchId patch) {
    return distance_to(view, map, cells_of(patch, map));
}

int finest_level(const LodView& view, const MapExtent& map) {
    const double nearest =
        distance_to(view, map, {{0.0, 0.0}, {map.nx - 1.0, map.ny - 1.0}});
    int level = view.floor_level;
    while (slide(view, level, nearest) > 0.0) {
        ++level;
    }
    return level;
}

int chosen_level(const LodView& view, WorldPoint at) {
    const double distance_m = lod_distance(view, at);
    int level = view.floor_level;
    while (level < view.top_level && distance_m >= range_m(view, level)) {
        ++level;
    }
    return level;
}

double slide(const LodView& view, int level, double distance_m) {
    if (level >= view.top_level) {
        return 0.0;
    }
    const double of_range = distance_m / range_m(view, level);
    return std::clamp((of_range - slide_start) / (slide_end - slide_start), 0.0, 1.0);
}

std::vector<PatchId> choose_patches(const LodView& view, const MapExtent& map,
                                    const std::function<bool(PatchId)>& in_view) {
    std::vector<PatchId> patches;
    walk(
        view, map, whole_map(view), shown_in(map, in_view),
        [&](PatchId square) { return near_enough(view, map, square); },
        [&](PatchId patch) { patches.push_back(patch); });
    return patches;
}

std::vector<ChosenPatch> choose_ready(const LodView& view, const MapExtent& map,
                                      const std::function<bool(PatchId)>& in_view,
                                      const std::function<bool(PatchId)>& ready) {
    const auto shown = shown_in(map, in_view);
    const Squares there = squares_there(view, map, shown, ready);
    std::vector<ChosenPatch> patches;
    walk(
        view, map, whole_map(view), [&](PatchId square) { return there.contains(square); },
        [&](PatchId square) { return there.at(square); },
        [&](PatchId patch) {
            unsigned coarser = 0;
            for (const CellIndex step : around) {
                if (coarser_beside(there, shown, patch, step)) {
                    coarser |= coarser_bit(step.i, step.j);
                }
            }
            patches.push_back({.patch = patch, .coarser = coarser});
        });
    return patches;
}

bool touches_coarser(unsigned coarser, int column, int row) {
    const auto side = [](int k) { return k == 0 ? -1 : k == patch_quads ? 1 : 0; };
    const int ex = side(column);
    const int ey = side(row);
    // (0, 0) is the patch itself, whose bit is never set.
    return (coarser & (coarser_bit(ex, 0) | coarser_bit(0, ey) | coarser_bit(ex, ey))) != 0;
}

bool patch_in_view(PatchId patch, const MapExtent& map, HeightRange drawn_heights,
                   const mat4& view_projection, vec3 anchor, double widening) {
    const CellBox box = cells_of(patch, map);
    const WorldPoint low = cell_place(map, box.first);
    const WorldPoint high = cell_place(map, box.last);
    const mat4& m = view_projection;
    // Whether some corner has sign * clip[row] + share * clip.w at or above 0. That is
    // linear in the position, so each axis gives its greater end.
    const auto some_inside = [&](int row, double sign, double share) {
        const auto along = [&](int axis) { return sign * m.at(row, axis) + share * m.at(3, axis); };
        const auto greatest = [&](int axis, double from, double to) {
            return std::max(along(axis) * from, along(axis) * to);
        };
        return greatest(0, low.x - anchor.x, high.x - anchor.x) +
                   greatest(1, low.y - anchor.y, high.y - anchor.y) +
                   greatest(2, drawn_heights.min_m - anchor.z, drawn_heights.max_m - anchor.z) +
                   along(3) >=
               0.0;
    };
    // Left, right, bottom, top and near. The depth is reversed, so nearer than the near
    // plane is z > w.
    return some_inside(0, 1.0, widening) && some_inside(0, -1.0, widening) &&
           some_inside(1, 1.0, widening) && some_inside(1, -1.0, widening) &&
           some_inside(2, -1.0, 1.0);
}

PatchVertex slid_vertex(const PatchVertex& own, const PatchVertex& next, double slide) {
    // std::lerp gives its ends exactly.
    const auto mix = [slide](double from, double to) { return std::lerp(from, to, slide); };
    return {.cell = {mix(own.cell.x, next.cell.x), mix(own.cell.y, next.cell.y)},
            .elevation_m = mix(own.elevation_m, next.elevation_m),
            .level_m = mix(own.level_m, next.level_m),
            .water_depth_m = mix(own.water_depth_m, next.water_depth_m),
            .slope_x = mix(own.slope_x, next.slope_x),
            .slope_y = mix(own.slope_y, next.slope_y),
            .sand = mix(own.sand, next.sand),
            .gravel = mix(own.gravel, next.gravel),
            .slide = slide};
}

PatchVertex patch_vertex(const Field2D<double>& z, const Field2D<double>& water,
                         const Field2D<double>& sediment, const Field2D<double>& gravel,
                         const LodView& view, PatchId patch, int column, int row, double sea_m) {
    const int stride = stride_of(patch.level);
    const CellIndex last{mesh_vertices(z.nx(), stride) - 1, mesh_vertices(z.ny(), stride) - 1};
    const CellIndex index{std::min(patch.x * patch_quads + column, last.i),
                          std::min(patch.y * patch_quads + row, last.j)};
    const WorldPoint at{z.cell_x(mesh_vertex_cell(index.i, z.nx(), stride)),
                        z.cell_y(mesh_vertex_cell(index.j, z.ny(), stride))};
    const double m = slide(view, patch.level, lod_distance(view, at));

    PatchVertex own = level_vertex(z, water, sediment, gravel, stride, index, sea_m);
    if (m == 0.0) {
        return own;
    }
    const CellIndex parent{(index.i == last.i ? last.i + 1 : index.i) / 2,
                           (index.j == last.j ? last.j + 1 : index.j) / 2};
    return slid_vertex(own, level_vertex(z, water, sediment, gravel, 2 * stride, parent, sea_m), m);
}

}  // namespace lm
