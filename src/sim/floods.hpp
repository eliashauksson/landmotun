#pragma once

// Internal to lm_sim: how the FILLED SURFACE (sim/depressions.hpp) and the ROUTING SURFACE
// (sim/flow.hpp) are found. Both are fixed by their definitions, whatever the order cells
// are taken in and whatever the tiles and pools below, which only share the work between
// threads. With z the ground:
//
// THE FILL IN TILES (after Barnes 2016). The grid is cut into tiles of `side` cells.
//   1. Each tile is flooded alone, from its base-level cells and from every other cell on
//      the tile's rim at its own ground. Base level has label 0. A rim cell takes the label
//      of a rim cell beside it that has one, else a new one, in increasing order of (z,
//      index). Every other cell gets the label it was reached from. So each cell holds the
//      lowest level at which water gets from it to some cell of its label on the rim, or
//      to base level, inside the tile.
//   2. Two labels that touch, in a tile or across its rim, are joined by the lower of the
//      ways between them: the smallest, over their pairs of neighbours, of the higher of
//      the two levels. From base level, the lowest way to each label is its level: the
//      highest join on it, as small as it can be.
//   3. A cell's filled surface is the higher of what its tile gave and its label's level.
// Every value is a copy of a ground height or of the sea's level, so no tile rounds. (Where
// heights of 0.0 and -0.0 meet, the tiles decide which of the two zeros a cell gets.)
//   Why rim cells may share a label: they are neighbours, and the one that takes the label
// is the higher, so water goes between them at its own ground.
//
// ONE FLOOD (after Barnes, Lehman & Mulla 2014), for a tile, each cell set once:
//   Take the lowest cell c from the queue; call its level L. SPREAD from c: every
//   neighbour n that is not set gets z if z[n] > L, and is grown from. Else it gets L, and
//   is spread from in the same way.
//   GROW from a cell g: every neighbour m that is not set and has z[m] > its level gets z,
//   and is grown from in turn.
//   When there is nothing left to grow from, queue each grown cell that still has a
//   neighbour that is not set. All of them are above L, as FloodQueue needs.
//
// THE ROUTING SURFACE IN POOLS. s is z except where no neighbour's s is below z; there it
// is LIFTED, to its lowest neighbour's s plus epsilon. Since s is never below the filled
// surface:
//   - a cell whose z is not above its lowest filled neighbour is lifted for sure;
//   - one whose z is above it by at most `near` may be, where epsilon adds up beside it;
//   - any other keeps z, unless epsilon adds up to more than `near`.
// A POOL is a connected set of the first two kinds with at least one of the first. No cell
// of a pool has a neighbour in another, so the pools are solved side by side, each from the
// cells around it, which keep z: always the lowest cell not done next, by two lists that
// are each in order, the ground's (sorted) and the lifted cells' (as they come).
//   At the end every cell beside a pool must be above its lowest neighbour's s. If one is
// not, `near` was too small: all is done again with ten times as much.

#include <cstddef>
#include <cstdint>
#include <span>

namespace lm::detail {

inline constexpr int fill_tile_side = 256;     // at most 1024: labels have 16 bits
inline constexpr double pool_near_m = 1e-2;    // `near` at first

// Sets filled, of a grid of nx * ny cells with at least one base-level cell.
void fill_in_tiles(int nx, int ny, std::span<const double> z, std::span<const std::uint8_t> sea,
                   std::span<const std::uint8_t> base, double sea_level_m,
                   std::span<double> filled, int side = fill_tile_side);

// Sets s from the filled surface of the same ground. Throws std::invalid_argument if z is so
// large that adding routing_epsilon_m leaves it unchanged, or there is no base-level cell.
void route_in_pools(int nx, int ny, std::span<const double> z, std::span<const std::uint8_t> base,
                    std::span<const double> filled, std::span<double> s,
                    double near_m = pool_near_m);

}  // namespace lm::detail
