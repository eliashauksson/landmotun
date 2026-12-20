#include "detail/ground.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <limits>
#include <numbers>
#include <stdexcept>

#include "core/rng.hpp"
#include "core/units.hpp"
#include "core/view3d.hpp"
#include "sim/noise.hpp"

namespace lm {
namespace {

int floor_int(double value) { return static_cast<int>(std::floor(value)); }

// The last whole number below a value: the first cell of the squares that touch a point.
int before(double value) { return static_cast<int>(std::ceil(value)) - 1; }

double smooth_step(double x) { return x * x * (3.0 - 2.0 * x); }

// M, the lattice cells of octave L along a cell.
int lattice_cells(int octave_level) { return 1 << (-octave_level - 1); }

// Of the n-th octave of a noise with this seed, n from 1.
std::uint64_t octave_seed(std::uint64_t noise_seed, int n) {
    return splitmix64_mix(noise_seed + static_cast<std::uint64_t>(n) * SplitMix64::increment);
}

// W of THE CURVED PIECES, from z-2 to z2.
std::array<double, 5> curved_weights(double t) {
    // What each of the quartic's five conditions adds: its heights and slopes at the
    // two borders, as a cubic has them, less a hump that takes away the mean it brings,
    // and the mean itself.
    const double r = 1.0 - t;
    const double hump = 30.0 * t * t * r * r;  // of mean 1, level 0 at both borders
    const double height0 = (1.0 + 2.0 * t) * r * r - hump / 2.0;
    const double height1 = (1.0 + 2.0 * r) * t * t - hump / 2.0;
    const double slope0 = t * r * r - hump / 12.0;
    const double slope1 = hump / 12.0 - r * t * t;
    return {(slope0 - height0) / 12.0,
            (7.0 * height0 - height1 - 15.0 * slope0 + slope1) / 12.0,
            (7.0 * (height0 + height1) + 15.0 * (slope0 - slope1)) / 12.0 + hump,
            (7.0 * height1 - height0 + 15.0 * slope1 - slope0) / 12.0,
            (-slope1 - height1) / 12.0};
}

// r of a dry cell.
double cell_roughness(const DetailSource& source, std::size_t k, double sand, double slope) {
    const bool hard = !source.geology->uniform() &&
                      is_hard_rock(rock_k_factor_at(*source.bedrock, *source.geology, k));
    const double material = mix(hard ? rough_hard : rough_soft, rough_sediment, sand);
    return material * (rough_flat_share + (1.0 - rough_flat_share) *
                                              std::min(slope / rough_steep_slope, 1.0));
}

// The ground of SHORES from C, L and s'.
double held_ground(double ground, double held_to, double moved_side, double dx_m) {
    const double off = std::abs(moved_side);
    if (off < 1.0) {
        const double slope = moved_side < 0.0 ? shore_bank_slope : shore_slope;
        ground = std::max(ground, held_to - slope * dx_m * off / (1.0 - off));
    }
    if (moved_side > 0.0) {
        ground = std::min(ground, held_to - shore_least_depth_m +
                                      shore_slope * dx_m * (1.0 - moved_side) / moved_side);
    }
    return ground;
}

}  // namespace

DetailSource detail_source(const World& world, const Field2D<double>& ground,
                           const DepressionFill& fill) {
    if (!(same_grid(ground, world.bedrock) && same_grid(ground, world.sediment) &&
          same_grid(ground, fill.lake_depth) && same_grid(ground, fill.sea) &&
          (world.geology.uniform() || same_grid(ground, world.geology.offset_m)))) {
        throw std::invalid_argument("detail_source: the fields are on different grids");
    }
    return {.ground = &ground,
            .lake_depth = &fill.lake_depth,
            .sea = &fill.sea,
            .sediment = &world.sediment,
            .bedrock = &world.bedrock,
            .geology = &world.geology,
            .seed = world.seed};
}

DetailSource detail_source(const World& world, const Field2D<double>& ground,
                           const GroundWater& water) {
    DetailSource source = detail_source(world, ground, water.fill);
    if (!(same_grid(ground, water.routing.receiver) && same_grid(ground, water.drainage.area_m2))) {
        throw std::invalid_argument("detail_source: the rivers are on a different grid");
    }
    source.receiver = &water.routing.receiver;
    source.area_m2 = &water.drainage.area_m2;
    source.discharge_per_m2 = water.discharge_per_m2();
    return source;
}

int detail_finest_level(double dx_m) {
    int level = 0;
    for (double spacing = dx_m; spacing > detail_finest_spacing_m && level > detail_deepest_level;
         spacing /= 2.0) {
        --level;
    }
    return level;
}

SourceCell source_cell(const DetailSource& source, std::size_t k) {
    const double z = source.ground->values()[k];
    const double water =
        drawn_water(source.lake_depth->values()[k], source.sea->values()[k] != 0);
    // The drawn level of a dry cell is z, and so is its second height.
    return {.ground_m = z,
            .water = water,
            .second_m = std::max(z, drawn_level(z, water) - shore_drop * source.ground->dx())};
}

SourceWindow::SourceWindow(const DetailSource& source, CellIndex from, CellIndex to)
    : grid_last{source.ground->nx() - 1, source.ground->ny() - 1},
      first{std::max(from.i, 0), std::max(from.j, 0)},
      ground(std::min(to.i, grid_last.i) - first.i + 1, std::min(to.j, grid_last.j) - first.j + 1,
             source.ground->dx()),
      water(ground),
      second(ground) {
    for (int j = 0; j < ground.ny(); ++j) {
        for (int i = 0; i < ground.nx(); ++i) {
            const SourceCell cell =
                source_cell(source, source.ground->index(first.i + i, first.j + j));
            ground(i, j) = cell.ground_m;
            water(i, j) = cell.water;
            second(i, j) = cell.second_m;
        }
    }
    deep_shore = std::ranges::find(water.values(), 0.0) != water.values().end() &&
                 !std::ranges::equal(ground.values(), second.values());
}

double SourceWindow::highest_water_around(int i, int j) const {
    double highest = -std::numeric_limits<double>::infinity();
    for (int nj = std::max(j - 1, 0); nj <= std::min(j + 1, ground.ny() - 1); ++nj) {
        for (int ni = std::max(i - 1, 0); ni <= std::min(i + 1, ground.nx() - 1); ++ni) {
            if (water(ni, nj) != 0.0) {
                highest = std::max(highest, drawn_level(ground(ni, nj), water(ni, nj)));
            }
        }
    }
    return highest;
}

double SourceWindow::curved_sum(const Field2D<double>& heights, double u, double v) const {
    const int i = nearest_cell(u);
    const int j = nearest_cell(v);
    const std::array<double, 5> along_x = curved_weights(u - i + 0.5);
    const std::array<double, 5> along_y = curved_weights(v - j + 0.5);
    // Only at the map's own edges is a cell held.
    std::array<int, 5> columns{};
    for (int p = 0; p < 5; ++p) {
        columns[static_cast<std::size_t>(p)] =
            std::clamp(i + p - 2, 0, grid_last.i) - first.i;
    }
    double sum = 0.0;
    for (int q = 0; q < 5; ++q) {
        const int row = std::clamp(j + q - 2, 0, grid_last.j) - first.j;
        double in_row = 0.0;
        for (std::size_t p = 0; p < 5; ++p) {
            in_row += along_x[p] * heights(columns[p], row);
        }
        sum += along_y[static_cast<std::size_t>(q)] * in_row;
    }
    return sum;
}

double SourceWindow::land_weight(double u, double v) const {
    const int i = nearest_cell(u);
    const int j = nearest_cell(v);
    const auto dry = [this](int ci, int cj) {
        return water(std::clamp(ci, 0, grid_last.i) - first.i,
                      std::clamp(cj, 0, grid_last.j) - first.j) == 0.0;
    };
    if (dry(i, j)) {
        return 1.0;  // at all four corners, and so all over the cell
    }
    // The corner between cells ci - 1 and ci, cj - 1 and cj.
    const auto corner = [&dry](int ci, int cj) {
        return dry(ci - 1, cj - 1) || dry(ci, cj - 1) || dry(ci - 1, cj) || dry(ci, cj) ? 1.0
                                                                                        : 0.0;
    };
    const double fx = smooth_step(u - i + 0.5);
    return mix(mix(corner(i, j), corner(i + 1, j), fx),
               mix(corner(i, j + 1), corner(i + 1, j + 1), fx), smooth_step(v - j + 0.5));
}

double SourceWindow::smooth_ground(double u, double v) const {
    if (!deep_shore) {
        return curved_sum(ground, u, v);  // w is 0 all over, or both sums are the same
    }
    const double w = land_weight(u, v);
    if (w == 0.0) {
        return curved_sum(ground, u, v);
    }
    const double beside_land = curved_sum(second, u, v);
    return w == 1.0 ? beside_land : mix(curved_sum(ground, u, v), beside_land, w);
}

double detail_octave_bound(double dx_m, int octave_level) {
    return std::numbers::sqrt2 / 2.0 * (dx_m / lattice_cells(octave_level)) * rough_hard;
}

DetailGround::DetailGround(const DetailSource& source, int level, vec2 first, vec2 last)
    : dx_m_(source.ground->dx()) {
    if (level >= 0 || level < detail_deepest_level) {
        throw std::invalid_argument("DetailGround: the level must be -14 to -1");
    }
    const Field2D<double>& ground = *source.ground;
    const CellIndex grid_last{ground.nx() - 1, ground.ny() - 1};
    const auto inside = [grid_last](int i, int j) {
        return CellIndex{std::clamp(i, 0, grid_last.i), std::clamp(j, 0, grid_last.j)};
    };
    // The squares that touch the points start at cell before(u) and end at floor(u) + 1. A
    // lattice point just past the last point can be on the next square's edge, hence 2.
    first_cell_ = inside(before(first.x), before(first.y));
    const CellIndex last_cell = inside(floor_int(last.x) + 2, floor_int(last.y) + 2);
    // Each cell's curved piece needs the 5 x 5 around it.
    window_ = SourceWindow(source, {first_cell_.i - 2, first_cell_.j - 2},
                           {last_cell.i + 2, last_cell.j + 2});
    channels_ = Channels(source, first_cell_, last_cell);
    width_ = last_cell.i - first_cell_.i + 1;
    cells_.reserve(static_cast<std::size_t>(width_) *
                   static_cast<std::size_t>(last_cell.j - first_cell_.j + 1));
    for (int j = first_cell_.j; j <= last_cell.j; ++j) {
        for (int i = first_cell_.i; i <= last_cell.i; ++i) {
            const std::size_t k = ground.index(i, j);
            const int wi = i - window_.first.i;
            const int wj = j - window_.first.j;
            const double z = window_.ground(wi, wj);
            const double sand = sand_share(source.sediment->values()[k]);
            const vec2 slopes = mesh_slopes(window_.ground, wi, wj, 1);
            const bool wet = window_.water(wi, wj) != 0.0;
            const double slope = std::sqrt(slopes.x * slopes.x + slopes.y * slopes.y);
            const double level_m = drawn_level(z, window_.water(wi, wj));
            const double held_to_m = wet ? level_m : window_.highest_water_around(wi, wj);
            const bool has_level = std::isfinite(held_to_m);
            cells_.push_back(
                {.ground_m = z,
                 .level_m = level_m,
                 .water_depth_m = vertex_water_depth(window_.ground, window_.water, wi, wj, 1),
                 .sand = sand,
                 .slope_x = slopes.x,
                 .slope_y = slopes.y,
                 .side = wet ? 1.0 : has_level ? 0.0 : -1.0,
                 .held_to_m = has_level ? held_to_m : 0.0,
                 .rough = wet ? 0.0 : cell_roughness(source, k, sand, slope)});
        }
    }
    const std::uint64_t detail_seed =
        splitmix64_mix(source.seed ^ 0x64657461696c5f5fULL);  // "detail__"
    for (int octave_level = -2; octave_level >= level; --octave_level) {
        add_octave(octave_level, detail_seed, first, last);
    }
    add_shore_octaves(source.seed, first, last);
}

// The lattice points that the octave's value reads for points from `first` to `last`.
// gradient(ix, iy, g) is what a lattice point has in place of its gradient g of
// sim/noise.hpp.
template <typename Gradient>
DetailGround::Octave DetailGround::make_octave(int per_cell, std::uint64_t seed, vec2 first,
                                               vec2 last, Gradient gradient) {
    const double m = per_cell;
    const auto lattice = [m](double at) {
        return static_cast<std::int64_t>(std::floor((at + 0.5) * m));
    };
    Octave octave{.per_cell = m,
                  .first_x = lattice(first.x),
                  .first_y = lattice(first.y),
                  .width = lattice(last.x) + 2 - lattice(first.x),
                  .gradients = {}};
    const std::int64_t end_x = octave.first_x + octave.width;
    const std::int64_t end_y = lattice(last.y) + 2;
    octave.gradients.reserve(static_cast<std::size_t>(octave.width * (end_y - octave.first_y)));
    for (std::int64_t iy = octave.first_y; iy < end_y; ++iy) {
        for (std::int64_t ix = octave.first_x; ix < end_x; ++ix) {
            const auto& g = noise_gradients[noise_lattice_hash(ix, iy, seed) >> 60];
            octave.gradients.push_back(gradient(ix, iy, vec2{g[0], g[1]}));
        }
    }
    return octave;
}

void DetailGround::add_octave(int octave_level, std::uint64_t detail_seed, vec2 first,
                              vec2 last) {
    const int per_cell = lattice_cells(octave_level);
    const double m = per_cell;
    const auto tied_and_scaled = [&](std::int64_t ix, std::int64_t iy, vec2 g) {
        const double size = dx_m_ / m * roughness(static_cast<double>(ix) / m - 0.5,
                                                 static_cast<double>(iy) / m - 0.5);
        return vec2{ix % per_cell == 0 ? 0.0 : g.x * size, iy % per_cell == 0 ? 0.0 : g.y * size};
    };
    octaves_.push_back(make_octave(
        per_cell, octave_seed(detail_seed, -octave_level - 1), first, last, tied_and_scaled));
}

void DetailGround::add_shore_octaves(std::uint64_t seed, vec2 first, vec2 last) {
    if (std::ranges::find(cells_, 0.0, &Cell::side) == cells_.end()) {
        return;
    }
    const std::uint64_t shore_seed = splitmix64_mix(seed ^ 0x73686f72655f5f5fULL);  // "shore___"
    for (int n = 1; n <= 3; ++n) {
        const int per_cell = 1 << (n - 1);
        const double size = 0.4 / per_cell;
        shore_octaves_.push_back(
            make_octave(per_cell, octave_seed(shore_seed, n), first, last,
                        [size](std::int64_t, std::int64_t, vec2 g) { return size * g; }));
    }
}

const DetailGround::Cell& DetailGround::cell(int i, int j) const {
    const int column = std::clamp(i, 0, window_.grid_last.i) - first_cell_.i;
    const int row = std::clamp(j, 0, window_.grid_last.j) - first_cell_.j;
    assert(column >= 0 && column < width_ && row >= 0);
    const std::size_t k = static_cast<std::size_t>(row) * static_cast<std::size_t>(width_) +
                          static_cast<std::size_t>(column);
    assert(k < cells_.size());
    return cells_[k];
}

DetailGround::Square DetailGround::square_at(double u, double v) const {
    const int i = floor_int(u);
    const int j = floor_int(v);
    return {.sw = cell(i, j),
            .se = cell(i + 1, j),
            .nw = cell(i, j + 1),
            .ne = cell(i + 1, j + 1),
            .fx = u - i,
            .fy = v - j};
}

double DetailGround::Square::mesh(double Cell::*value) const {
    if (fx + fy <= 1.0) {
        return sw.*value + fx * (se.*value - sw.*value) + fy * (nw.*value - sw.*value);
    }
    return ne.*value + (1.0 - fx) * (nw.*value - ne.*value) +
           (1.0 - fy) * (se.*value - ne.*value);
}

double DetailGround::Square::bilinear(double Cell::*value) const {
    return mix(mix(sw.*value, se.*value, fx), mix(nw.*value, ne.*value, fx), fy);
}

double DetailGround::side(double u, double v) const {
    return square_at(u, v).bilinear(&Cell::side);
}

double DetailGround::moved(double s, double u, double v) const {
    if (std::abs(s) == 1.0) {
        return s;  // also where the box has no shore cell, and so no shore octaves
    }
    double m = 0.5;
    for (const Octave& octave : shore_octaves_) {
        m += octave_at(octave, u, v);
    }
    return s - shore_shift * m * (1.0 - std::abs(s));
}

double DetailGround::moved_side(double u, double v) const { return moved(side(u, v), u, v); }

double DetailGround::roughness(double u, double v) const {
    return square_at(u, v).bilinear(&Cell::rough);
}

vec2 DetailGround::cells_slopes(double u, double v) const {
    const Square square = square_at(u, v);
    return {square.mesh(&Cell::slope_x), square.mesh(&Cell::slope_y)};
}

GroundPoint DetailGround::cells_mesh(double u, double v) const {
    const Square square = square_at(u, v);
    return {.ground_m = square.mesh(&Cell::ground_m),
            .level_m = square.mesh(&Cell::level_m),
            .water_depth_m = square.mesh(&Cell::water_depth_m),
            .sand = square.mesh(&Cell::sand)};
}

double DetailGround::octave_at(const Octave& octave, double u, double v) {
    const double p = (u + 0.5) * octave.per_cell;
    const double q = (v + 0.5) * octave.per_cell;
    const double x0 = std::floor(p);
    const double y0 = std::floor(q);
    const double fx = p - x0;
    const double fy = q - y0;
    const std::int64_t column = static_cast<std::int64_t>(x0) - octave.first_x;
    const std::int64_t row = static_cast<std::int64_t>(y0) - octave.first_y;
    assert(column >= 0 && column + 1 < octave.width && row >= 0);
    const std::size_t k = static_cast<std::size_t>(row * octave.width + column);
    assert(k + static_cast<std::size_t>(octave.width) + 1 < octave.gradients.size());
    const vec2* const south = &octave.gradients[k];
    const vec2* const north = south + octave.width;
    const auto corner = [](vec2 g, double dx, double dy) { return g.x * dx + g.y * dy; };
    const double n00 = corner(south[0], fx, fy);
    const double n10 = corner(south[1], fx - 1.0, fy);
    const double n01 = corner(north[0], fx, fy - 1.0);
    const double n11 = corner(north[1], fx - 1.0, fy - 1.0);
    return noise_blend(n00, n10, n01, n11, fx, fy);
}

double DetailGround::octave(int octave_level, double u, double v) const {
    return octave_at(octaves_.at(static_cast<std::size_t>(-octave_level - 2)), u, v);
}

double DetailGround::free_ground(double u, double v) const {
    double ground = smooth_ground(u, v);
    for (const Octave& octave : octaves_) {
        ground += octave_at(octave, u, v);
    }
    return ground;
}

double DetailGround::channel_ground(double u, double v) const {
    const ChannelPull pull = channels_.at(u, v);
    if (pull.floor_m >= pull.cap_m) {
        return pull.cap_m;  // as everywhere inside a channel: the cut alone
    }
    const double free_m = free_ground(u, v);
    double moved_m = free_m;
    if (pull.near) {
        const double smooth = smooth_step(pull.x);
        const double f = smooth * smooth;
        moved_m = pull.bed_m + pull.rise_m * pull.x * (1.0 - f) + (free_m - pull.bed_m) * f;
        if (const double wet = moved_side(u, v); wet > 0.0 && moved_m > free_m) {
            moved_m = mix(moved_m, free_m, smooth_step(std::min(wet / channel_water_fade, 1.0)));
        }
    }
    return std::min(std::max(moved_m, pull.floor_m), pull.cap_m);
}

double DetailGround::water_level(double u, double v) const {
    double lowest = std::numeric_limits<double>::infinity();
    for (int j = before(v); j <= floor_int(v) + 1; ++j) {
        for (int i = before(u); i <= floor_int(u) + 1; ++i) {
            const Cell& corner = cell(i, j);
            if (corner.side == 1.0) {
                lowest = std::min(lowest, corner.level_m);
            }
        }
    }
    return lowest;
}

GroundPoint DetailGround::at(double u, double v) const {
    const Square square = square_at(u, v);
    const double s = square.bilinear(&Cell::side);
    double ground = channel_ground(u, v);
    double depth = 0.0;
    double level = ground;
    if (s > -1.0) {
        // held_to_m is 0 in a corner without an L, and those are all of -s. Where s >= 0 it
        // is divided by exactly 1, so the limits hold exactly.
        const double held_to =
            square.bilinear(&Cell::held_to_m) / (1.0 - std::max(-s, 0.0));
        const double moved_s = moved(s, u, v);
        ground = held_ground(ground, held_to, moved_s, dx_m_);
        const double water = water_level(u, v);
        if (std::isfinite(water)) {
            depth = water - ground;
            if (moved_s < 1.0) {
                depth = std::min(depth, shore_edge_slope * dx_m_ * moved_s);
            }
        }
        level = depth > 0.0 ? water : ground;
    }
    return {.ground_m = ground,
            .level_m = level,
            .water_depth_m = depth,
            .sand = square.mesh(&Cell::sand)};
}

GroundPoint cells_point(const DetailSource& source, double u, double v) {
    return DetailGround(source, -1, {u, v}, {u, v}).cells_mesh(u, v);
}

GroundPoint detail_point(const DetailSource& source, int level, double u, double v) {
    return DetailGround(source, level, {u, v}, {u, v}).at(u, v);
}

double drawn_level_at(const DetailSource& source, int level, WorldPoint place) {
    const Field2D<double>& z = *source.ground;
    const double u = std::clamp((place.x - z.origin_x()) / z.dx() - 0.5, 0.0, z.nx() - 1.0);
    const double v = std::clamp((place.y - z.origin_y()) / z.dx() - 0.5, 0.0, z.ny() - 1.0);
    return (level < 0 ? detail_point(source, level, u, v) : cells_point(source, u, v)).level_m;
}

}  // namespace lm
