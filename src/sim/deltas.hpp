#pragma once

// Deltas (M4, S32): of what rivers, creep and slides bring to the sea, a share stays
// there, placed around each mouth, and the rest leaves the map, but for what marshes take
// of it (MARSHES, sim/marshes.hpp). What a fan puts on the outlet cells, or has no sea
// left for, leaves too. All with the rules of IEEE double arithmetic (no fused
// multiply-add).
// tools/python/check_step.py is the second version.
//
// Volumes here are metres of height over one cell, as in FLUX (sim/erosion.hpp).
//
// SOURCES. The mouth cells are the sea cells of the water at the start of the
// step that are not outlet cells and have one of their 8 neighbours not sea
// (only they can receive anything). For each, V is
//   the flux that arrives there, from the final heights (q_in of FLUX; 0 if
//   erosion did not run),
//   then, for every contact of diffusion that moved material into the cell, -f
//   added to it with a plain sum, in the order the contacts are met
//   (sim/diffusion.hpp),
//   then what landslides bring to the cell, added the same way
//   (sim/landslides.hpp),
//   then, once, what creep and slides handed to the rivers that end there, if it is
//   not 0 (PASSING DOWN, sim/channels.hpp).
// In a step that carries THE LOAD (sim/channels.hpp) the order is another: V starts at 0,
// then creep, then landslides, each added as above, then, once and if it is not 0, the
// flux that arrives, which holds what was handed over.
// A mouth with V > 0 is a source. With V <= 0 (NEGATIVE FLUX, sim/erosion.hpp)
// nothing happens there, and V stays part of what left. What rivers, creep or
// slides bring straight to an outlet cell, sea or dry, leaves the map.
//
// THE SHARE (AF3). Of each source's V the sea keeps at most
//   K = kept_share * V,
// the volume its fan is built with, and lets B = V - K go (the bypass). The B of all
// sources is the mud of MARSHES (sim/marshes.hpp), and what those don't take of it leaves
// the map in the same step. With kept_share = 1 K is V and B is 0. A source whose K is not
// above 0 builds no fan.
//
// ORDER. Sources are filled one after another, by decreasing V, then by
// increasing cell index. Each sees the ground the earlier ones left.
//
// Each fan is built by the rules of sim/fan.hpp (SHAPE, ROUGHNESS, FILL, DEPOSITS),
// with K, the source's cell, and the sea of the start of the step as its basin. In a step in
// which the sea RISES, that is, whose level (THE LEVEL OF A STEP, sim/evolution.hpp) less
// sea_level_at the step's start is above least_sea_rise_m, it also covers low land (THE
// BACKFILL, sim/fan.hpp). The least rise is for times that are sums of steps with rounding:
// one that starts a hair before the sea stands must count as standing. Over 98,000 steps
// of 909.09 yr that hair grows to 2900 s, in which the default sea rises by 1.1e-6 m. What it
// puts on outlet cells, and the rest of a SHUT IN fan, leave the map. A fan always has
// an outlet cell to leave through: sea is what an outlet cell reaches through sea cells
// (sim/depressions.hpp).
//
// A cell raised above sea level is land at the next step. Sea cut off from the
// outlets by a delta is a lake at the next fill.
//
// ROUNDING, for the rock ledger (sim/evolution.hpp), for each source: half the
// spacing of doubles at each sum into V after the first, and ROUNDING of its fan
// (sim/fan.hpp). Rounding K costs nothing: the ledger takes K - export off its outputs,
// and the same K is laid down. B is off by half its spacing, which costs nothing either:
// what the marshes lay down of it is counted itself (ROUNDING, sim/marshes.hpp).

#include <cstddef>
#include <cstdint>
#include <vector>

#include "core/config.hpp"
#include "core/field2d.hpp"
#include "sim/depressions.hpp"
#include "sim/fan.hpp"

namespace lm {

inline constexpr double least_sea_rise_m = 1e-4;  // far over rounding, far under any real rise

// The mouth cells in increasing index and the V of each, m.
struct RiverMouths {
    std::vector<std::uint32_t> cells;
    std::vector<double> volume_m;
    double rounding_m = 0.0;  // of the sums into volume_m
    bool sea_rises = false;   // in the step: its fans go on over LAND (sim/fan.hpp)
    FanSpace space;

    // Adds v to the V of the cell, if it is a mouth cell.
    void add(std::size_t cell, double v);
};

// The mouth cells of the fill of the ground at the start of a step, with V = 0.
// Throws std::invalid_argument for 2^32 cells or more.
RiverMouths find_river_mouths(const DepressionFill& fill, const BoundaryConfig& boundary,
                              bool sea_rises);

struct DeltaFill {
    double placed_m3 = 0.0;    // what the fans keep
    double export_m3 = 0.0;    // what fans put on outlet cells, and what shut-in
                               // fans had no sea left for, off the map
    double bypass_m = 0.0;     // the B of THE SHARE of all sources, metres of height
                               // over one cell
    double bypass_m3 = 0.0;    // the same, m^3: off the map without a fan, but for what
                               // marshes take of it (sim/marshes.hpp)
    double rounding_m3 = 0.0;  // ROUNDING, m^3
    std::size_t sources = 0;
    std::size_t shut_in = 0;  // fans that ended SHUT IN
    // See FanTotals. Rounding only, so far below 1: a test holds it.
    double largest_rest = 0.0;
};

// ORDER, FILL and DEPOSITS: raises the sediment of the sea cells and, if
// mouths.sea_rises, of LAND (THE BACKFILL, sim/fan.hpp). mouths.cells
// holds sea cells that are not outlet cells, as find_river_mouths gives them
// (not checked). fill is that
// of the ground at the start of the step; bedrock is read only. Throws
// std::invalid_argument for grids that differ, slopes that are not finite and
// positive, a roughness that is not finite and 0 or more and a kept_share outside 0
// to 1. offsets, for tests
// that turn them with the ground, replaces the o of ROUGHNESS cell by cell.
DeltaFill fill_deltas(RiverMouths& mouths, const DepressionFill& fill,
                      const BoundaryConfig& boundary, const DeltaConfig& delta,
                      const Field2D<double>& bedrock, Field2D<double>& sediment,
                      const Field2D<double>* offsets = nullptr);

}  // namespace lm
