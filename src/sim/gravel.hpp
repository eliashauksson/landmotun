#pragma once

// The gravel on a river's bed (S55): a river that cuts down keeps a thin cover of
// sediment and cuts the rock under it with the share of its stream power that gets
// through, exp(-H / H*) at a cover of thickness H. The law is SPACE's (Shobe, Tucker &
// Barnhart 2017, Geosci. Model Dev. 10, 4577, doi 10.5194/gmd-10-4577-2017) without
// porosity and wash load. Its solution here is its own. All with the rules of IEEE double
// arithmetic (no fused multiply-add). tools/python/step_erosion.py is the second version.
//
// WHERE IT ACTS: on the river cells of A STEP WITH COVER (sim/erosion.hpp), with
// H* = [erosion] gravel_scale_m.
//
// THE LAW, for the sediment H and the rock R of a cell, in height per time:
//   dH/dt = D - Ks A^m S^n (1 - exp(-H / H*))         (their Eqs. 5 and 11)
//   dR/dt = U - Kr A^m S^n exp(-H / H*)               (their Eq. 6)
// with Ks sediment's k and Kr that of the rock at hand. Their deposition V Qs / Q, with
// Q = r A, is (V / r) / N times the flux in height over one cell: our D = (g / N) * Q
// (THE MODEL, sim/erosion.hpp), so their V / r is our g.
//
// THE STEADY STATE it gives, where all that a catchment is raised goes down the river
// (their Eqs. 18 and 21):
//   Ks A^m S^n = (g + Ks / Kr) U        H = H* ln(1 + g Kr / Ks)
// for a river that is handed its hillsides' uplift. It comes out at any step length,
// since for a cover that does not change the step's equation below is the steady one.
//
// WHERE IT DEPARTS FROM SPACE, whose own scheme takes the slope of the step's start and
// needs steps of years: the slope is that of the step's END, as in every implicit step
// here. For that slope the stream power on sediment, e, and the deposit, D, are constant
// over the step, and the first equation has an exact solution (their Eq. 32). What does
// not reach sediment, `leak`, gets through to the rock and cuts down through the layers
// one after another. Height, cover and rock then give one equation in the new height. Its
// left side rises by at least 1 per metre, so it has exactly one root.
//
// THE GRAVEL COVER, the rule. For river cell c, with a, b, d and h_dep of ONE PASS
// (sim/erosion.hpp), s the sediment at the start of the step and
// load = q_in[c] + handed[c]. If h_dep <= b, h = h_dep and cut = 0. Else, with
//   F     = (k_dt_sediment * std::pow(area_m2[c], m)) / d     for n = 1 (exactly),
//           ... / std::pow(d, n) else
//   open  = std::exp(-s / H*)
//   r(j)  = k_dt / k_dt_sediment on uniform rock, times layer_k_factor of rock layer j
//           (THE COLUMN, sim/erosion.hpp) on layers
//   u0    = h_up - b,  top = h_dep - b
// at a height x above b:
//   e     = F * x                           for n = 1, F * std::pow(x, n) else
//   de    = F                               for n = 1, F * n * std::pow(x, n - 1.0) else
//   D     = a * (load + (u0 - x))
//   e > 0:
//     y = (e - D) / H*
//     y <= full_exponent:
//       m1    = std::expm1(y)
//       p     = m1 / y                      (1 at y = 0)
//       dp    = (m1 + 1.0) / m1 - 1.0 / y   (0.5 + y / 12.0 where |y| < 1e-4)
//       t     = ((e / H*) * p) * open
//       leak  = H* * std::log1p(t)
//       part  = t / (1.0 + t)
//     y > full_exponent, where expm1 could overflow:
//       dp    = 1.0 - 1.0 / y
//       t     = (std::log(e / H*) + (y - std::log(y))) - s / H*
//       leak  = H* * t,  part = 1           for t > full_exponent, else
//       leak  = H* * std::log1p(std::exp(t)),  part = std::exp(t) / (1.0 + std::exp(t))
//     dleak = H* * part * (de / e + dp * (de + a) / H*)
//   else: leak = dleak = 0
//   cut: THE COLUMN's layers from the top of the rock down. With cut = 0, left = leak,
//     r = r(0) and w the thickness of the surface's layer under the top of the rock
//     (`depth` there; the layers' own below it), while r * left > w:
//       cut = cut + w,  left = left - w / r,  r and w = the next layer's
//     (at most max_layer_bins times, and never on uniform rock), then
//       cut = cut + r * left
//   f     = ((x - u0) - D) + ((e - leak) + cut)
//   slope = 1.0 + a + de - (1.0 - r) * dleak
// with products and quotients of a line taken from left to right. e - leak + cut is what
// the river takes of the cell, D what it lays down, so f = 0 says that the new height is
// h_up less the one plus the other.
//   x starts at h[c] - b, where the last pass left it, or at top where that is not inside
// (0, top). Then, with lo = 0 and hi = top, for at most newton_max_iterations:
//   find f, slope and cut at x;  if f == 0: stop
//   if f > 0: hi = x, else lo = x
//   next = x - f / slope
//   done = slope and next are finite and |next - x| <= gravel_tolerance * next
//   if not done and (this is after iteration gravel_newton_iterations, or slope is not
//       finite, or not (lo < next < hi)):  next = 0.5 * (lo + hi)
//   if done: cut = std::max(cut + (r * dleak) * (next - x), 0.0)
//   x = next;  if done: stop
// (Newton's steps alone can jump between two heights inside the bracket for ever: f rises
// with x, but bends both ways where the rock is far harder than the sediment. Halving the
// bracket always ends. A cell of the default rock takes a few iterations.)
// The new height is h = b + x, clamped to b and h_dep as in ONE PASS. Without a stop the
// cell counts as not converged and keeps the last x and cut.
//
// WHY THE PASSES SETTLE WITHOUT A HELD COEFFICIENT. That is there because THE SPLIT, made
// anew in each pass, can move the height by more than its inputs moved. With k at most
// k_sediment this equation cannot: the height moves by less than b and D do, also where
// softer rock lies below. So nothing is held but F, which no pass changes, and the layers
// are looked at in every pass. With sediment harder than the rock a long step can be
// refused.
//   gravel_tolerance is enough for the same reason: the passes only end once no height
// moves by more than their own tolerance, and by then each solve is a last, tiny Newton
// step. (A single Newton step a pass, without the test, is not: at steps of 5000 yr and
// more some cells then jump back and forth.)
//
// The rock cut comes out beside the height, and TWO LAYERS (sim/evolution.hpp) takes it
// directly: sediment is what is left up to the new height. So no error of the solve
// creates or loses rock.

#include <cstdint>

#include "core/config.hpp"
#include "sim/geology.hpp"

namespace lm {

// The stopping rule of THE GRAVEL COVER, and the exponent from which it takes logarithms.
inline constexpr double gravel_tolerance = 1e-3;
inline constexpr int gravel_newton_iterations = 20;  // before it only bisects
inline constexpr double full_exponent = 40.0;

// What the equation of one cell needs. Heights are over its base b, in m.
struct CoveredCell {
    double f = 0.0;            // F: at a height x over b, stream power takes F * x^n of bare
                               // sediment in the step, m
    double n = 1.0;            // slope exponent
    double a = 0.0;            // g / N
    double load_m = 0.0;       // q_in + handed
    double risen_m = 0.0;      // u0, h_up - b: the ground after uplift
    double top_m = 0.0;        // h_dep - b, above 0
    double sediment_m = 0.0;   // s, at the start of the step
    double scale_m = 0.0;      // H*, at least min_gravel_scale_m
    double rock_ratio = 1.0;   // k_dt / k_dt_sediment, before any layer's factor
    // THE COLUMN's rock layers, or null for uniform rock.
    const Geology* layers = nullptr;
    std::int64_t surface_layer = 0;  // the layer at the top of the rock
    double depth_m = 0.0;            // and how far it goes down from there
};

struct CoveredHeight {
    double height_m = 0.0;    // x, over b
    double rock_cut_m = 0.0;  // cut, >= 0
    int iterations = 0;
    bool converged = false;
};

// What the solve needs of a cell that no pass changes, so that it is found only once:
struct CoveredBed {
    double open;   // exp(-s / H*)
    double ratio;  // r at the top of the rock
};
CoveredBed bed_of(const CoveredCell& cell);

// THE GRAVEL COVER of one cell with h_dep > b, from start_m = h[c] - b. bed is bed_of(cell).
CoveredHeight solve_covered(const CoveredCell& cell, const CoveredBed& bed, double start_m);
inline CoveredHeight solve_covered(const CoveredCell& cell, double start_m) {
    return solve_covered(cell, bed_of(cell), start_m);
}

}  // namespace lm
