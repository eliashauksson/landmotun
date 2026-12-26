#include "sim/depressions.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <vector>

#include "sim/neighbours.hpp"

namespace lm {
namespace {

using detail::for_neighbours;

// Calls visit(index) for every outlet cell, once each.
template <typename Visit>
void for_outlet_cells(int nx, int ny, const BoundaryConfig& boundary, Visit visit) {
    for (int j = 0; j < ny; ++j) {
        // Only the first and last rows need every column.
        const bool end_row = j == 0 || j == ny - 1;
        const int step = end_row || nx == 1 ? 1 : nx - 1;
        for (int i = 0; i < nx; i += step) {
            if (is_outlet_cell(nx, ny, i, j, boundary)) {
                visit(static_cast<std::uint32_t>(j) * static_cast<std::uint32_t>(nx) +
                      static_cast<std::uint32_t>(i));
            }
        }
    }
}

// Marks the sea (see the header), by a breadth-first search from the outlet
// cells at or below level_m. An explicit queue: recursion would overflow the
// call stack on a large sea.
void mark_sea(const Field2D<double>& z, const BoundaryConfig& boundary, double level_m,
              Field2D<std::uint8_t>& sea) {
    const auto height = z.values();
    const auto is_sea = sea.values();
    std::vector<std::uint32_t> found;  // sea cells; those before `next` are done
    const auto add = [&](std::uint32_t k) {
        if (is_sea[k] == 0 && height[k] <= level_m) {
            is_sea[k] = 1;
            found.push_back(k);
        }
    };
    for_outlet_cells(z.nx(), z.ny(), boundary, add);
    for (std::size_t next = 0; next < found.size(); ++next) {
        for_neighbours(found[next], z.nx(), z.ny(), add);
    }
}

}  // namespace

bool is_outlet_cell(int nx, int ny, int i, int j, const BoundaryConfig& boundary) {
    const auto outlet = [](EdgeKind kind) { return kind == EdgeKind::outlet; };
    return (i == 0 && outlet(boundary.west)) || (i == nx - 1 && outlet(boundary.east)) ||
           (j == 0 && outlet(boundary.south)) || (j == ny - 1 && outlet(boundary.north));
}

bool is_outlet_cell(int nx, int ny, std::uint32_t c, const BoundaryConfig& boundary) {
    const auto width = static_cast<std::uint32_t>(nx);
    return is_outlet_cell(nx, ny, static_cast<int>(c % width), static_cast<int>(c / width),
                          boundary);
}

namespace detail {

DepressionFill mark_base_level(const Field2D<double>& z, const BoundaryConfig& boundary,
                               double level_m) {
    if (z.empty()) {
        throw std::invalid_argument("fill_depressions: the field is empty");
    }
    // Cell indices are kept in 32 bits.
    if (z.size() > std::numeric_limits<std::uint32_t>::max()) {
        throw std::invalid_argument("fill_depressions: the grid has too many cells");
    }
    if (boundary == BoundaryConfig{}) {
        throw std::invalid_argument("fill_depressions: no edge is an outlet");
    }
    for (const double v : z.values()) {
        if (!std::isfinite(v)) {
            throw std::invalid_argument("fill_depressions: a height is not finite");
        }
    }

    const auto field = [&z](auto fill) {
        return Field2D<decltype(fill)>(z.nx(), z.ny(), z.dx(), z.origin_x(), z.origin_y(), fill);
    };
    DepressionFill result{field(0.0), field(0.0), field(std::uint8_t{0}), field(std::uint8_t{0}),
                          level_m};
    mark_sea(z, boundary, level_m, result.sea);

    const auto base = result.base_level.values();
    std::copy(result.sea.values().begin(), result.sea.values().end(), base.begin());
    for_outlet_cells(z.nx(), z.ny(), boundary, [&](std::uint32_t k) { base[k] = 1; });
    return result;
}

void flood_filled(const Field2D<double>& z, DepressionFill& result) {
    const auto height = z.values();
    const auto filled = result.filled.values();
    const auto sea = result.sea.values();
    const auto count = static_cast<std::uint32_t>(z.size());

    // A neighbour no higher than the level is flooded to it.
    detail::flood(z.nx(), z.ny(), height, sea, result.base_level.values(),
                  result.sea_level_m, filled, [](double level) { return level; });

    const auto depth = result.lake_depth.values();
    for (std::uint32_t k = 0; k < count; ++k) {
        depth[k] = sea[k] != 0 ? 0.0 : filled[k] - height[k];
    }
}

}  // namespace detail

DepressionFill fill_depressions(const Field2D<double>& z, const BoundaryConfig& boundary,
                                double level_m) {
    DepressionFill result = detail::mark_base_level(z, boundary, level_m);
    detail::flood_filled(z, result);
    return result;
}

LakeSummary summarise_lakes(const DepressionFill& fill) {
    LakeSummary summary;
    for (const double depth : fill.lake_depth.values()) {
        if (depth > 0.0) {
            ++summary.cells;
            summary.max_depth_m = std::max(summary.max_depth_m, depth);
        }
    }
    summary.area_m2 =
        static_cast<double>(summary.cells) * fill.lake_depth.dx() * fill.lake_depth.dx();
    return summary;
}

void add_lake_depth_field(Snapshot& snapshot, const DepressionFill& fill) {
    const Field2D<double>& depth = fill.lake_depth;
    if (!(depth.nx() == snapshot.nx && depth.ny() == snapshot.ny && depth.dx() == snapshot.dx_m &&
          depth.origin_x() == snapshot.origin_x_m && depth.origin_y() == snapshot.origin_y_m)) {
        throw std::invalid_argument("add_lake_depth_field: the fill is not on the snapshot's grid");
    }
    snapshot.fields.push_back({"lake_depth_m", depth});
}

}  // namespace lm
