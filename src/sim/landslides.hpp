#pragma once

// Slope collapse (M4, S35): where the ground stands steeper than its material's
// limit, a landslide cuts it down to the limit, the debris runs downhill, and
// what it then leaves too steep settles.
// All with the rules of IEEE double arithmetic (no fused multiply-add).
// tools/python/check_step.py is the second version.
//
// LIMITS. Slopes are height over distance between a cell and each of its 8
// neighbours, with the distance d = dx, or dx * sqrt(2.0) on a diagonal. Ls is
// [landslides] sediment_slope. Each cell also has a rock limit Lr: that of hard
// rock if its factor (sim/geology.hpp), found for the step's start as for
// erosion, is below 1, else that of soft rock. A slide that reaches a deeper
// layer keeps the limit of the step's start. The three slopes need no order: by
// F below, a rock limit under Ls acts as Ls.
//
// FIXED AND FREE CELLS as in diffusion (sim/diffusion.hpp): base-level and lake
// cells never fail, and their value is fill.filled. In a step with river cells
// (sim/channels.hpp) those never fail either, and their value is their ground,
// bedrock + sediment as stored. Every other cell is free, and its value is its
// ground.
//
// THE STAGE is CUT, then RUNOUT, each once, then SWEEPS. For a free cell c, with
// value v and bedrock b,
//   Ts = the least of v(nb) + Ls * d over its neighbours,
//   Tr = the least of v(nb) + Lr(c) * d,
//   F(c) = max(Ts, min(b, Tr)).
// Sediment stands no higher than Ts, bedrock no higher than Tr. A cell FAILS if
// v - F(c) > landslide_tolerance_m. With no failing cell nothing is changed.
//
// CUT. The new surface t is the greatest solution of t(c) = min(v(c), F(c) of t)
// on the free cells, with t = v on the fixed ones: a cell lowered lowers what its
// neighbours may stand at, so one slide reaches as far upslope as it must. It is
// found from the cells that fail (F(c) < v(c) by any amount): each lowered cell
// goes into a queue by its new value, lowest first, and when taken its
// neighbours are tried again. Every value taken on the way is at or above the
// greatest solution, since F grows with its inputs, and at the end no neighbour
// can lower any cell, so the order does not change the result. Each lowered
// cell loses cut = v - t, into the layers by TWO LAYERS (sim/evolution.hpp).
//
// RUNOUT, on the surface after the cut, g = bedrock + sediment (a fixed cell's
// value as before). The lower neighbours of a cell are those with a value below
// g, never equal; the slope S to each is (g - value) / d. Free cells that have
// debris are taken from the highest down. For each,
//   in   = what its higher neighbours pass to it (GATHERING),
//   Smax = its largest S,
//   dep  = in * (1 - (Smax / Ls)^2) if Smax < Ls, else 0
// (Carretier et al. 2016, as in HyLands, Campforts et al. 2020, eq. 11 and 12,
// whose transport length is dx / (1 - (S / Sc)^2), so a cell keeps dx / L of
// what arrives; Sc = Ls. The share kept is per cell, so debris travels a number
// of cells, not of metres.) If in - dep is at most landslide_trace_m, dep = in:
// the share kept is never all of it on a slope, and without this a vanishing
// rest would be followed down every path to the sea. It passes on
// out = (in - dep) + cut, to each lower neighbour in the share S / W, W the sum
// of its S in the order of GATHERING. A cell with no lower neighbour keeps
// in + cut as dep. All deposits are added to sediment after all debris is
// routed, so g does not change while it is.
//
// SWEEPS. Runout alone leaves too steep what it drops where the slope ends: all
// of it stays in the first flat cell. So, while any free cell fails, a sweep
// moves part of each failing cell's excess one cell on. All amounts are found
// from the surface at the sweep's start, so the order of the cells does not
// matter. A failing cell c, with m = v - (v - 0.5 * (v - F(c))) (rounded in each
// operation), is lowered to v - m, into the layers by TWO LAYERS; m goes to the
// neighbours with W(nb) = (v - v(nb)) - Ls * d above 0, in the share W(nb) / the
// sum of them in the order of GATHERING. Then each free cell that was passed to gets
// in (GATHERING) added to its sediment. A pile on flat ground ends as a cone of
// slope Ls, within what 8 neighbours allow. At most max_landslide_sweeps are run
// in a step; what is then left over is dealt with in later steps.
//
// GATHERING. in = ((w + e) + (s + n)) + ((sw + ne) + (se + nw)), each what the
// neighbour on that side passes here (out or m, times its share), 0 where there
// is none. The
// brackets make a rotated, mirrored or transposed surface give the rotated,
// mirrored or transposed result bit for bit.
//
// WHAT REACHES A FIXED CELL, gathered the same way once the free cells of the
// runout or of a sweep are done, in increasing cell index: in a lake cell it is added to the creep of the
// cell's group (LAKES, sim/lakes.hpp); in a river cell it is handed over (THE
// HAND-OVER, sim/channels.hpp); elsewhere it leaves, and a sea cell also
// gives it to the mouths (SOURCES, sim/deltas.hpp).
//
// ROUNDING, for the rock ledger (sim/evolution.hpp), u = 2^-53, over the whole
// stage and times dx * dx:
//   - a cell lowered by the cut or a sweep: half_spacing of what it lost, and
//     the split's (as for diffusion);
//   - a cell that debris passes in the runout: 3u * in (GATHERING), half_spacing
//     at dep, at in - dep and at out, and 6u * out for the shares (the sum, the
//     quotient and the product); the new sediment's half_spacing where dep > 0;
//   - a cell that fails in a sweep: 6u * m for its shares;
//   - a free cell a sweep passes to: 3u * in, and the new sediment's
//     half_spacing;
//   - a fixed cell that anything reaches: 3u * in.

#include <cstddef>
#include <cstdint>
#include <span>
#include <utility>
#include <vector>

#include "core/config.hpp"
#include "core/field2d.hpp"
#include "sim/channels.hpp"
#include "sim/deltas.hpp"
#include "sim/depressions.hpp"
#include "sim/lakes.hpp"

namespace lm {

inline constexpr int max_landslide_sweeps = 10'000;
inline constexpr double landslide_tolerance_m = 1e-3;  // see THE STAGE
inline constexpr double landslide_trace_m = 1e-6;      // see RUNOUT

// The working space of collapse_slopes, all of it allocated when it is made, so
// that a step makes it before it changes the world. The lists' room is only
// reserved: memory is used as far as the slides fill them.
struct LandslideSpace {
    explicit LandslideSpace(std::size_t cells = 0);

    // One value per cell. None is set here: the stage writes each before it reads it.
    RawVector<double> value;  // the ground, or the water surface of sea and lakes
    // F of the candidates; of a lowered cell, its value before the cut.
    RawVector<double> target;
    // Of a lowered cell its cut; then, of a free cell that something reached, what
    // it keeps (the runout) or gets (a sweep).
    RawVector<double> cut;
    RawVector<double> out;           // what a cell passes on, 0 for others
    RawVector<double> total_weight;  // of a cell that passes on: its shares' sum
    RawVector<std::uint8_t> mark;

    std::vector<std::uint32_t> candidates;
    std::vector<std::uint32_t> lowered;
    std::vector<std::uint32_t> routed;     // the free cells anything reached
    std::vector<std::uint32_t> receivers;  // the fixed cells anything reached
    std::vector<std::pair<double, std::uint32_t>> queue;
};

struct LandslideReport {
    double cut_m3 = 0.0;        // what the cut and the sweeps took from cells, m^3
    double deposited_m3 = 0.0;  // what free cells got, m^3
    double lake_m3 = 0.0;       // what reached lake cells, m^3
    double handed_m3 = 0.0;     // what reached river cells, m^3
    double out_m3 = 0.0;        // what reached the sea and outlet cells, m^3
    double rounding_m3 = 0.0;   // ROUNDING, m^3
    std::int64_t sweeps = 0;
    std::size_t cut_cells = 0;  // lowered by the cut, then in each sweep
    // The largest v - F left when the sweeps ran out, m; 0 if nothing was left.
    double left_over_m = 0.0;
};

// THE STAGE above, until no cell fails. fill is that of the
// ground at the start of the step. k_factor holds each cell's rock factor, or is
// empty for soft rock everywhere. lakes, mouths and hand_over as for
// diffuse_hillslope. The
// slopes must be on (LandslideConfig::on) and valid. Throws
// std::invalid_argument, before any height changes, for layers, space or factors
// that do not fit the fill's grid.
LandslideReport collapse_slopes(Field2D<double>& bedrock, Field2D<double>& sediment,
                                const DepressionFill& fill, const LandslideConfig& config,
                                std::span<const double> k_factor, LandslideSpace& space,
                                LakeGroups* lakes = nullptr, RiverMouths* mouths = nullptr,
                                HandOver* hand_over = nullptr);

}  // namespace lm
