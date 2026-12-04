#include "sim/depressions.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <vector>

#include "core/sea_level.hpp"
#include "sim/neighbours.hpp"

namespace lm {
namespace {

using detail::FloodQueue;
using detail::for_neighbours;
using detail::Queued;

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
// cells at or below sea level. An explicit queue: recursion would overflow the
// call stack on a large sea.
void mark_sea(const Field2D<double>& z, const BoundaryConfig& boundary,
              Field2D<std::uint8_t>& sea) {
    const auto height = z.values();
    const auto is_sea = sea.values();
    std::vector<std::uint32_t> found;  // sea cells; those before `next` are done
    const auto add = [&](std::uint32_t k) {
        if (is_sea[k] == 0 && height[k] <= sea_level_m) {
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

namespace detail {

DepressionFill mark_base_level(const Field2D<double>& z, const BoundaryConfig& boundary) {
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
    DepressionFill result{field(0.0), field(0.0), field(std::uint8_t{0}), field(std::uint8_t{0})};
    mark_sea(z, boundary, result.sea);

    const auto base = result.base_level.values();
    std::copy(result.sea.values().begin(), result.sea.values().end(), base.begin());
    for_outlet_cells(z.nx(), z.ny(), boundary, [&](std::uint32_t k) { base[k] = 1; });
    return result;
}

void flood_filled(const Field2D<double>& z, DepressionFill& result) {
    const int nx = z.nx();
    const int ny = z.ny();
    const auto height = z.values();
    const auto filled = result.filled.values();
    const auto sea = result.sea.values();
    const auto base = result.base_level.values();
    const auto count = static_cast<std::uint32_t>(z.size());

    // 1 once a cell's water surface is set.
    std::vector<std::uint8_t> done(z.size(), 0);
    FloodQueue queue;

    // Seeds: the base-level cells. The whole sea is done from the start; only
    // its shore needs to be in the queue, which keeps the queue small when much
    // of the map is sea.
    for (std::uint32_t k = 0; k < count; ++k) {
        if (base[k] == 0) {
            continue;
        }
        done[k] = 1;
        filled[k] = sea[k] != 0 ? sea_level_m : height[k];
        bool shore = sea[k] == 0;
        if (!shore) {
            for_neighbours(k, nx, ny, [&](std::uint32_t n) { shore = shore || sea[n] == 0; });
        }
        if (shore) {
            queue.push(filled[k], k);
        }
    }

    // Take the lowest water surface reached so far, and extend it to the
    // neighbours not yet reached: a neighbour's surface is its own ground or
    // that level, whichever is higher. A neighbour at that level is no lower
    // than anything in the queue, so it waits in a plain list instead (Barnes,
    // Lehman & Mulla 2014, algorithm 2); the order among equals changes no
    // surface.
    std::vector<std::uint32_t> level_cells;  // reached at the level being spread
    const auto spread = [&](std::uint32_t k, double level) {
        for_neighbours(k, nx, ny, [&](std::uint32_t n) {
            if (done[n] == 0) {
                done[n] = 1;
                filled[n] = std::max(height[n], level);
                if (height[n] > level) {
                    queue.push(filled[n], n);
                } else {
                    level_cells.push_back(n);
                }
            }
        });
    };
    while (!queue.empty()) {
        const Queued lowest = queue.pop();
        spread(lowest.index, lowest.level);
        while (!level_cells.empty()) {
            const std::uint32_t k = level_cells.back();
            level_cells.pop_back();
            spread(k, lowest.level);
        }
    }

    const auto depth = result.lake_depth.values();
    for (std::uint32_t k = 0; k < count; ++k) {
        depth[k] = sea[k] != 0 ? 0.0 : filled[k] - height[k];
    }
}

}  // namespace detail

DepressionFill fill_depressions(const Field2D<double>& z, const BoundaryConfig& boundary) {
    DepressionFill result = detail::mark_base_level(z, boundary);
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
