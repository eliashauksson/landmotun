#pragma once

// Flow routing: where the water of each cell goes, and an order in which to
// walk the cells downstream or upstream. Each cell passes its water to one of
// its 8 neighbours (D8, O'Callaghan & Mark 1984).
//
// Cells are indices k = j * nx + i. Sea, base level and the filled surface are
// those of sim/depressions.hpp; neighbours are the 8 around a cell, and edges
// do not wrap around. The rules below fix every result bit for bit, in IEEE
// double arithmetic without fused multiply-add. Heights are in metres.
//
// ROUTING SURFACE. The filled surface is flat on lakes and plateaus, so it
// cannot say where their water goes. The routing surface s is a second surface
// on the same ground that rises by at least a little on each step away from the
// drain (Priority-Flood+epsilon, Barnes, Lehman & Mulla 2014). It is the
// solution of
//   s[k] = the fill's sea level on sea, z[k] on other outlet cells;
//   s[k] = z[k] if z[k] > L, else L + routing_epsilon_m (rounded to a double),
//          on every other cell, where L is the lowest s among its neighbours,
// which has exactly one solution (tools/python/check_routing.py says why). So a
// base-level cell never gets epsilon, and every other cell has a neighbour with
// a strictly lower s. s is never below the filled surface. A cell whose ground
// is above L, even by less than epsilon, keeps its ground height. How s is found
// does not change it: FLOODS, sim/neighbours.hpp.
//
// RECEIVER. The cell a cell's water goes to. A base-level cell is its own
// receiver: flow ends there. Every other cell takes, among its neighbours n with
// s[k] - s[n] > 0, the one with the largest slope (s[k] - s[n]) / d, where d is
// dx for a neighbour in the same row or column and std::sqrt(2.0) * dx for a
// diagonal one. Among equal slopes, the lowest index wins. Since each receiver
// is strictly lower on s, following receivers cannot cycle and ends at a
// base-level cell. Receivers are chosen on s alone, so they can differ from
// steepest descent on the ground.
//
// DONORS. The donors of cell r are the cells k != r whose receiver is r, in
// increasing index order.
//
// STACK. Every cell once, each after its receiver (Braun & Willett 2013,
// section 2). The roots, which are the base-level cells, are taken in
// increasing index order. Each is followed by its whole tree in depth-first
// preorder: a cell, then for each of its donors in increasing index order, that
// donor's tree. Walking the stack forwards goes upstream; backwards, every cell
// comes before its receiver.
//
// PIECES OF THE STACK. A root's tree is one run of the stack, and a cell's
// receiver is in the cell's own tree. So is the exit of a lake's group
// (sim/lakes.hpp), since it is the receiver of every lake cell that leads out of
// the group. A walk along the stack in which a cell reads and writes only its own
// values, its receiver's and its group's therefore reads nothing of another tree,
// and the walks run the pieces that stack_cuts marks on several threads
// (for_stack_pieces). A tree is never cut here; the rivers' erosion, which walks many
// times a step, cuts large ones by the rules of sim/river_stack.hpp.

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "core/field2d.hpp"
#include "core/parallel.hpp"
#include "core/snapshot.hpp"
#include "core/timer.hpp"
#include "sim/depressions.hpp"

namespace lm {

// The smallest rise of the routing surface across a flat. Part of the
// definition of the routing surface, not a setting.
inline constexpr double routing_epsilon_m = 1e-6;

struct FlowRouting {
    Field2D<double> surface;          // the routing surface s, metres
    Field2D<std::uint32_t> receiver;  // each cell's receiver; itself on base level
    // The donors of cell k are donors[donor_start[k]] up to, not including,
    // donors[donor_start[k + 1]].
    std::vector<std::uint32_t> donor_start;  // one more entry than there are cells
    std::vector<std::uint32_t> donors;       // one entry per cell that is not a root
    std::vector<std::uint32_t> stack;        // one entry per cell
    // Where the PIECES OF THE STACK start, and the stack's size last. Each is a
    // whole number of trees and, but for the last, at least cells_per_task cells.
    // Empty: the stack is one piece.
    std::vector<std::uint32_t> stack_cuts;
    // The largest amount by which s is above the filled surface: how much
    // height epsilon added.
    double max_lift_m = 0.0;

    std::size_t pieces() const { return stack_cuts.empty() ? 1 : stack_cuts.size() - 1; }
    // The cells of piece i, in the stack's order.
    std::span<const std::uint32_t> piece(std::size_t i) const {
        const std::span<const std::uint32_t> all(stack);
        return stack_cuts.empty() ? all
                                  : all.subspan(stack_cuts[i], stack_cuts[i + 1] - stack_cuts[i]);
    }
};

// Calls body(i, routing.piece(i)) for every piece, on any threads and in any order.
template <class Body>
void for_stack_pieces(const FlowRouting& routing, Body body) {
    parallel_for(routing.pieces(), 1, [&](std::size_t begin, std::size_t end) {
        for (std::size_t i = begin; i < end; ++i) {
            body(i, routing.piece(i));
        }
    });
}

// Routes the flow over the ground surface z (metres). fill must be
// fill_depressions of this z: only its grid is checked against z, and passing
// the fill of other ground gives wrong results or an exception. Throws
// std::invalid_argument for an empty field, one with 2^32 cells or more, a
// height that is not finite, a fill on a different grid or without any
// base-level cell, or heights so large that adding routing_epsilon_m leaves
// them unchanged.
FlowRouting route_flow(const Field2D<double>& z, const DepressionFill& fill);

struct FilledAndRouted {
    DepressionFill fill;
    FlowRouting routing;
};

// fill_depressions and then route_flow of the same ground, the sea at level_m, with the
// fill's flood beside the routing on two threads. The results are those of the two calls.
// Appends the wall-clock times of "fill", "routing" (the routing surface) and
// "order" (receivers, donors and stack) to timings; the fill runs beside the other
// two, so their sum is more than the call took.
FilledAndRouted fill_and_route(const Field2D<double>& z, const BoundaryConfig& boundary,
                               double level_m, std::vector<Timing>& timings);

// Appends the fields "filled_m", "routing_surface_m" and "receiver_index" to a
// snapshot of the same grid as both fill and routing, else
// std::invalid_argument, leaving the snapshot unchanged. receiver_index is each
// cell's receiver as a double, which holds every cell index exactly. They are
// records for tools that check the routing (tools/python/check_routing.py):
// all three follow from the ground and the boundary, and world_from_snapshot
// ignores them.
void add_routing_fields(Snapshot& snapshot, const DepressionFill& fill, const FlowRouting& routing);

// The compass direction from a cell to its receiver (north is towards larger j).
// none is a cell that is its own receiver: flow ends there.
enum class FlowDirection { none, north, north_east, east, south_east, south, south_west, west,
                           north_west };

// The direction of cell (i, j), which must be inside the grid, given the
// receivers of a FlowRouting. Throws std::invalid_argument if the receiver is
// neither the cell itself nor one of its 8 neighbours.
FlowDirection flow_direction(const Field2D<std::uint32_t>& receiver, int i, int j);

// "none", "north", "north-east", "east" and so on.
const char* flow_direction_name(FlowDirection direction);

}  // namespace lm
