#pragma once

// Stepping a world through time (M3): uplift and stream power erosion.
//
// ONE STEP of length dt_s seconds, with the rules of IEEE double arithmetic
// (no fused multiply-add):
//   0. Everything that can be refused is checked before any height changes, so
//      a refused step leaves the world as it was: dt_s, the forcing, the rise
//      (below), the grids, erosion.k finite and >= 0, erosion.m in 0..2, k_dt (below) finite and, when erosion runs, F (below) finite and
//      F * (the largest |height| after uplift) finite at the largest drainage
//      area, with d = dx. F grows with the area and with 1 / d, and every
//      height lies within that largest one, so nothing later can overflow.
//      When erosion runs (k_dt != 0), sediment must also be 0 everywhere until
//      M4, since erosion lowers bedrock only. With k_dt == 0 it may be anything.
//   1. Base level is found from the ground at the start of the step: the
//      base_level cells of fill_depressions(world.elevation(), boundary)
//      (sim/depressions.hpp), which are the sea cells and the outlet cells.
//      If erosion runs (k_dt != 0), the ground at the start of the step is also
//      routed (sim/flow.hpp) and its drainage area found (sim/drainage.hpp, from
//      the world's rain). With k_dt == 0 neither is done, so a step then costs
//      and refuses what a step of S22 did.
//   2. rise = forcing.uplift_m_per_yr * (dt_s / seconds_per_year), in that
//      order, in metres. On every cell that is not base level,
//      bedrock += rise. Base-level cells keep their height. Sediment does not
//      change. If rise is 0, no value is touched.
//   3. k_dt = erosion.k * (dt_s / seconds_per_year), in that order. If k_dt is
//      0, there is no erosion. Otherwise erode_stream_power (below) acts on
//      the uplifted bedrock with the routing and area of step 1.
//   4. time_s += dt_s.
// Time is built up by addition, so a run in one piece and the same run saved
// and continued between two steps do the same additions.
//
// Within a step, neither uplift nor erosion touches a base-level cell. Base
// level is found again at the start of each step, so a cell that erosion
// brought down to sea level (only by rounding, or with a very large F, since the
// formula stays above its base) is sea from the next step on.
//
// STREAM POWER, E = k * A^m * S (n = 1), solved implicitly (Braun & Willett
// 2013) along the routing stack, so a cell sees its receiver's new height.
// erode_stream_power walks routing.stack forwards (receivers first). For each
// cell c:
//   - A base-level cell and a lake cell (lake_depth > 0) do not erode. A lake
//     cell is its own water surface, which is local base level, and only rises
//     with uplift.
//   - r = receiver[c]. The base of the cell is b = fill.filled[r] if r is a
//     base-level cell or a lake cell: the water surface at the start of the
//     step, or, for a dry outlet cell, its ground. Otherwise b = bedrock[r],
//     which has its new height already. Slopes are taken from heights and water
//     levels, never from the routing surface, whose slopes on flats are made by
//     epsilon.
//   - z_up = bedrock[c], the height after uplift. If z_up <= b, there is no
//     erosion. This happens on a plateau, on a lake shore at the lake's level,
//     and where receivers were chosen on the routing surface.
//   - d = dx if r is in the same row or column, and std::sqrt(2.0) * dx if not
//     (the expression of flow.hpp).
//   - F = (k_dt * std::pow(area_m2[c], m)) / d
//   - z = (z_up + F * b) / (1.0 + F)
//     then z = std::max(z, b), then z = std::min(z, z_up), in that order. The
//     two clamps can change a result only by rounding: they make sure that a
//     cell is never raised and never lowered below its base. Cells for which a
//     clamp changed z are counted.
//   - bedrock[c] = z. The erosion of the cell is the double z_up - z.
// K is in m^(1 - 2m) per year (m = 0.5: 1/yr), A in m^2, S has no unit. With
// k_dt == 0, F is 0 and z is z_up exactly, but the step does not call it.
//
// A lake's level follows the erosion of its spill one step late, since each
// step uses the water of the start of the step. A river mouth can therefore be
// left above the lowered lake, or below a lake level raised by uplift, for a
// step. Neither makes a cell rise through erosion.
//
// A RUN of n steps: before each step, the commands due then are applied to the
// forcing (sim/commands.hpp), and the step follows. Nothing is applied after
// the last step.
//
// ROCK LEDGER, in m^3 of bedrock, with dx2 = dx * dx:
//   storage  dx2 times the compensated sum of bedrock, at the start and at the
//            end. It adds heights above and below 0, so it can be small or
//            negative, and a residual relative to it would mean little.
//   inputs   the uplift as intended: for each step, (cells * rise) * dx2, where
//            cells counts those that are not base level. It is not worked out
//            from the heights after the step, so a cell that did not rise by
//            rise shows up in the residual.
//   outputs  the erosion: for each step, dx2 times the compensated sum of
//            z_up - z over the cells that eroded. Eroded rock leaves the
//            system; there is no sediment until M4.
// The ledger catches a cell whose height changed without being recorded. It
// cannot catch a wrong formula: the tests check that.
//
// ITS LIMIT. The residual is not 0 only through rounding, which is bounded by
// the sum of two parts. u = 2^-53.
//   Cells: bedrock + rise is rounded to the nearest double, so each result z is
//   off by at most half the spacing of doubles at |z|. The first part is dx2
//   times that half spacing, added over every uplifted cell of every step. An
//   eroded cell's erosion z_up - z is rounded too, so it adds dx2 times half
//   the spacing at its size (it is exact whenever z_up and z are within a factor
//   of two of each other, but this does not rely on that). The heights stored
//   after erosion are what both the storage and the outputs use, so their own
//   rounding does not enter.
//   Evaluating the ledger: a storage is off by at most 3u of itself (2u from
//   the compensated sum, whose further term, of order cells * u^2, is
//   negligible here, and u from the multiplication), and the inputs and the
//   outputs by at most 4u of themselves (2u from each step's multiplication or
//   sum and 2u from adding the steps up). The second part is
//   4u * (|storage_start| + |inputs| + |outputs| + |storage_end|).
// dx2 is itself rounded, but it multiplies every term alike.

#include <cstddef>
#include <cstdint>
#include <vector>

#include "core/config.hpp"
#include "core/ledger.hpp"
#include "core/timer.hpp"
#include "sim/commands.hpp"
#include "sim/depressions.hpp"
#include "sim/flow.hpp"
#include "sim/world.hpp"

namespace lm {

// What one step did to the rock.
struct StepReport {
    double uplift_m3 = 0.0;    // the step's ledger input, m^3
    double erosion_m3 = 0.0;   // the step's ledger output, m^3
    double rounding_m3 = 0.0;  // the step's part "Cells" of the ledger's limit, m^3
    std::size_t eroded_cells = 0;
    std::size_t clamped_cells = 0;  // eroded cells where a clamp changed the result
};

// What erode_stream_power did.
struct ErosionReport {
    double volume_m3 = 0.0;    // dx2 times the compensated sum of z_up - z
    double rounding_m3 = 0.0;  // its part "Cells" of the ledger's limit, m^3
    std::size_t eroded_cells = 0;
    std::size_t clamped_cells = 0;
};

// The erosion of STREAM POWER, in place on bedrock, which must already hold
// the heights after uplift. fill and routing are those of the ground at the
// start of the step, and area_m2 is on their grid: a drainage area in m^2 for
// each cell, from accumulate_drainage or, in a test, made up. k_dt is
// k * (dt in years) and m the exponent. Throws std::invalid_argument, before
// any height changes, for grids that differ, a k_dt that is not finite or is
// negative, or an m outside 0..2. Overflow of F is not checked here: advance
// does it, with the numbers of this step.
ErosionReport erode_stream_power(Field2D<double>& bedrock, const DepressionFill& fill,
                                 const FlowRouting& routing, const Field2D<double>& area_m2,
                                 double k_dt, double m);

// One step, with the world's forcing as it is: no commands. Appends the times
// of the stages "fill", "routing" and "drainage" (the last two only if erosion
// runs), "uplift" and "erosion" (only if erosion runs) to timings. Throws
// std::invalid_argument, and leaves the world as it was, for what step 0 lists:
// a dt_s that is not finite and positive, a forcing that fails check_forcing, a
// rise that is not finite, layers on different grids, an erosion config that is
// out of range or would overflow, sediment that is not 0 while erosion runs, and
// ground or edges that fill_depressions or route_flow reject.
StepReport advance(World& world, const BoundaryConfig& boundary, const ErosionConfig& erosion,
                   double dt_s, std::vector<Timing>& timings);

struct RunResult {
    std::int64_t steps = 0;
    Ledger rock;                 // m^3, see ROCK LEDGER
    double rock_limit_m3 = 0.0;  // see ITS LIMIT
    std::size_t eroded_cells = 0;   // cell-steps that eroded, over all steps
    std::size_t clamped_cells = 0;  // of those, where a clamp changed the result
    // The time of each stage, added up over the steps: "fill", "routing",
    // "drainage", "uplift", "erosion". Stages that did not run are 0.
    std::vector<Timing> timings;

    bool rock_balances() const;  // |rock.residual()| <= rock_limit_m3
};

// A run of `steps` steps of length dt_s (see A RUN). Commands that are used are
// removed from the queue. Throws std::invalid_argument for steps < 0, and for
// whatever advance rejects.
RunResult run(World& world, CommandQueue& commands, const BoundaryConfig& boundary,
              const ErosionConfig& erosion, double dt_s, std::int64_t steps);

// The number of steps of dt_yr years that make up `years`. years / dt_yr must
// be a whole number to within 1e-9 of itself, and within 0.001 of a step,
// since a shorter or longer last step would move every later step off the
// grid. Otherwise, and for years that
// are negative or not finite, a dt_yr that is not finite and positive, or more
// than 2^53 steps, throws std::invalid_argument; for a part step, what() names
// the whole numbers of steps on both sides.
std::int64_t whole_steps(double years, double dt_yr);

}  // namespace lm
