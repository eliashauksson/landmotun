#include "sim/flow.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <limits>
#include <stdexcept>
#include <utility>

#include "core/parallel.hpp"
#include "core/sea_level.hpp"
#include "core/timer.hpp"
#include "sim/neighbours.hpp"

namespace lm {
namespace {

using detail::FloodQueue;
using detail::for_neighbours;
using detail::Queued;

template <typename T>
bool same_grid(const Field2D<T>& field, const Field2D<double>& z) {
    return field.nx() == z.nx() && field.ny() == z.ny() && field.dx() == z.dx() &&
           field.origin_x() == z.origin_x() && field.origin_y() == z.origin_y();
}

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
    for (const double v : z.values()) {
        if (!std::isfinite(v)) {
            throw std::invalid_argument("route_flow: a height is not finite");
        }
    }
}

// Fills s with the ROUTING SURFACE of the header.
void flood_with_epsilon(const Field2D<double>& z, const DepressionFill& fill, Field2D<double>& s) {
    const int nx = z.nx();
    const int ny = z.ny();
    const auto height = z.values();
    const auto surface = s.values();
    const auto sea = fill.sea.values();
    const auto base = fill.base_level.values();
    const auto count = static_cast<std::uint32_t>(z.size());

    // 1 once a cell's s is set.
    std::vector<std::uint8_t> done(z.size(), 0);
    FloodQueue queue;

    // Seeds. All base-level cells are done before the first is taken from the
    // queue, so none of them gets epsilon.
    bool any_base = false;
    for (std::uint32_t k = 0; k < count; ++k) {
        if (base[k] == 0) {
            continue;
        }
        any_base = true;
        done[k] = 1;
        surface[k] = sea[k] != 0 ? sea_level_m : height[k];
        // Open water away from the shore has nothing to spread to.
        bool shore = sea[k] == 0;
        if (!shore) {
            for_neighbours(k, nx, ny, [&](std::uint32_t n) { shore = shore || sea[n] == 0; });
        }
        if (shore) {
            queue.push(surface[k], k);
        }
    }
    if (!any_base) {
        throw std::invalid_argument("route_flow: the fill has no base-level cell");
    }

    while (!queue.empty()) {
        const Queued lowest = queue.pop();
        for_neighbours(lowest.index, nx, ny, [&](std::uint32_t n) {
            if (done[n] != 0) {
                return;
            }
            done[n] = 1;
            surface[n] = height[n] > lowest.level ? height[n] : lowest.level + routing_epsilon_m;
            // Without this, the cells would not drain.
            if (!(surface[n] > lowest.level)) {
                throw std::invalid_argument(
                    "route_flow: the heights are too large for routing_epsilon_m");
            }
            queue.push(surface[n], n);
        });
    }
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

// Builds donor_start and donors from the receivers, by a counting sort.
void list_donors(FlowRouting& routing) {
    const auto receiver = routing.receiver.values();
    const auto count = static_cast<std::uint32_t>(receiver.size());
    auto& start = routing.donor_start;

    // Each cell's number of donors, one place up, then summed into offsets.
    start.assign(receiver.size() + 1, 0);
    for (std::uint32_t k = 0; k < count; ++k) {
        if (receiver[k] != k) {
            ++start[std::size_t{receiver[k]} + 1];
        }
    }
    for (std::size_t k = 1; k < start.size(); ++k) {
        start[k] += start[k - 1];
    }

    // Where the next donor of each cell goes. Taking k in order keeps each
    // cell's donors in index order.
    std::vector<std::uint32_t> next(start.begin(), start.end() - 1);
    routing.donors.resize(start.back());
    for (std::uint32_t k = 0; k < count; ++k) {
        if (receiver[k] != k) {
            routing.donors[next[receiver[k]]++] = k;
        }
    }
}

// Builds the stack: see STACK in the header. Braun & Willett describe it with
// recursion, which would overflow the call stack on a long river.
void order_stack(FlowRouting& routing) {
    const auto receiver = routing.receiver.values();
    const auto count = static_cast<std::uint32_t>(receiver.size());
    routing.stack.reserve(receiver.size());

    std::vector<std::uint32_t> waiting;  // the next cell to take is at the back
    for (std::uint32_t root = 0; root < count; ++root) {
        if (receiver[root] != root) {
            continue;
        }
        waiting.push_back(root);
        while (!waiting.empty()) {
            const std::uint32_t k = waiting.back();
            waiting.pop_back();
            routing.stack.push_back(k);
            // Last donor first, so that the first is taken next.
            for (std::uint32_t d = routing.donor_start[std::size_t{k} + 1];
                 d > routing.donor_start[k]; --d) {
                waiting.push_back(routing.donors[d - 1]);
            }
        }
    }
}

// RECEIVERS, DONORS and STACK of a routing whose surface is set.
void order_routing(const Field2D<std::uint8_t>& base_level, FlowRouting& routing) {
    const Field2D<double>& s = routing.surface;
    routing.receiver = Field2D<std::uint32_t>(s.nx(), s.ny(), s.dx(), s.origin_x(), s.origin_y());
    find_receivers(s, base_level, routing.receiver);
    list_donors(routing);
    order_stack(routing);
}

void set_max_lift(const DepressionFill& fill, FlowRouting& routing) {
    const auto s = routing.surface.values();
    for (std::size_t k = 0; k < s.size(); ++k) {
        routing.max_lift_m = std::max(routing.max_lift_m, s[k] - fill.filled.values()[k]);
    }
}

Field2D<double> empty_surface(const Field2D<double>& z) {
    return {z.nx(), z.ny(), z.dx(), z.origin_x(), z.origin_y()};
}

}  // namespace

FlowRouting route_flow(const Field2D<double>& z, const DepressionFill& fill) {
    check_input(z, fill);

    FlowRouting routing;
    routing.surface = empty_surface(z);
    flood_with_epsilon(z, fill, routing.surface);
    set_max_lift(fill, routing);
    order_routing(fill.base_level, routing);
    return routing;
}

FilledAndRouted fill_and_route(const Field2D<double>& z, const BoundaryConfig& boundary) {
    using Clock = std::chrono::steady_clock;
    FilledAndRouted result;
    const auto start = Clock::now();
    result.fill = detail::mark_base_level(z, boundary);
    const double marking_s = seconds_since(start);
    result.routing.surface = empty_surface(z);
    // The fill's flood and the routing share only the sea and the base level,
    // which neither changes.
    parallel_invoke(
        [&] {
            const auto begun = Clock::now();
            detail::flood_filled(z, result.fill);
            result.fill_s = marking_s + seconds_since(begun);
        },
        [&] {
            const auto begun = Clock::now();
            flood_with_epsilon(z, result.fill, result.routing.surface);
            order_routing(result.fill.base_level, result.routing);
            result.routing_s = seconds_since(begun);
        });
    const auto begun = Clock::now();
    set_max_lift(result.fill, result.routing);  // needs both
    result.routing_s += seconds_since(begun);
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
        case FlowDirection::north: return "N";
        case FlowDirection::north_east: return "NE";
        case FlowDirection::east: return "E";
        case FlowDirection::south_east: return "SE";
        case FlowDirection::south: return "S";
        case FlowDirection::south_west: return "SW";
        case FlowDirection::west: return "W";
        case FlowDirection::north_west: return "NW";
    }
    return "?";
}

}  // namespace lm
