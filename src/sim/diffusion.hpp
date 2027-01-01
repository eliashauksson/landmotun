#pragma once

// Hillslope diffusion (M3): soil creep as linear diffusion, dz/dt = D * lap(z),
// with D the diffusivity in m^2/yr. On soil-covered slopes in temperate
// climates, D is commonly about 0.001 to 0.01 m^2/yr, and higher where frost
// moves the soil (secondary figures: MIT OCW 12.163, 2004, notes on hillslope
// evolution; not checked against the primary studies).
//
// ONE DIFFUSION of d_dt_m2 = D * (time in years), with the rules of IEEE double
// arithmetic (no fused multiply-add).
//
// FIXED AND FREE CELLS, from the fill of the ground at the start of the step.
// Base-level cells and lake cells (lake_depth > 0) are fixed: they never change.
// Their value in a flux is fill.filled: the water surface on sea and lakes, the
// ground on a dry outlet cell. Every other cell is free, and its value is its
// ground height. Creep moves the ground whatever it is made of; how the change
// goes into bedrock and sediment is TWO LAYERS in sim/evolution.hpp.
// In a step with river cells (sim/channels.hpp) those are fixed too, with their
// ground as their value; every other dry cell is free.
//
// SUBSTEPS. r_total = d_dt_m2 / (dx * dx). substeps = ceil(4.0 * r_total), at
// least 1. r = r_total / substeps, which is then at most 1/4, the limit of the
// explicit scheme (dt <= dx^2 / (4 D)). More than max_diffusion_substeps is
// refused. At r = 1/4 exactly, a checkerboard pattern changes sign each substep
// and does not decay.
//
// EACH SUBSTEP takes every value from the heights at its start (Jacobi), so the
// order of the cells does not matter. For each free cell c and each of its 4
// neighbours nb (west, east, south, north):
//   f = r * (value(nb) - value(c))
// with f = 0.0 where there is no neighbour, so nothing crosses the map's edge, and
// f = 0.0 where nb is a river cell and f would be above 0.
// Then, in this order of operations,
//   net = (f_west + f_east) + (f_south + f_north)
//   ground[c] = value(c) + net.
// The brackets make a mirrored or transposed surface give the mirrored or
// transposed result bit for bit.
//
// Between two free cells, the two fluxes are exact negatives of each other. A
// flux with a fixed neighbour crosses the boundary of the free ground: where
// f > 0 it counts as in, where f < 0, -f counts as out. Creep into the sea or
// an outlet cell therefore counts as out; what reaches the sea at a mouth cell
// is also given to the mouths, whose fans keep it (sim/deltas.hpp). Creep into a
// lake cell counts as out too, unless the lake's groups are given (LAKES, sim/lakes.hpp): then -f
// is added to the creep of the cell's group instead of to out_m3, and the lakes
// stage of the step decides how much of it the lake keeps. Creep into a river cell
// is handed over (THE HAND-OVER, sim/channels.hpp) and does not count as out. A fixed
// cell that is not a river cell can also give: a dry outlet cell above its neighbour does, and so does a
// water surface above a shore cell that erosion brought below it within the
// step.
//
// With r <= 1/4 a new height is a mean, with weights >= 0, of the old values of
// the cell and its neighbours, so it stays within their range.
//
// ROUNDING, for the rock ledger (sim/evolution.hpp). The change of a free cell
// differs from the sum of its four f by at most half the spacing of doubles at
// each of f_west + f_east, f_south + f_north, net and the new height. These
// four, times dx * dx, are added over every free cell and substep.

#include <cstddef>
#include <cstdint>
#include <span>
#include <utility>
#include <vector>

#include "core/field2d.hpp"
#include "core/ledger.hpp"
#include "sim/channels.hpp"
#include "sim/deltas.hpp"
#include "sim/depressions.hpp"
#include "sim/lakes.hpp"

namespace lm {

inline constexpr std::int64_t max_diffusion_substeps = 1000;

// The substeps of SUBSTEPS. Throws std::invalid_argument for a d_dt_m2 that is
// not finite or is negative, a dx_m that is not finite and positive, or more
// than max_diffusion_substeps.
std::int64_t diffusion_substeps(double d_dt_m2, double dx_m);

struct DiffusionReport {
    double in_m3 = 0.0;        // from fixed cells into free ones, m^3
    double out_m3 = 0.0;       // from free cells into fixed ones, m^3, but not into
                               // river cells or the lake cells of the groups given
    double handed_m3 = 0.0;    // from free cells into river cells, m^3
    double rounding_m3 = 0.0;  // ROUNDING, m^3
    std::int64_t substeps = 0;
};

// What creep in one substep moves across the edge of the hillside: the contacts of free
// cells with fixed ones (base level, lake or river cells), for each 16 rows of free cells.
// The lists have room for every contact when it is made, so that a step can make it before
// it changes the world. river is that of the step's river cells, or empty.
struct CreepEdge {
    static constexpr std::size_t rows_per_part = 16;

    struct Part {
        // The fixed cell and the flux from it into the free one, m, in the order of the
        // free cells. Below 0 the fixed cell gets it.
        std::vector<std::pair<std::size_t, double>> flux;
        CompensatedSum rounding_m;
    };

    CreepEdge(const DepressionFill& fill, std::span<const std::uint8_t> river);

    std::vector<Part> parts;
};

// ONE DIFFUSION, in place on ground. fill is that of the ground at the start of
// the step. old is working space, which is resized to one value per cell; with
// that size already, and with an edge made for this fill and these river cells, nothing is
// allocated; without one it makes its own. lakes, if not null, are the groups of
// that ground; their creep is added to. mouths, if not null, get -f of every
// contact that moves material into one of them (SOURCES, sim/deltas.hpp); it is
// still counted in out_m3. hand_over, if not null, holds the step's river cells and
// gets what creeps into them. Throws std::invalid_argument, before
// any height changes, for grids that differ and for what diffusion_substeps
// rejects. Heights must be small enough that four times the largest of them is
// finite; advance checks that.
DiffusionReport diffuse_hillslope(Field2D<double>& ground, const DepressionFill& fill,
                                  double d_dt_m2, std::vector<double>& old,
                                  LakeGroups* lakes = nullptr, RiverMouths* mouths = nullptr,
                                  HandOver* hand_over = nullptr, CreepEdge* edge = nullptr);

}  // namespace lm
