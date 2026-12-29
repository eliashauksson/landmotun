#include "detail/source.hpp"

#include <algorithm>
#include <limits>
#include <stdexcept>

#include "core/view3d.hpp"
#include "detail/channels.hpp"
#include "detail/ground.hpp"

namespace lm {
namespace {

// The integral of min(s, t) over s from 0 to x and t from 0 to y.
double integral_of_least(double x, double y) {
    const double low = std::min(x, y);
    const double high = std::max(x, y);
    return low * low * (high / 2.0 - low / 6.0);
}

// F over one square of centres, with places from 0 to 1 along each side of it.
struct Facets {
    double sw_m;
    double east_m;   // what se is above it
    double north_m;  // and nw
    double twist_m;  // T
    double alpha;

    double at(double x, double y) const {
        return sw_m + x * east_m + y * north_m +
               twist_m * (alpha * std::min(x, y) + (1.0 - alpha) * std::max(x + y - 1.0, 0.0));
    }
    // Its integral over x from x0 to x1 and y from y0 to y1.
    double integral(double x0, double x1, double y0, double y1) const {
        const double plane_m = sw_m + (x0 + x1) / 2.0 * east_m + (y0 + y1) / 2.0 * north_m;
        double sum = (x1 - x0) * (y1 - y0) * plane_m;
        if (alpha > 0.0) {
            sum += twist_m * alpha *
                   (integral_of_least(x1, y1) - integral_of_least(x0, y1) -
                    integral_of_least(x1, y0) + integral_of_least(x0, y0));
        }
        if (alpha < 1.0) {
            // max(x + y - 1, 0) = y - min(1 - x, y)
            sum += twist_m * (1.0 - alpha) *
                   ((x1 - x0) * (y1 * y1 - y0 * y0) / 2.0 -
                    (integral_of_least(1.0 - x0, y1) - integral_of_least(1.0 - x1, y1) -
                     integral_of_least(1.0 - x0, y0) + integral_of_least(1.0 - x1, y0)));
        }
        return sum;
    }
};

// Of the square whose south-west corner is the centre of cell (i, j). Only at the map's own edges
// is a corner held.
Facets facets_of(const SourceWindow& window, const Field2D<double>& heights, int i, int j) {
    const int west = std::clamp(i, 0, window.grid_last.i) - window.first.i;
    const int east = std::clamp(i + 1, 0, window.grid_last.i) - window.first.i;
    const int south = std::clamp(j, 0, window.grid_last.j) - window.first.j;
    const int north = std::clamp(j + 1, 0, window.grid_last.j) - window.first.j;
    const double sw_m = heights(west, south);
    const double se_m = heights(east, south);
    const double nw_m = heights(west, north);
    const double twist_m = sw_m + heights(east, north) - se_m - nw_m;
    return {.sw_m = sw_m,
            .east_m = se_m - sw_m,
            .north_m = nw_m - sw_m,
            .twist_m = twist_m,
            .alpha = window.links.share(i, j, twist_m)};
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
            .sea_level_m = fill.sea_level_m,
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
    if (!world.floor_width_m.empty()) {
        if (!same_grid(ground, world.floor_width_m)) {
            throw std::invalid_argument("detail_source: the floors are on a different grid");
        }
        source.floor_width_m = &world.floor_width_m;
    }
    return source;
}

SourceCell source_cell(const DetailSource& source, std::size_t k) {
    const double z = source.ground->values()[k];
    const double water =
        drawn_water(source.lake_depth->values()[k], source.sea->values()[k] != 0);
    // The drawn level of a dry cell is z, and so is its second height.
    const double level = drawn_level(z, water, source.sea_level_m);
    return {.ground_m = z,
            .water = water,
            .level_m = level,
            .second_m = std::max(z, level - shore_drop * source.ground->dx())};
}

SourceWindow::SourceWindow(const DetailSource& source, CellIndex from, CellIndex to)
    : sea_level_m(source.sea_level_m),
      grid_last{source.ground->nx() - 1, source.ground->ny() - 1},
      first{std::max(from.i - margin, 0), std::max(from.j - margin, 0)},
      ground(std::min(to.i + margin, grid_last.i) - first.i + 1,
             std::min(to.j + margin, grid_last.j) - first.j + 1, source.ground->dx()),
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
    links = FlowLinks(source, water, first);
}

double SourceWindow::highest_water_around(int i, int j) const {
    double highest = -std::numeric_limits<double>::infinity();
    for (int nj = std::max(j - 1, 0); nj <= std::min(j + 1, ground.ny() - 1); ++nj) {
        for (int ni = std::max(i - 1, 0); ni <= std::min(i + 1, ground.nx() - 1); ++ni) {
            if (water(ni, nj) != 0.0) {
                highest =
                    std::max(highest, drawn_level(ground(ni, nj), water(ni, nj), sea_level_m));
            }
        }
    }
    return highest;
}

double SourceWindow::flow_facets(const Field2D<double>& heights, double u, double v) const {
    const int i = floor_int(u);
    const int j = floor_int(v);
    return facets_of(*this, heights, i, j).at(u - i, v - j);
}

double SourceWindow::base(const Field2D<double>& heights, double u, double v) const {
    const double h = links.rounding(u, v);
    const int i = floor_int(u);
    const int j = floor_int(v);
    const double fx = u - i;
    const double fy = v - j;
    double sum = 0.0;
    // The squares that the mean reaches into.
    for (int b = fy < h ? -1 : 0; b <= (fy + h > 1.0 ? 1 : 0); ++b) {
        const double y0 = std::clamp(fy - h - b, 0.0, 1.0);
        const double y1 = std::clamp(fy + h - b, 0.0, 1.0);
        for (int a = fx < h ? -1 : 0; a <= (fx + h > 1.0 ? 1 : 0); ++a) {
            const double x0 = std::clamp(fx - h - a, 0.0, 1.0);
            const double x1 = std::clamp(fx + h - a, 0.0, 1.0);
            sum += facets_of(*this, heights, i + a, j + b).integral(x0, x1, y0, y1);
        }
    }
    return sum / (4.0 * h * h);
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
        return base(ground, u, v);  // w is 0 all over, or both are the same
    }
    const double w = land_weight(u, v);
    if (w == 0.0) {
        return base(ground, u, v);
    }
    const double beside_land = base(second, u, v);
    return w == 1.0 ? beside_land : mix(base(ground, u, v), beside_land, w);
}

}  // namespace lm
