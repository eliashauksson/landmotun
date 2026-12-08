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
// a cell takes.
//
// A DEPARTURE FROM THE PAPER (decided 2026-12-05): Q here includes the cell's
// own U - dh/dt, as the integral of Eq. 11 does. The paper's grid form (Eqs. 13
// and 15, Appendix A) adds up only the cells strictly upstream, and divides by
// the same N. Including the own cell makes a steady slope (1 + g)^(1/n) times
// the one without deposition in every cell, whatever N (their Eq. 24), where
// the paper's form gives (1 + g * (N - 1) / N)^(1/n), which depends on the cell
// size. It also keeps the flux from becoming negative for any g.
//
// ONE EROSION, in metres. h_up is the ground after uplift, h the new ground.
//   E    = h_up - h, the net erosion of a cell; negative where it was raised.
//   q_in = what arrives from the cell's donors; the cell passes on q_in + E.
//
// FLUX, from any heights h: q_in = 0 everywhere; then the routing stack is
// walked backwards (donors before their receivers), and each cell c that is not
// its own receiver r does
//   out = q_in[c] + (h_up[c] - h[c]);  q_in[r] = q_in[r] + out.
// The roots of the stack are the base-level cells. What arrives at them leaves
// the land: at an outlet cell the map, at a mouth in the sea it goes into a fan
// (sim/deltas.hpp).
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
//   - r = receiver[c]. The base of the cell is b = fill.filled[r] if r is a
//     base-level cell or a lake cell: the water surface at the start of the
//     step, or, for a dry outlet cell, its ground. Otherwise b = h[r], which has
//     its new height already. Slopes are taken from heights and water levels,
//     never from the routing surface, whose slopes on flats are made by epsilon.
//   - k_dt and g below are the cell's own, by THE TWO MATERIALS.
//   - a = g / double(N[c]), and h_dep = h_up[c] + (a * q_in[c]) / (1.0 + a): the
//     height the cell would have with deposition but no erosion.
//   - If h_dep <= b, there is no erosion: h = h_dep. This happens on a plateau,
//     on a lake shore at the lake's level, and where receivers were chosen on
//     the routing surface.
//   - d = dx if r is in the same row or column, and std::sqrt(2.0) * dx if not
//     (the expression of flow.hpp).
//   - n = 1 (exactly): F = ((k_dt * std::pow(area_m2[c], m)) / d) / (1.0 + a)
//     and z = (h_dep + F * b) / (1.0 + F).
//   - Any other n: SLOPE EXPONENT below gives x from
//     G = ((k_dt * std::pow(area_m2[c], m)) / std::pow(d, n)) / (1.0 + a) and
//     x_up = h_dep - b, and z = b + x.
//   Then z = std::max(z, b), then z = std::min(z, h_dep), in that order. The two
//   clamps can change a result only by rounding. Cells for which a clamp changed
//   z are counted. h = z.
// With g = 0, a is 0, so h_dep is h_up and F and G are undivided, bit for bit:
// the erosion of M3.
//
// THE TWO MATERIALS (S33). Each cell takes one k_dt and one g for the whole
// step, from s, its sediment at the start of the step:
//   cover = std::min(1.0, s / full_cover_m)
//   k_dt  = bedrock's k_dt + cover * (sediment's k_dt - bedrock's k_dt)
//   g     = bedrock's g    + cover * (sediment's g    - bedrock's g)
// Where the rock has layers (S34, sim/geology.hpp), bedrock's k_dt above is the
// cell's: law's k_dt * k_factor[c], of the rock at the surface at the start of
// the step, taken before the blend. It also stays through the step. A factor of
// 1 changes no bit. Factors are at most 1, so no cell erodes faster than k_dt.
// So bare rock has bedrock's values, a cover of full_cover_m (1 m) or more has
// sediment's (to rounding), and equal values give one material bit for bit. They
// stay as they are through the passes, so the passes converge as with one
// material. A step that cuts through a cover keeps the values it started with.
// Decided 2026-12-08. Changing material within the step was tried and dropped:
// where sediment was the harder, either the passes never settled or bare rock
// took sediment's values.
//
// K is in m^(1 - 2m) per year (m = 0.5: 1/yr), A in m^2, S has no unit, so n
// does not change K's unit.
//
// PASSES. Before the first pass, h is the ground at the start of the step, as
// the paper starts, except that base-level and lake cells are at h_up. With
// both g = 0 there is exactly one pass. Otherwise the tolerance is set after the
// first pass:
//   H     = the largest |h_up| over all cells
//   ref   = the larger of rise_m (the uplift of the step) and the first pass's
//           largest change
//   tol   = max(deposition_tolerance * ref,
//               deposition_floor_spacings * (std::nextafter(H, infinity) - H))
// deposition_tolerance is 1e-4 (decided 2026-12-05): with 1e-3, S29's first
// value, the errors left by the bound below added up over long runs. Their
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
// among them.
//
// NEGATIVE FLUX. With the passes converged exactly, every cell passes on at
// least 0. Stopped at tol, a cell passes on at least -(N - 1) * tol, up to
// rounding. A cell that receives a negative flux has h_dep below h_up, by less
// than (the larger g) * tol, and where h_up is at or just above b it can end that
// much below b.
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
// step. Neither makes a cell rise through erosion.
//
// ROUNDING, for the rock ledger (sim/evolution.hpp). The flux of the final
// heights gives what leaves. Over all cells it differs from the sum of the true
// h_up - h by at most half the spacing of doubles at each rounded E = h_up - h
// that is not 0, and at each of the two sums of FLUX (out and the new q_in[r]),
// where for a lake's last cell the two sums are the new pending and out, and each
// exit adds two more: pending - taken, and the new q_in[x].

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "core/field2d.hpp"
#include "sim/depressions.hpp"
#include "sim/flow.hpp"
#include "sim/lakes.hpp"

namespace lm {

// The stopping rule and the cap of SLOPE EXPONENT.
inline constexpr double newton_tolerance = 1e-12;
inline constexpr int newton_max_iterations = 200;

// The stopping rule and the cap of PASSES.
inline constexpr double deposition_tolerance = 1e-4;
inline constexpr double deposition_floor_spacings = 16.0;
inline constexpr int max_deposition_passes = 100;

// The cover of THE TWO MATERIALS from which a cell has sediment's values, m.
inline constexpr double full_cover_m = 1.0;

// The numbers of ONE EROSION.
struct ErosionLaw {
    double k_dt = 0.0;    // bedrock's k * (dt in years), >= 0
    double m = 0.0;       // area exponent, 0..2
    double n = 1.0;       // slope exponent, 0.5..4
    double g = 0.0;       // bedrock's deposition coefficient, 0..max_deposition_g
    double rise_m = 0.0;  // the uplift of the step, for the tolerance of PASSES
    // Sediment's k * (dt in years) and g, as above. -1 is refused, so that a law
    // built without them fails.
    double k_dt_sediment = -1.0;
    double g_sediment = -1.0;
    // The factor of each cell's rock on bedrock's k_dt (sim/geology.hpp), above
    // 0 and at most 1, one value per cell; empty: 1 everywhere.
    std::span<const double> k_factor = {};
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
    std::size_t iterations = 0;  // Newton iterations over all cells and passes
    int passes = 0;
    double lowest_flux_m = 0.0;  // the least any cell passes on, or 0 if none is below
};

// ONE EROSION with its PASSES. surface holds the ground at the start of the step
// on entry and the new ground on return; after_uplift is h_up and sediment the
// thickness at the start of the step (s of THE TWO MATERIALS). fill and routing
// are those of the ground at the start of the step, area_m2 and upstream_cells
// are on their grid: for each cell the drainage area in m^2 and N, from
// accumulate_drainage or, in a test, made up. q_in is working space, which is
// resized to one value per cell; with that size already, nothing is allocated.
// On return it holds the FLUX of the final heights, which a step reads at the
// mouth cells (sim/deltas.hpp).
// Throws std::invalid_argument, before surface changes, for grids that differ, a
// k_dt that is not finite or is negative, an m outside 0..2, an n outside
// 0.5..4, a g outside 0..max_deposition_g (k_dt_sediment and g_sediment are
// held to the same), a k_factor of another size or outside (0, 1] or a rise that is not finite or is negative or lakes of
// another grid; std::runtime_error, with surface part done,
// if PASSES fail. lakes (empty for none: lake cells then pass everything on) get
// pending and river written: river holds what each group took at the final
// heights. Overflow of F is not checked here: advance does it, with the numbers
// of this step.
ErosionReport erode_and_deposit(Field2D<double>& surface, const Field2D<double>& after_uplift,
                                const Field2D<double>& sediment, const DepressionFill& fill,
                                const FlowRouting& routing,
                                const Field2D<double>& area_m2,
                                const Field2D<std::uint32_t>& upstream_cells,
                                const ErosionLaw& law, std::vector<double>& q_in,
                                LakeGroups& lakes);

}  // namespace lm
