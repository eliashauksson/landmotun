#pragma once

// River erosion and deposition (M3, M4): the stream power law with the
// deposition term of Yuan et al. (2019, JGR Earth Surface 124, 1346,
// doi 10.1029/2018JF004867), solved implicitly along the routing stack (Braun &
// Willett 2013). All with the rules of IEEE double arithmetic (no fused
// multiply-add).
//
// THE MODEL (their Eq. 11, with rain not entering until M6):
//   dh/dt = U - k * A^m * S^n + (g / N) * Q
// where Q, in metres of height over one cell, is the sum of U - dh/dt over the
// catchment of the cell and N the number of cells in that catchment
// (Drainage::upstream_cells, the cell itself included). g has no unit.
// BEDROCK AND SEDIMENT each have their own k and g (S33): k and g are
// bedrock's, k_sediment and g_sediment sediment's. THE TWO MATERIALS says which
// g a cell takes, THE COLUMN which k lies at which depth.
//
// A DEPARTURE FROM THE PAPER (decided 2026-12-05): Q here includes the cell's
// own U - dh/dt, as the integral of Eq. 11 does. The paper's grid form (Eqs. 13
// and 15, Appendix A) adds up only the cells strictly upstream, and divides by
// the same N. Including the own cell makes a steady slope (1 + g)^(1/n) times
// the one without deposition in every cell, whatever N (their Eq. 24), where
// the paper's form gives (1 + g * (N - 1) / N)^(1/n), which depends on the cell
// size. It also keeps the flux from becoming negative for any g.
//   So too in a step with river cells, where hillside cells count in N: what they hand
// to the rivers is part of Q (THE LOAD, sim/channels.hpp).
//
// A STEP WITH COVER (S55) is one that carries THE LOAD with law.gravel_scale_m at
// min_gravel_scale_m or more. Its rivers keep a thin cover of gravel and cut the rock
// under it: THE GRAVEL COVER (sim/gravel.hpp) takes the place of THE COLUMN, THE SPLIT
// and THE HELD COEFFICIENT, and also gives how much rock each river cell lost. All else
// here holds for it as for any other step.
//
// ONE EROSION, in metres. h_up is the ground after uplift, h the new ground. area_m2[c] and
// N[c] are the drainage area and cell count of cell c, but on a cell that a valley floor covers
// those of the river that owns it (FLOOR CELLS, sim/floors.hpp).
//   E    = h_up - h, the net erosion of a cell; negative where it was raised.
//   q_in = what arrives from the cell's donors; the cell passes on q_in + E.
//   handed = what creep and landslides gave a river cell in this step, >= 0, in a step
//          that carries THE LOAD (sim/channels.hpp); 0 in every other cell and step.
//          The cell passes on q_in + (E + handed). (Adding a handed of 0 changes no
//          bit of the flux, which is never -0.0.)
//
// FLUX, from any heights h: q_in = 0 everywhere; then the routing stack is
// walked backwards (donors before their receivers), and each cell c that is not
// its own receiver r does
//   out = q_in[c] + ((h_up[c] - h[c]) + handed[c]);  q_in[r] = q_in[r] + out.
// The roots of the stack are the base-level cells. What arrives at them leaves
// the land: at an outlet cell the map, at a mouth in the sea it goes into a fan
// (sim/deltas.hpp). PASSING DOWN (sim/channels.hpp) is the same walk of what creep
// and landslides hand to river cells; both use sim/flux_walk.hpp. FLUX and ONE PASS visit
// only the cells where something happens and share even one large river tree between
// threads (sim/river_stack.hpp); the terms of ROUNDING are then added in the order of one
// walk backwards. What the cells themselves add to the report is summed in blocks
// (sim/cell_loops.hpp).
// LAKES KEEP WHAT REACHES THEM (S30, written out in sim/lakes.hpp). What the lake
// cells of a group pass on, where their receiver is not a lake cell, is not added
// to q_in of that receiver (the exit x) but to a sum of the group, and when x is
// reached, after all its donors,
//   taken = min(max(pending, 0.0), capacity);  q_in[x] = q_in[x] + (pending - taken)
// (also where x is a root, before what arrives there is read). The lake keeps
// `taken`, which is filled into it after diffusion. With deposition, cells below
// the exit see the flux without it.
//
// ONE PASS walks the routing stack forwards (receivers first), with q_in from
// the heights the pass starts from, so a cell sees its receiver's new height
// and its donors' old ones (Gauss-Seidel, their Eqs. 19 to 21). For each cell c:
//   - A base-level cell and a lake cell (lake_depth > 0) neither erode nor take
//     sediment: h = h_up. A lake cell passes the flux on, to its group's sum
//     where it is the last lake cell on the way (LAKES KEEP WHAT REACHES THEM).
//     (A lake cell is its own water surface, which is local base level, and
//     rises with uplift and with what the lake keeps.)
//   - In a step with river cells (sim/channels.hpp), a hillside cell neither erodes
//     nor takes sediment either: h = h_up. No river cell has one as its receiver, and
//     nothing arrives at one but what a small lake under a valley floor spills (RIVER
//     CELLS there), which it passes on.
//   - r = receiver[c]. The base of the cell is b = fill.filled[r] if r is a
//     base-level cell or a lake cell: the water surface at the start of the
//     step, or, for a dry outlet cell, its ground. Otherwise b = h[r], which has
//     its new height already. Slopes are taken from heights and water levels,
//     never from the routing surface, whose slopes on flats are made by epsilon.
//   - g below is the cell's own, by THE TWO MATERIALS.
//   - a = g / double(N[c]), and h_dep = h_up[c] + (a * (q_in[c] + handed[c])) /
//     (1.0 + a): the height the cell would have with deposition but no erosion.
//   - If h_dep <= b, there is no erosion: h = h_dep. This happens on a plateau,
//     on a lake shore at the lake's level, and where receivers were chosen on
//     the routing surface.
//   - d = dx if r is in the same row or column, and std::sqrt(2.0) * dx if not
//     (the expression of flow.hpp).
//   - In A STEP WITH COVER, h is now b plus the height that THE GRAVEL COVER gives, with
//     the clamps below, and the cell's rock_cut its cut (0 where h_dep <= b). The rest is
//     for any other step.
//   - The coefficient of a k_dt is
//       (k_dt * std::pow(area_m2[c], m)) / d              for n = 1 (exactly),
//       (k_dt * std::pow(area_m2[c], m)) / std::pow(d, n) else,
//     F and G below respectively, without deposition.
//   - THE SPLIT below gives k_dt, top_s and time. With both g = 0:
//       top = top_s (h_up[c] = h_dep if it crossed nothing)
//       f   = time * (the coefficient of k_dt)
//     With deposition (law.g > 0 or law.g_sediment > 0):
//       top = h_dep, f = THE HELD COEFFICIENT
//     and f = f / (1.0 + a).
//   - n = 1: z = (top + f * b) / (1.0 + f).
//   - Any other n: SLOPE EXPONENT below gives x from G = f and x_up = top - b,
//     and z = b + x.
//   Then z = std::max(z, b), then z = std::min(z, h_dep), in that order. The two
//   clamps can change a result only by rounding. Cells for which a clamp changed
//   z are counted. h = z.
// With g = 0, a is 0, so h_dep is h_up and F and G are undivided, bit for bit:
// the erosion of M3.
//
// THE TWO MATERIALS (S33). Each cell takes one g for the whole step, from s, its
// sediment at the start of the step:
//   cover = std::min(1.0, s / full_cover_m)
//   g     = bedrock's g + cover * (sediment's g - bedrock's g)
// It stays as it is through the passes. A cover of full_cover_m (1 m) or more has
// sediment's g (to rounding). k does not blend: it is that of the material being
// cut (THE COLUMN).
//
// THE COLUMN (the time-step step, after S36). Under cell c, from the top down, at
// heights of the erosion's frame (after uplift):
//   - If s > 0, sediment, with sediment's k_dt, down to z_c = h_up[c] - s. What
//     the step deposits is not part of the column.
//   - Below z_c = h_up[c] - s (h_up[c] itself on bare rock), bedrock. Uniform
//     rock: bedrock's k_dt all the way down. Rock layers (sim/geology.hpp): with
//       zr = bedrock[c] + offset_m[c]   (both at the start of the step)
//       L  = rock_layer(zr);  depth = zr - double(L) * layer_thickness_m
//     the rock down to z_c - depth is layer L, and layer L - j (j >= 1) ends at
//     z_c - (depth + double(j) * layer_thickness_m). A layer's k_dt is
//     bedrock's k_dt * layer_k_factor. Factors are at most 1, so no cell erodes
//     faster than the larger of the two k_dt.
//
// THE SPLIT. The implicit step is cut in time where the material changes, so that
// a long step does not carry one material's k into the next. It is that of the
// cell WITHOUT deposition, from h_up[c] to b. It starts with top_s = h_up[c],
// time = 1.0 and k_dt the top material's, and takes the boundaries of THE COLUMN
// from the top down, each at a height z_B with the k_dt below it:
//   - stop unless z_B > b
//   - if the k_dt below equals the current one, it is no boundary: go on
//   - if z_B < top_s:
//       need = (top_s - z_B) / (F * (z_B - b))            for n = 1
//       need = (top_s - z_B) / (F * std::pow(z_B - b, n)) else, F being G
//     with F or G the coefficient of the current k_dt: the part of the step an
//     implicit step from top_s takes to end at z_B. Stop unless need < time.
//     Else time = time - need and top_s = z_B: the split has crossed.
//   - k_dt = the k_dt below
// At most 1 + max_layer_bins boundaries are looked at; the current k_dt then
// holds to the end.
//
// THE HELD COEFFICIENT, with deposition, but not in A STEP WITH COVER, whose passes settle
// without one (sim/gravel.hpp). A cell's f is found once, the first time
// a pass solves it (h_dep > b), with that pass's b, and every later pass keeps it.
// With f_s = time * (the coefficient of k_dt) it is f_s if the split crossed
// nothing, else THE EQUIVALENT COEFFICIENT, which ends in one implicit step from
// h_up[c] where the split does:
//   x = (top_s - b) / (1.0 + f_s) for n = 1, else SLOPE EXPONENT's root for
//       G = f_s and x_up = top_s - b
//   F = ((h_up[c] - b) - x) / x for n = 1, else G = ((h_up[c] - b) - x) / pow(x, n)
// The passes need the new height to move less than h_dep and b do, which one
// fixed coefficient gives and a split made anew in every pass does not: where
// the material below was softer it moved up to many times as far, and the passes
// were refused. The price: with deposition a step cuts into the next material as
// if nothing were deposited meanwhile, down to where the first solve's b puts it.
//
// The result is continuous in h_dep and, without deposition, in b. With one k in
// the whole column nothing is split, which is the solve of one material bit for
// bit. A split step is two or more implicit steps, so it cuts further than one of
// the same total, and where F is large a cell under a harder cover can end
// slightly below a bare one. Until S36 a cell kept the k it started the step
// with, and results depended strongly on the step
// (docs/studies/s36-sediment-real-land.md).
//
// K is in m^(1 - 2m) per year (m = 0.5: 1/yr), A in m^2, S has no unit, so n
// does not change K's unit.
//
// PASSES. Before the first pass, h is the ground at the start of the step, as
// the paper starts, except that base-level, lake and hillside cells are at h_up. With
// both g = 0 there is exactly one pass. Otherwise the tolerance is set after the
// first pass:
//   H     = the largest |h_up| over all cells
//   ref   = the larger of rise_m (the most any cell moves in the step by uplift, up or
//           down) and the first pass's largest change
//   tol   = max(deposition_tolerance * ref,
//               deposition_floor_spacings * (std::nextafter(H, infinity) - H))
// deposition_tolerance is 1e-5 (speed step 3b; 1e-4 before, without THE SWING). With 1e-3,
// S29's first value, the errors left by the bound below added up over long runs. Their
// Eq. 21 takes ref = rise_m. The first pass's change bounds it below
// (decided 2026-12-05), so that a little uplift never asks for more than none
// does: with rise_m alone, tiny rises were refused where U = 0 converged. The
// second term of tol keeps a step from waiting for changes below the rounding of
// the heights. The passes
// stop after one whose largest |change of h| over all cells is <= tol. If
// max_deposition_passes do not reach that, or a change is not finite, the
// erosion fails. The paper proves convergence for g <= 1 and n = 1, for its own
// grid form, and only shows it beyond; the proof does not carry over to the form
// used here as it stands, so convergence rests on the cases tried, two materials
// and rock layers among them. A STEP WITH COVER has the same passes and tolerance; there
// they are only sure to settle while k is at most k_sediment.
//
// THE SWING (speed step 3b). From pass to pass the flux that arrives at a cell often swings
// around the value where it settles: more of it raises the cells, which then pass on less.
// So a pass does not take the FLUX as it is. For each cell that a pass solves, let p(i) be
// the q_in that pass i used, and q(i) the FLUX of the heights pass i left:
//   p(1)   = the FLUX of the heights before the first pass;  p(2) = q(1)
//   d(i)   = q(i) - p(i)
//   p(i+1) = q(i) for i >= 2, unless d(i) and d(i-1) have opposite signs; then, with
//     s = std::min(-(d(i) / d(i-1)), swing_limit),
//     p(i+1) = q(i) - d(i) * (s / (1.0 + s))
// If every change were -s times the one before, this would be the value they end at
// (Aitken's formula). It always lies between p(i) and q(i), so it asks for no flux that the
// passes did not find, and where nothing swings nothing is changed. Changes of one sign are
// left alone: there the formula reaches beyond what was found. Only the solve of a cell's
// height takes p. What lakes keep, what every cell passes on and the sum at the end are
// worked out from the FLUX itself, so the ledger does not know of THE SWING.
//
// NEGATIVE FLUX. With the passes converged exactly, every cell passes on at
// least 0 (handed is not below 0). Stopped at tol, a cell can pass on a little less: at most
// as much as the load its last solve took, p of THE SWING, was above the final FLUX. No bound
// on that is proven. A cell that receives a negative flux has h_dep below h_up, by less than
// g / N times that flux, and where h_up is at or just above b it can end that much below b.
//
// SLOPE EXPONENT. With x = z - b and x_up = h_dep - b > 0, the implicit step is
//   x + G * x^n = x_up.
// The left side grows with x, is 0 at x = 0 and G * x_up^n above x_up at
// x = x_up, so there is exactly one root, in (0, x_up]. It is found by Newton's
// method kept inside a bracket (newton_tolerance and newton_max_iterations are
// below):
//   lo = 0, hi = x_up, x = x_up
//   for iteration = 1 ... newton_max_iterations:
//     f = (x + G * pow(x, n)) - x_up
//     if f == 0: the root is x; stop
//     if f > 0: hi = x, else lo = x
//     slope = 1.0 + (G * n) * pow(x, n - 1.0)
//     next = x - f / slope
//     done = slope is finite and |next - x| <= newton_tolerance * next
//     if not done and (slope is not finite or not (lo < next < hi)):
//       next = 0.5 * (lo + hi), and the cell is counted as bisected
//     x = next
//     if done: stop
//   The stopping test comes before the bracket test, so that a step smaller than
//   the rounding of x (where next == x, which is not inside the open bracket) ends
//   the loop, instead of throwing x back to the middle of a wide bracket. A cell
//   therefore always ends on a small Newton step or on f == 0, never on a bisection.
//   If the loop ends without a stop, the cell is counted as not converged and
//   keeps the last x. Newton from x_up never leaves the bracket for n > 1 (the
//   left side is convex there), and for n < 1 it can, in the first step, since
//   the slope is unbounded at 0; the bracket then bisects. After a stopping step
//   of at most newton_tolerance * x, the root's error is far smaller still (Newton
//   is quadratic), so it does not show above the rounding of the heights.
//
// A lake's level follows the erosion of its spill one step late, since each
// step uses the water of the start of the step. A river mouth can therefore be
// left above the lowered lake, or below a lake level raised by uplift, for a
// step. In the same way a river at a dry outlet cell that sinks follows it one step
// late, since b is that cell's ground at the start of the step. None of these makes a
// cell rise through erosion.
//
// ROUNDING, for the rock ledger (sim/evolution.hpp). The flux of the final
// heights gives what leaves. Over all cells it differs from the sum of the true
// h_up - h by at most half the spacing of doubles at each rounded E = h_up - h
// that is not 0, at each E + handed where handed is not 0, and at each of the two sums
// of FLUX (out and the new q_in[r]), where for a lake's last cell the two sums are the
// new pending and out, and each exit adds two more: pending - taken, and the new q_in[x].
// Where what is passed on is 0 there is no rounding, so neither sum counts (S64).

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "core/field2d.hpp"
#include "sim/depressions.hpp"
#include "sim/flow.hpp"
#include "sim/geology.hpp"
#include "sim/lakes.hpp"

namespace lm {

// The stopping rule and the cap of SLOPE EXPONENT.
inline constexpr double newton_tolerance = 1e-12;
inline constexpr int newton_max_iterations = 200;

// The stopping rule and the cap of PASSES.
inline constexpr double deposition_tolerance = 1e-5;
inline constexpr double deposition_floor_spacings = 16.0;
inline constexpr int max_deposition_passes = 100;

// The most of a change that THE SWING takes the next one to undo.
inline constexpr double swing_limit = 0.9;

// The cover of THE TWO MATERIALS from which a cell has sediment's g, m.
inline constexpr double full_cover_m = 1.0;

// How many layers below the surface one THE SPLIT looks into.
inline constexpr int max_layer_bins = 1000;

// The numbers of ONE EROSION.
struct ErosionLaw {
    double k_dt = 0.0;    // bedrock's k * (dt in years), >= 0
    double m = 0.0;       // area exponent, 0..2
    double n = 1.0;       // slope exponent, 0.5..4
    double g = 0.0;       // bedrock's deposition coefficient, 0..max_deposition_g
    double rise_m = 0.0;  // the most uplift moves any cell, for the tolerance of PASSES
    // Sediment's k * (dt in years) and g, as above. -1 is refused, so that a law
    // built without them fails.
    double k_dt_sediment = -1.0;
    double g_sediment = -1.0;
    // The rock layers of THE COLUMN and the bedrock under each cell at the start
    // of the step, before uplift. No layers (or uniform ones): bedrock's k_dt
    // everywhere, and bedrock is not read.
    const Geology* geology = nullptr;
    std::span<const double> bedrock = {};
    // The handed of ONE EROSION, m, one value per cell, 0 but on river cells. Empty in
    // a step that does not carry THE LOAD.
    std::span<const double> handed = {};
    // H* of A STEP WITH COVER, m, 0..max_gravel_scale_m; below min_gravel_scale_m there is
    // no cover. Then rock_cut, one value per cell, is written for every river cell: the
    // rock it lost, m, >= 0.
    double gravel_scale_m = 0.0;
    std::span<double> rock_cut = {};

    bool deposits() const { return g > 0.0 || g_sediment > 0.0; }
};

// What one erosion did. Volumes are dx2 times compensated sums.
struct ErosionReport {
    double delivered_m3 = 0.0;  // what arrives at base level: the ledger's output
    double eroded_m3 = 0.0;     // of the cells that ended below h_up
    double deposited_m3 = 0.0;  // of the cells that ended above h_up
    double rounding_m3 = 0.0;   // ROUNDING, m^3
    std::size_t eroded_cells = 0;
    std::size_t deposited_cells = 0;
    // Of the last pass:
    std::size_t clamped_cells = 0;
    std::size_t bisected_cells = 0;
    std::size_t unconverged_cells = 0;
    std::size_t iterations = 0;  // over all cells and passes, of SLOPE EXPONENT or of
                                 // THE GRAVEL COVER, which does not count as bisected
    int passes = 0;
    double lowest_flux_m = 0.0;  // the least any cell passes on, or 0 if none is below
};

// ONE EROSION with its PASSES. surface holds the ground at the start of the step
// on entry and the new ground on return; after_uplift is h_up and sediment the
// thickness at the start of the step (s of THE TWO MATERIALS and THE COLUMN). fill and routing
// are those of the ground at the start of the step, area_m2 and upstream_cells
// are on their grid: for each cell the drainage area in m^2 and N, from
// accumulate_drainage, in a step with valley floors with those of its owner for each covered
// cell (owners_drainage, sim/floors.hpp), or, in a test, made up. q_in is working space, which is
// resized to one value per cell; with that size already, nothing is allocated.
// On return it holds the FLUX of the final heights, which a step reads at the
// mouth cells (sim/deltas.hpp).
// Throws std::invalid_argument, before surface changes, for grids that differ, a
// k_dt that is not finite or is negative, an m outside 0..2, an n outside
// 0.5..4, a g outside 0..max_deposition_g (k_dt_sediment and g_sediment are
// held to the same), layers that check_geology refuses for surface or whose
// bedrock has another size, a rise that is not finite or is negative, lakes of
// another grid or a handed of another size or without river_cells, a gravel scale outside
// 0..max_gravel_scale_m or, where it gives a cover, without handed, with both g at 0,
// without a k_dt_sediment above 0 or with a rock_cut of another size; std::runtime_error,
// with surface part done, if PASSES fail. lakes (empty for none: lake cells then pass
// everything on) get pending and river written: river holds what each group took at the
// final heights. If lakes.inflow is not empty, INFLOW of sim/lakes.hpp is written into it,
// from the final heights too; it must hold one value per lake cell, or
// std::invalid_argument is thrown as above. Overflow of F is not checked here: advance
// does it, with the numbers of this step. river_cells are those of find_river_cells
// (sim/channels.hpp), with the covered cells of cover_floors (sim/floors.hpp), or empty in a step without any: the law then acts on every dry cell.
ErosionReport erode_and_deposit(Field2D<double>& surface, const Field2D<double>& after_uplift,
                                const Field2D<double>& sediment, const DepressionFill& fill,
                                const FlowRouting& routing,
                                const Field2D<double>& area_m2,
                                const Field2D<std::uint32_t>& upstream_cells,
                                const ErosionLaw& law, std::vector<double>& q_in,
                                LakeGroups& lakes,
                                std::span<const std::uint8_t> river_cells = {});

}  // namespace lm
