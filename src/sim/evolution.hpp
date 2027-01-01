#pragma once

// Stepping a world through time: uplift, river erosion and deposition
// (sim/erosion.hpp), hillslope diffusion (sim/diffusion.hpp), landslides
// (sim/landslides.hpp), rivers and hillsides on separate cells (sim/channels.hpp), the floors
// of valleys (sim/floors.hpp), the filling of lakes (sim/lakes.hpp), deltas in the sea
// (sim/deltas.hpp) and marshes on low ground that sinks (sim/marshes.hpp).
//
// THE LEVEL OF A STEP is that of the curve of the sea (core/sea_level.hpp) at the step's
// end, sea_level_at(world.sea, time_s + dt_s) with the sum of step 5, and it counts for the
// whole step: for which cells are sea, the filled surface, the routing, the lakes, the
// rivers' base, the deltas and the marshes. So the water of a saved world, found at
// sea_level_at(world.sea, world.time_s), has the level that its last step was shaped by.
// Moving the sea moves no rock, so the ledger has no line for it. The second version is in
// tools/python/step_case.py.
//
// ONE STEP of length dt_s seconds, with the rules of IEEE double arithmetic
// (no fused multiply-add):
//   0. Everything that can be refused is checked before any height changes, so
//      a refused step leaves the world as it was: dt_s, the forcing, the sea
//      (check_sea), the rise (below), the grids, erosion.k and k_sediment finite
//      and >= 0, erosion.m in 0..2, erosion.n in 0.5..4, erosion.g and g_sediment in
//      0..max_deposition_g, erosion.channel_area_m2 finite and >= 0,
//      erosion.gravel_scale_m in 0..max_gravel_scale_m and, where the step would have a
//      cover (step 3), k_sediment above 0, both k_dt
//      (below) finite and, when erosion runs,
//      F (below, of the larger k_dt) finite and F * (the largest
//      |ground| after uplift) finite at the largest drainage area, with d = dx.
//      F grows with the area and with 1 / d, so without deposition nothing later
//      can overflow. For n != 1, the same with G in place of F: G finite and
//      G * (2 * the largest |ground after uplift|)^n finite, with d = dx.
//      Also the two delta slopes, the lakes' topset slope, the delta roughness, the delta
//      share, the three landslide slopes and the valley floors' rates and belt within their
//      limits (core/config.hpp), and rock layers that pass check_geology (sim/geology.hpp).
//      In a step with floors (step 1) also a world's floor fields that pass
//      check_floor_fields (sim/world.hpp).
//      Also hillslope.diffusivity_m2_per_yr finite and >= 0, and, when diffusion
//      runs (d_dt_m2 != 0, step 4), nothing that diffusion_substeps
//      (sim/diffusion.hpp) rejects, and four times the largest |ground after
//      uplift| finite. (Deposition can raise ground above these heights, which
//      is not allowed for: it matters only near the largest doubles.)
//      When erosion, diffusion or landslides run, sediment must also be finite
//      and >= 0 everywhere. Otherwise it may be anything.
//      One refusal comes later, from the erosion: with either g > 0, passes that
//      do not converge (PASSES, sim/erosion.hpp). It also leaves the world as it was:
//      the erosion comes before anything changes, or, in a step that carries THE LOAD,
//      all before it is done to a copy of the layers.
//   1. Base level is found from the ground (bedrock + sediment) at the start of
//      the step: the base_level cells of fill_depressions(world.elevation(),
//      boundary, level) (sim/depressions.hpp) at THE LEVEL OF A STEP, which are the
//      sea cells and the outlet cells. If erosion runs (either k_dt != 0), that ground
//      is also routed (sim/flow.hpp) and its drainage area and cell counts found
//      (sim/drainage.hpp, from the world's rain). With both k_dt 0 the drainage is
//      not found, and the ground is routed only if diffusion or landslides run
//      (step 4a). If erosion, diffusion or landslides run, the lake cells of
//      that ground are put in groups with their room (LAKES, sim/lakes.hpp).
//      If erosion runs and erosion.channel_area_m2 > 0, the RIVER CELLS
//      (sim/channels.hpp) are found from that drainage area; steps 3, 4 and 4s then
//      treat river and hillside cells as WHAT EACH STAGE DOES there says. If either
//      g > 0 too, the step carries THE LOAD (sim/channels.hpp): its order is 2, 4, 4s,
//      3, 4a, 4b, 4c, and 4t is not run. Step 3 is then as below, from the ground, the
//      sediment, the bedrock and the offsets of the step's start, with what 4 and 4s
//      handed over, and its changes go into the layers as 4 and 4s left them.
//      Such a step with [valley_floors] rates above 0 is one with VALLEY FLOORS
//      (sim/floors.hpp): the FLOOR CELLS are found here from the widths that the world
//      holds, and are river cells for all of the step.
//   2. rise = forcing.uplift_m_per_yr * (dt_s / seconds_per_year), in that
//      order, in metres. Each cell's bedrock moves by its RISE of that
//      (sim/uplift.hpp), below 0 where the ground sinks. Sediment does not change.
//      If rise is 0, no value is touched. On rock layers each cell's offset is
//      lowered by what its bedrock was raised by, or raised by what it sank by
//      (sim/geology.hpp).
//   3. k_dt = erosion.k * (dt_s / seconds_per_year) for bedrock, and the same
//      with erosion.k_sediment for sediment, in that order. If both are 0, there
//      is no erosion and no deposition. Otherwise ONE EROSION
//      (sim/erosion.hpp) acts on the ground, with the routing, area and counts
//      of step 1, the sediment at the start of the step (THE TWO MATERIALS,
//      THE COLUMN) and, on rock layers, the bedrock and offsets of the step's
//      start (sim/geology.hpp):
//      it starts from the ground at the start of the step, and its
//      h_up is that ground plus each cell's RISE
//      (h_up = ground + RISE, which with sediment can differ by rounding from
//      the layers' sum after step 2). Each cell whose new height differs from
//      h_up is then split into the layers, from h_up to it (TWO LAYERS).
//      With erosion.gravel_scale_m at min_gravel_scale_m or more, a step that carries THE
//      LOAD is A STEP WITH COVER (sim/erosion.hpp): its rivers cut rock under gravel, and
//      the erosion gives how much (rock_cut). In any other step the scale does nothing.
//      In a step with VALLEY FLOORS the covered cells have the area and the count of their
//      owner here, and once the layers have the erosion's changes THE NEW WIDTHS are found.
//      In any other step the widths stay as they are.
//   4. d_dt_m2 = hillslope.diffusivity_m2_per_yr * (dt_s / seconds_per_year), in
//      that order. If it is 0, there is no diffusion. Otherwise ONE DIFFUSION
//      (sim/diffusion.hpp) acts on the ground bedrock + sediment as step 3 (with THE
//      LOAD, step 2) left it, with the fill of step 1. Each cell whose height it
//      changed is then split into the layers.
//   4s. If [landslides] sediment_slope is not 0 (whatever dt_s is), LANDSLIDES
//      (sim/landslides.hpp) on the ground as the steps before left it, with the
//      fill of step 1 and the surface rock's factors of the step's start.
//   4t. If the step has river cells and no LOAD, PASSING DOWN (sim/channels.hpp):
//      what creep (step 4) and debris (step 4s) handed to them goes down the rivers to
//      the lakes and to base level.
//   4a. If erosion, diffusion or landslides ran, FILLING (sim/lakes.hpp): what
//      the lakes took from the rivers' flux (steps 3 and 4t), and what creep (step 4)
//      and debris (step 4s) gave them, goes into their sediment. What creep and
//      debris gave beyond the room of a lake leaves. With delta.lake_topset_slope at
//      min_delta_slope or more, a step that carries THE LOAD builds what a lake took of the
//      rivers' flux as fans at its inlets (FANS there) and fills only the rest level. In
//      any other step the lakes fill level whatever the slope: with river cells, what they
//      take comes in two walks, 3 and 4t, and what reached each cell is gone by 4a.
//   4b. If erosion, diffusion or landslides ran, DELTAS (sim/deltas.hpp): what
//      the rivers' flux (step 3), creep (step 4), debris (step 4s) and handed rock
//      (step 4t) brought to the sea's mouth cells is placed, up to the share that the
//      sea keeps, as fans in the sediment of the sea of step 1 and, while the sea rises,
//      of low land beside it (THE BACKFILL, sim/fan.hpp).
//   4c. If erosion, diffusion or landslides ran, MARSHES (sim/marshes.hpp): the share that
//      the sea does not keep in step 4b is the mud that raises the sediment of low ground
//      which sank in step 2, by at most what it sank. What it doesn't need leaves the map.
//   5. time_s += dt_s.
// Time is built up by addition, so a run in one piece and the same run saved
// and continued between two steps do the same additions.
//
// TWO LAYERS. Erosion, creep and landslides take sediment first, then bedrock,
// and whatever they put down is sediment, as is what lakes, deltas and marshes lay down.
// Only uplift raises bedrock, and only sinking (a RISE below 0) lowers it without taking
// anything from it. A cell whose ground erosion, creep or landslides moved from `before` to
// `after` does, with d = after - before:
//   if -d <= sediment: sediment = sediment + d
//   else:              sediment = 0.0; bedrock = std::min(bedrock, after)
// So without sediment, erosion leaves bedrock at its new height exactly, and
// sediment never becomes negative. The std::min acts only where rounding put
// `after` above a bedrock it should lower.
//   A river cell of A STEP WITH COVER that lost rock, rock_cut > 0, does instead
//   rock = std::min(bedrock - rock_cut, after);  sediment = after - rock;  bedrock = rock
// since its height alone does not say how much of the change was rock: it can end higher
// and still have cut some. Its sediment is what is left up to the new height, so no error
// in the cut makes or loses any rock, and it never becomes negative.
//
// Within a step, erosion, diffusion and landslides leave base-level cells alone, and uplift
// moves each cell by its RISE (sim/uplift.hpp): sea cells by their factor of the map,
// dry outlet cells only where that is below 0. Deltas raise sea cells, and
// while the sea rises low land too, and marshes only cells that are not base level.
// Base level is found again at the start of each step, so a cell
// that erosion brought down to sea level (only by rounding, or with a very large F, since the
// formula stays above its base) is sea from the next step on, and a sea cell that uplift
// raised above sea level becomes land. Land that sinks to sea level becomes sea in the same way,
// if water reaches it. Where the sea itself moves, ground that it leaves is land from that step on,
// and ground that it covers is sea, with the rock that lies there.
//
// A RUN of n steps: before each step, the commands due then are applied to the
// forcing (sim/commands.hpp), and the step follows. Nothing is applied after
// the last step.
//
// ROCK LEDGER, in m^3 of rock and sediment (there is no porosity: a volume of
// sediment is the volume of rock it came from), with dx2 = dx * dx:
//   storage  dx2 times the compensated sum of every bedrock and every sediment
//            value, each its own term, at the start and at the end. It adds
//            heights above and below 0, so it can be small or negative, and a
//            residual relative to it would mean little.
//   inputs   the uplift as intended: for each step, dx2 times the compensated
//            sum of every cell's RISE above 0 (SUMS IN BLOCKS, sim/cell_loops.hpp). It is not
//            worked out from the heights after the step, so a cell that did
//            not move by its rise shows up in the residual. Also what diffusion moved from fixed
//            cells into free ones (sim/diffusion.hpp).
//   outputs  the sinking as intended: the same sum of -RISE of the cells whose RISE is
//            below 0, so above 0 itself. Also what rivers deliver to base level
//            (with THE LOAD, what was handed to them too): for each step, the
//            flux that arrives there, summed down the stack from the final
//            heights (sim/erosion.hpp), so it does not depend on how well the
//            passes converged. Also what diffusion moved into fixed cells that are not
//            lakes' (sim/diffusion.hpp), and what it moved into lakes beyond
//            their room (debris too). Also what landslides' debris brought to
//            the sea and outlet cells, and what PASSING DOWN brought to base
//            level (sim/channels.hpp). MINUS what the deltas and the marshes keep of all
//            that (each step's two terms are negative): what is left is what the map's
//            edges took, what fans carried there or had no sea left for, the share that
//            the sea does not keep (sim/deltas.hpp) but for what marshes took of it
//            (sim/marshes.hpp), the excess of lakes, and the mouths whose V was not above
//            0. What lakes, deltas and marshes keep stays in the storage: it is not an
//            output.
// The ledger catches a cell whose height changed without being recorded. It
// cannot catch a wrong formula: the tests check that.
//
// ITS LIMIT. The residual is not 0 only through rounding, which is bounded by
// the sum of two parts. u = 2^-53, and hs(z) is half the spacing of doubles at
// |z|.
//   Cells, each term times dx2, over every step:
//   - Uplift: bedrock + rise is rounded, so hs of each result (rise of the
//     cell). The rise_m of the step bounds what every cell moves by, up or down.
//   - Erosion: ROUNDING (sim/erosion.hpp).
//   - TWO LAYERS after erosion, for a cell that was split: if sediment takes the
//     change, hs of the new sediment. If the bedrock is cut and the cell had
//     sediment, h_up differs from the layers' sum after uplift by at most
//     e = hs(h_up) + hs(|h_up| + rise) + hs(bedrock), and the term is 2 e (the
//     second e for the std::min). Without sediment both are exact. If the cell has
//     rock_cut > 0, the term is e, or 0 without sediment, plus hs of the new sediment:
//     only that last subtraction is rounded, since rock + (after - rock) is `after`
//     whatever rock came out as.
//   - Diffusion: ROUNDING (sim/diffusion.hpp). Its split, for a cell it changed:
//     hs(d), and then hs of the new sediment, or, if the bedrock is cut and the
//     cell had sediment, 2 hs(before).
//   - Landslides: ROUNDING (sim/landslides.hpp).
//   - River cells: ROUNDING (sim/channels.hpp).
//   - Lakes: ROUNDING (sim/lakes.hpp).
//   - Deltas: ROUNDING (sim/deltas.hpp).
//   - Marshes: ROUNDING (sim/marshes.hpp).
//   - If deltas or marshes kept anything, the outputs have terms of both signs, so also 4u
//     of the sizes of the step's six terms of rivers, diffusion, landslides, handed rock,
//     deltas and marshes.
//   Evaluating the ledger: a storage is off by at most 3u of itself (2u from
//   the compensated sum, whose further term, of order cells * u^2, is
//   negligible here, and u from the multiplication), and the inputs and the
//   outputs by at most 4u of themselves (2u from the multiplication or sum
//   behind each step's term and 2u from adding the terms up). The second part is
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
#include "sim/drainage.hpp"
#include "sim/erosion.hpp"
#include "sim/flow.hpp"
#include "sim/world.hpp"

namespace lm {

// What one step did to the rock.
struct StepReport {
    double uplift_m3 = 0.0;     // the step's ledger input from uplift, m^3
    double sinking_m3 = 0.0;    // the step's ledger output by sinking, m^3
    double delivered_m3 = 0.0;  // the step's ledger output from rivers, m^3
    double eroded_m3 = 0.0;     // what the cells that rivers lowered lost, m^3
    double deposited_m3 = 0.0;  // what the cells that rivers raised gained, m^3
    double lake_river_m3 = 0.0;  // what lakes kept of the rivers' flux and of handed
                                 // rock, in fans or level, m^3 (not an output)
    double lake_creep_m3 = 0.0;  // and of creep and debris, m^3 (not an output)
    double diffusion_in_m3 = 0.0;   // further input: from fixed cells, m^3
    double diffusion_out_m3 = 0.0;  // further output: into fixed cells, and creep
                                    // and debris beyond a lake's room, m^3
    // Landslides (sim/landslides.hpp), all 0 if they did not run.
    double slide_cut_m3 = 0.0;        // what slides took from cells, m^3
    double slide_deposited_m3 = 0.0;  // what free cells got of it, m^3
    double slide_lake_m3 = 0.0;       // what reached lakes, m^3 (not an output)
    double slide_out_m3 = 0.0;        // further output: into the sea and outlet cells
    std::int64_t slide_sweeps = 0;
    std::size_t slid_cells = 0;       // lowered by the cut, then in each sweep
    double slide_left_over_m = 0.0;   // see LandslideReport
    // Rivers and hillsides on separate cells (sim/channels.hpp), all 0 if
    // channel_area_m2 is 0 or erosion did not run. The first two add up to the next
    // two, up to rounding, but in a step that carries THE LOAD: one flux holds the
    // rivers' own rock and the handed, so the next two are 0 and what they would say is
    // in lake_river_m3 and delivered_m3.
    double handed_creep_m3 = 0.0;   // what creep handed to river cells, m^3
    double handed_debris_m3 = 0.0;  // and landslides
    double handed_lake_m3 = 0.0;    // what lakes took of it, m^3 (not an output)
    double handed_out_m3 = 0.0;     // further output: what reached base level
    std::size_t river_cells = 0;
    std::size_t hillside_cells = 0;
    std::size_t floor_cells = 0;    // of the river cells, those that a valley floor covers
    double delta_m3 = 0.0;         // what deltas kept, m^3 (taken off the outputs)
    double delta_export_m3 = 0.0;  // what fans put on outlet cells or had no sea left
                                   // for, m^3 (an output)
    double delta_bypass_m3 = 0.0;  // the share the sea does not keep, m^3 (an output but
                                   // for marsh_m3)
    double marsh_m3 = 0.0;         // what marshes kept, m^3 (taken off the outputs)
    std::size_t shut_in_fans = 0;  // fans with no sea left to spread to
    double rounding_m3 = 0.0;  // the step's part "Cells" of the ledger's limit, m^3
    std::int64_t substeps = 0;  // of diffusion; 0 if it did not run
    int passes = 0;             // of erosion; 0 if it did not run
    double lowest_flux_m = 0.0;  // see ErosionReport
    std::size_t eroded_cells = 0;
    std::size_t deposited_cells = 0;
    std::size_t full_lakes = 0;     // groups of lake cells that ended full: no open water
    std::size_t clamped_cells = 0;  // cells where a clamp changed the result
    std::size_t bisected_cells = 0;     // cells where SLOPE EXPONENT bisected (n != 1)
    std::size_t unconverged_cells = 0;  // cells where it did not converge (n != 1, or cover)
    std::size_t iterations = 0;  // Newton iterations over all cells and passes (the same)
};

// One step, with the world's forcing as it is: no commands. Appends the times
// of the stages "setup" (twice: what comes before the water of step 1, and what of
// step 0 comes after it), "fill", "routing", "order" and "drainage" (the last three
// only if erosion runs; "routing" and "order" also if only diffusion or landslides
// do), "erosion" (only if
// it runs), "uplift", "layers" (only if erosion runs), "diffusion" and
// "landslides" (each only if it runs), "handover" (only in a step with river cells:
// twice, or once if it carries THE LOAD, with the copy of the layers), "floors" (twice, only
// in a step with VALLEY FLOORS), "lakes" and
// "deltas" (with the marshes; both only if one of erosion, diffusion and landslides runs,
// "lakes" only with a lake) to timings.
// Throws std::invalid_argument, and leaves the world as it was, for what step 0
// lists: a dt_s that is not finite and positive, a forcing
// that fails check_forcing, a sea that fails check_sea, a rise that is not finite,
// layers on different grids, an erosion config that is out of range or would overflow, a
// diffusivity that is out of range, would need too many substeps or would
// overflow, a landslide slope out of range, sediment that is negative or not
// finite while erosion, diffusion or landslides run, and ground or edges that
// fill_depressions or route_flow reject. Throws
// std::runtime_error, and leaves the world as it was, if the erosion's passes
// fail.
//
// water, if not null, is used in place of computing step 1's, and must be
// ground_water of world.elevation() as it is now: only its edges, its grid and that it was
// found at THE LEVEL OF A STEP are checked, and water that fails that check is not used, nor
// is its drainage if its rain is not the world's; the step then computes its own. What is used has
// no time. water is only read, and only fill, drainage and the routing's receiver,
// stack and stack_cuts (so the rest of the routing may have been dropped); it
// must not change during the call.
StepReport advance(World& world, const BoundaryConfig& boundary, const Processes& processes,
                   double dt_s, std::vector<Timing>& timings,
                   const GroundWater* water = nullptr);

struct RunResult {
    std::int64_t steps = 0;
    Ledger rock;                 // m^3, see ROCK LEDGER
    double rock_limit_m3 = 0.0;  // see ITS LIMIT
    std::size_t eroded_cells = 0;     // cell-steps that rivers lowered, over all steps
    std::size_t deposited_cells = 0;  // and raised
    std::size_t full_lakes = 0;       // group-steps that ended full
    std::size_t clamped_cells = 0;    // cell-steps where a clamp changed the result
    std::size_t bisected_cells = 0;     // cell-steps that bisected (n != 1)
    std::size_t unconverged_cells = 0;  // and that did not converge (n != 1, or cover)
    std::size_t iterations = 0;         // Newton iterations over all of them (the same)
    std::int64_t passes = 0;            // of erosion, over all steps
    int most_passes = 0;                // in one step
    double lowest_flux_m = 0.0;         // the least of any step, see ErosionReport
    // Of StepReport, added up over the steps. delivered_m3 and sinking_m3 are part of the
    // ledger's outputs, uplift_m3 and diffusion_in_m3 of its inputs.
    CompensatedSum uplift_m3;
    CompensatedSum sinking_m3;
    CompensatedSum delivered_m3;
    CompensatedSum eroded_m3;
    CompensatedSum deposited_m3;
    CompensatedSum lake_river_m3;  // kept by lakes, not an output
    CompensatedSum lake_creep_m3;
    CompensatedSum diffusion_in_m3;
    CompensatedSum diffusion_out_m3;
    CompensatedSum delta_m3;  // kept by deltas, taken off the ledger's outputs
    CompensatedSum delta_export_m3;
    CompensatedSum delta_bypass_m3;
    CompensatedSum marsh_m3;  // kept by marshes, taken off the ledger's outputs
    std::size_t shut_in_fans = 0;         // over all steps
    CompensatedSum slide_cut_m3;
    CompensatedSum slide_deposited_m3;
    CompensatedSum slide_lake_m3;
    CompensatedSum slide_out_m3;          // part of the ledger's outputs
    CompensatedSum handed_creep_m3;
    CompensatedSum handed_debris_m3;
    CompensatedSum handed_lake_m3;
    CompensatedSum handed_out_m3;         // part of the ledger's outputs
    std::size_t river_cells = 0;          // cell-steps
    std::size_t hillside_cells = 0;       // cell-steps
    std::size_t floor_cells = 0;          // cell-steps, of the river cells, a floor's
    std::int64_t slide_sweeps = 0;        // over all steps
    std::int64_t most_slide_sweeps = 0;   // in one step
    std::size_t slid_cells = 0;           // cells lowered by cuts and by sweeps
    double slide_left_over_m = 0.0;       // the largest of any step
    std::int64_t substeps = 0;  // of diffusion in the last step; the same in every step
    // The time of each stage, added up over the steps: "setup", "fill", "routing",
    // "order", "drainage", "uplift", "erosion", "layers", "diffusion", "landslides", "handover",
    // "floors", "lakes", "deltas".
    // Stages that did not run are 0.
    std::vector<Timing> timings;

    bool rock_balances() const;  // |rock.residual()| <= rock_limit_m3
};

// A run of `steps` steps of length dt_s (see A RUN). Commands that are used are
// removed from the queue. Throws std::invalid_argument for steps < 0, and
// whatever advance throws. When advance refuses a step, the world keeps the
// ground and time of the steps already made, and no RunResult or ledger is
// returned for them. The commands applied before the refused step are gone from
// the queue and stay applied to world.forcing; a caller that goes on with the
// world restores the forcing itself. water is handed to the first step (see
// advance).
RunResult run(World& world, CommandQueue& commands, const BoundaryConfig& boundary,
              const Processes& processes, double dt_s, std::int64_t steps,
              const GroundWater* water = nullptr);

// The number of steps of dt_yr years that make up `years`. years / dt_yr must
// be a whole number to within 1e-9 of itself, and within 0.001 of a step,
// since a shorter or longer last step would move every later step off the
// grid. Otherwise, and for years that
// are negative or not finite, a dt_yr that is not finite and positive, or more
// than 2^53 steps, throws std::invalid_argument; for a part step, what() names
// the whole numbers of steps on both sides.
std::int64_t whole_steps(double years, double dt_yr);

}  // namespace lm
