#include "sim/flow.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <limits>
#include <stdexcept>
#include <utility>

#include "core/parallel.hpp"
#include "core/timer.hpp"
#include "sim/cell_loops.hpp"
#include "sim/floods.hpp"
#include "sim/neighbours.hpp"

namespace lm {
namespace {

using detail::for_neighbours;

void check_input(const Field2D<double>& z, const DepressionFill& fill) {
    if (z.empty()) {
        throw std::invalid_argument("route_flow: the field is empty");
    }
    // Cell indices are kept in 32 bits.
    if (z.size() > std::numeric_limits<std::uint32_t>::max()) {
        throw std::invalid_argument("route_flow: the grid has too many cells");
    }
    if (!(same_grid(fill.filled, z) && same_grid(fill.sea, z) && same_grid(fill.base_level, z))) {
        throw std::invalid_argument("route_flow: the fill is not on the terrain's grid");
    }
    const auto height = z.values();
    detail::each_cell(height.size(), [&](std::size_t k) {
        if (!std::isfinite(height[k])) {
            throw std::invalid_argument("route_flow: a height is not finite");
        }
    });
}

// Sets each cell's receiver: see RECEIVER in the header.
void find_receivers(const Field2D<double>& s, const Field2D<std::uint8_t>& base_level,
                    Field2D<std::uint32_t>& receivers) {
    const int nx = s.nx();
    const int ny = s.ny();
    const auto surface = s.values();
    const auto base = base_level.values();
    const auto receiver = receivers.values();
    const auto count = static_cast<std::uint32_t>(s.size());
    const auto width = static_cast<std::uint32_t>(nx);
    const double straight_m = s.dx();
    const double diagonal_m = std::sqrt(2.0) * s.dx();

    const auto find = [&](std::uint32_t k) {
        receiver[k] = k;
        if (base[k] != 0) {
            return;
        }
        double steepest = 0.0;
        for_neighbours(k, nx, ny, [&](std::uint32_t n) {
            const double drop = surface[k] - surface[n];
            if (!(drop > 0.0)) {
                return;
            }
            const bool diagonal = n % width != k % width && n / width != k / width;
            const double slope = drop / (diagonal ? diagonal_m : straight_m);
            // The first lower neighbour is taken even if its slope rounds to 0.
            // After that only a steeper one replaces it, so ties keep the
            // lowest index.
            if (receiver[k] == k || slope > steepest) {
                receiver[k] = n;
                steepest = slope;
            }
        });
        if (receiver[k] == k) {
            throw std::logic_error("route_flow: a cell has no lower neighbour");
        }
    };
    parallel_for(count, cells_per_task, [&](std::size_t begin, std::size_t end) {
        for (std::size_t k = begin; k < end; ++k) {
            find(static_cast<std::uint32_t>(k));
        }
    });
}

// Builds donor_start and donors from the receivers. A cell's donors are among its
// neighbours, so each block of cells lists its own.
void list_donors(FlowRouting& routing) {
    const auto receiver = routing.receiver.values();
    const int nx = routing.receiver.nx();
    const int ny = routing.receiver.ny();
    auto& start = routing.donor_start;
    start.resize(receiver.size() + 1);
    start[0] = 0;
    // First counted from each block's first cell.
    std::vector<std::uint32_t> before(detail::cell_blocks(receiver.size()) + 1, 0);
    parallel_for(receiver.size(), cells_per_task, [&](std::size_t begin, std::size_t end) {
        std::uint32_t donors = 0;
        for (std::size_t k = begin; k < end; ++k) {
            const auto c = static_cast<std::uint32_t>(k);
            for_neighbours(c, nx, ny, [&](std::uint32_t n) { donors += receiver[n] == c; });
            start[k + 1] = donors;
        }
        before[begin / cells_per_task + 1] = donors;
    });
    for (std::size_t b = 1; b < before.size(); ++b) {
        before[b] += before[b - 1];
    }
    routing.donors.resize(before.back());
    parallel_for(receiver.size(), cells_per_task, [&](std::size_t begin, std::size_t end) {
        const std::uint32_t first = before[begin / cells_per_task];
        std::uint32_t next = first;
        for (std::size_t k = begin; k < end; ++k) {
            const auto c = static_cast<std::uint32_t>(k);
            start[k + 1] += first;
            if (start[k + 1] != next) {  // for_neighbours goes in index order
                for_neighbours(c, nx, ny, [&](std::uint32_t n) {
                    if (receiver[n] == c) {
                        routing.donors[next++] = n;
                    }
                });
            }
        }
    });
}

// Builds the stack and its cuts: see STACK in the header. Each block of cells makes the
// trees of its roots. Braun & Willett describe it with recursion, which would overflow the
// call stack on a long river.
void order_stack(FlowRouting& routing) {
    const auto receiver = routing.receiver.values();
    struct Trees {
        std::vector<std::uint32_t> stack;
        std::vector<std::size_t> start;  // of each tree, in stack
    };
    std::vector<Trees> of_block(detail::cell_blocks(receiver.size()));
    parallel_for(receiver.size(), cells_per_task, [&](std::size_t begin, std::size_t end) {
        Trees trees;
        std::vector<std::uint32_t> waiting;  // the next cell to take is at the back
        for (std::size_t root = begin; root < end; ++root) {
            if (receiver[root] != root) {
                continue;
            }
            trees.start.push_back(trees.stack.size());
            waiting.push_back(static_cast<std::uint32_t>(root));
            while (!waiting.empty()) {
                const std::uint32_t k = waiting.back();
                waiting.pop_back();
                trees.stack.push_back(k);
                // Last donor first, so that the first is taken next.
                for (std::uint32_t d = routing.donor_start[std::size_t{k} + 1];
                     d > routing.donor_start[k]; --d) {
                    waiting.push_back(routing.donors[d - 1]);
                }
            }
        }
        of_block[begin / cells_per_task] = std::move(trees);
    });

    routing.stack_cuts.assign(1, 0);
    std::vector<std::size_t> first(of_block.size() + 1, 0);
    for (std::size_t b = 0; b < of_block.size(); ++b) {
        for (const std::size_t start : of_block[b].start) {
            const std::size_t at = first[b] + start;
            if (at - routing.stack_cuts.back() >= cells_per_task) {
                routing.stack_cuts.push_back(static_cast<std::uint32_t>(at));
            }
        }
        first[b + 1] = first[b] + of_block[b].stack.size();
    }
    routing.stack_cuts.push_back(static_cast<std::uint32_t>(receiver.size()));
    routing.stack.resize(receiver.size());
    parallel_for(of_block.size(), 1, [&](std::size_t begin, std::size_t end) {
        for (std::size_t b = begin; b < end; ++b) {
            std::ranges::copy(of_block[b].stack, routing.stack.data() + first[b]);
        }
    });
}

// RECEIVERS, DONORS and STACK of a routing whose surface is set.
void order_routing(const Field2D<std::uint8_t>& base_level, FlowRouting& routing) {
    const Field2D<double>& s = routing.surface;
    routing.receiver = Field2D<std::uint32_t>(s.nx(), s.ny(), s.dx(), s.origin_x(), s.origin_y());
    find_receivers(s, base_level, routing.receiver);
    list_donors(routing);
    order_stack(routing);
}

// Sets the routing surface and max_lift_m.
void make_surface(const Field2D<double>& z, const DepressionFill& fill, FlowRouting& routing) {
    routing.surface = Field2D<double>(z.nx(), z.ny(), z.dx(), z.origin_x(), z.origin_y());
    const auto s = routing.surface.values();
    const auto filled = fill.filled.values();
    detail::route_in_pools(z.nx(), z.ny(), z.values(), fill.base_level.values(), filled, s);
    routing.max_lift_m =
        detail::largest_of(s.size(), [&](std::size_t k) { return s[k] - filled[k]; });
}

}  // namespace

FlowRouting route_flow(const Field2D<double>& z, const DepressionFill& fill) {
    check_input(z, fill);

    FlowRouting routing;
    make_surface(z, fill, routing);
    order_routing(fill.base_level, routing);
    return routing;
}

FilledAndRouted fill_and_route(const Field2D<double>& z, const BoundaryConfig& boundary,
                               double level_m, std::vector<Timing>& timings) {
    auto begun = std::chrono::steady_clock::now();
    const auto time = [&](const char* name) {
        timings.push_back({name, seconds_since(begun)});
        begun = std::chrono::steady_clock::now();
    };
    FilledAndRouted result;
    result.fill = fill_depressions(z, boundary, level_m);
    time("fill");
    make_surface(z, result.fill, result.routing);
    time("routing");
    order_routing(result.fill.base_level, result.routing);
    time("order");
    return result;
}

void add_routing_fields(Snapshot& snapshot, const DepressionFill& fill,
                        const FlowRouting& routing) {
    const auto on_grid = [&snapshot](const auto& field) {
        return field.nx() == snapshot.nx && field.ny() == snapshot.ny &&
               field.dx() == snapshot.dx_m && field.origin_x() == snapshot.origin_x_m &&
               field.origin_y() == snapshot.origin_y_m;
    };
    if (!(on_grid(fill.filled) && on_grid(routing.surface) && on_grid(routing.receiver))) {
        throw std::invalid_argument(
            "add_routing_fields: the routing is not on the snapshot's grid");
    }
    const Field2D<std::uint32_t>& receiver = routing.receiver;
    Field2D<double> index(receiver.nx(), receiver.ny(), receiver.dx(), receiver.origin_x(),
                          receiver.origin_y());
    // Exact: a double holds every 32-bit integer.
    std::copy(receiver.values().begin(), receiver.values().end(), index.values().begin());
    snapshot.fields.push_back({"filled_m", fill.filled});
    snapshot.fields.push_back({"routing_surface_m", routing.surface});
    snapshot.fields.push_back({"receiver_index", std::move(index)});
}

FlowDirection flow_direction(const Field2D<std::uint32_t>& receiver, int i, int j) {
    const auto width = static_cast<std::uint32_t>(receiver.nx());
    const std::uint32_t to = receiver.at(i, j);
    const int di = static_cast<int>(to % width) - i;
    const int dj = static_cast<int>(to / width) - j;
    if (to >= receiver.size() || di < -1 || di > 1 || dj < -1 || dj > 1) {
        throw std::invalid_argument("flow_direction: the receiver is not a neighbour");
    }
    using enum FlowDirection;
    // Rows dj = -1, 0, 1 (south first); columns di = -1, 0, 1 (west first).
    constexpr FlowDirection table[3][3] = {{south_west, south, south_east},
                                           {west, none, east},
                                           {north_west, north, north_east}};
    return table[dj + 1][di + 1];
}

const char* flow_direction_name(FlowDirection direction) {
    switch (direction) {
        case FlowDirection::none: return "none";
        case FlowDirection::north: return "north";
        case FlowDirection::north_east: return "north-east";
        case FlowDirection::east: return "east";
        case FlowDirection::south_east: return "south-east";
        case FlowDirection::south: return "south";
        case FlowDirection::south_west: return "south-west";
        case FlowDirection::west: return "west";
        case FlowDirection::north_west: return "north-west";
    }
    return "?";
}

}  // namespace lm
