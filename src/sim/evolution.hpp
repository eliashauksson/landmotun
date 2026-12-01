#pragma once

// Stepping a world through time (M3). So far a step only uplifts the ground.
//
// ONE STEP of length dt_s seconds, with the rules of IEEE double arithmetic:
//   1. Base level is found from the ground at the start of the step: the
//      base_level cells of fill_depressions(world.elevation(), boundary)
//      (sim/depressions.hpp), which are the sea cells and the outlet cells.
//   2. rise = forcing.uplift_m_per_yr * (dt_s / seconds_per_year), in that
//      order, in metres. On every cell that is not base level,
//      bedrock += rise. Base-level cells keep their height. Sediment does not
//      change. If rise is 0, no value is touched.
//   3. time_s += dt_s.
// Time is built up by addition, so a run in one piece and the same run saved
// and continued between two steps do the same additions.
//
// Uplift alone never changes which cells are base level, since it raises only
// cells that are not and rise >= 0.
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
//   outputs  nothing yet; erosion goes here from S23.
//
// ITS LIMIT. The residual is not 0 only through rounding, which is bounded by
// the sum of two parts. u = 2^-53.
//   Cells: bedrock + rise is rounded to the nearest double, so each result z is
//   off by at most half the spacing of doubles at |z|. The first part is dx2
//   times that half spacing, added over every uplifted cell of every step.
//   Evaluating the ledger: a storage is off by at most 3u of itself (2u from
//   the compensated sum, whose further term, of order cells * u^2, is
//   negligible here, and u from the multiplication), and the inputs by at most
//   4u of themselves (2u from each step's two multiplications and 2u from
//   adding the steps up). The second part is
//   4u * (|storage_start| + |inputs| + |storage_end|).
// dx2 is itself rounded, but it multiplies every term alike. A step that
// removes rock (S23) adds rounding that this limit does not cover yet.

#include <cstdint>
#include <vector>

#include "core/config.hpp"
#include "core/ledger.hpp"
#include "core/timer.hpp"
#include "sim/commands.hpp"
#include "sim/world.hpp"

namespace lm {

// What one step did to the rock, m^3.
struct StepReport {
    double uplift_m3 = 0.0;    // the step's ledger input
    double rounding_m3 = 0.0;  // the step's part "Cells" of the ledger's limit
};

// One step, with the world's forcing as it is: no commands. Appends the times
// of the stages "fill" and "uplift" to timings. Throws std::invalid_argument,
// and leaves the world as it was, for a dt_s that is not finite and positive, a
// forcing that fails check_forcing, a rise that is not finite, layers on
// different grids, or ground or edges that fill_depressions rejects.
StepReport advance(World& world, const BoundaryConfig& boundary, double dt_s,
                   std::vector<Timing>& timings);

struct RunResult {
    std::int64_t steps = 0;
    Ledger rock;                 // m^3, see ROCK LEDGER
    double rock_limit_m3 = 0.0;  // see ITS LIMIT
    // The time of each stage, added up over the steps: "fill", then "uplift".
    std::vector<Timing> timings;

    bool rock_balances() const;  // |rock.residual()| <= rock_limit_m3
};

// A run of `steps` steps of length dt_s (see A RUN). Commands that are used are
// removed from the queue. Throws std::invalid_argument for steps < 0, and for
// whatever advance rejects.
RunResult run(World& world, CommandQueue& commands, const BoundaryConfig& boundary, double dt_s,
              std::int64_t steps);

// The number of steps of dt_yr years that make up `years`. years / dt_yr must
// be a whole number to within 1e-9 of itself, and within 0.001 of a step,
// since a shorter or longer last step would move every later step off the
// grid. Otherwise, and for years that
// are negative or not finite, a dt_yr that is not finite and positive, or more
// than 2^53 steps, throws std::invalid_argument; for a part step, what() names
// the whole numbers of steps on both sides.
std::int64_t whole_steps(double years, double dt_yr);

}  // namespace lm
