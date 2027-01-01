#include "sim/landslides.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <limits>
#include <stdexcept>

#include "core/ledger.hpp"
#include "core/parallel.hpp"
#include "sim/cell_loops.hpp"
#include "sim/fixed_cells.hpp"
#include "sim/geology.hpp"
#include "sim/layers.hpp"

namespace lm {

LandslideSpace::LandslideSpace(std::size_t cells)
    : value(cells), target(cells), cut(cells), out(cells), total_weight(cells), mark(cells) {
    // A cell is in each list once at most, and cut_slides keeps the queue to the
    // same size, so nothing is allocated later.
    for (auto* list : {&candidates, &lowered, &routed, &receivers}) {
        list->reserve(cells);
    }
    queue.reserve(cells);
}

namespace {

// The 8 neighbours in the order of GATHERING: w, e, s, n, sw, ne, se, nw.
constexpr std::array<std::array<int, 2>, 8> sides = {
    {{-1, 0}, {1, 0}, {0, -1}, {0, 1}, {-1, -1}, {1, 1}, {1, -1}, {-1, 1}}};

double gathered(const std::array<double, 8>& v) {
    return ((v[0] + v[1]) + (v[2] + v[3])) + ((v[4] + v[5]) + (v[6] + v[7]));
}

// The bits of LandslideSpace::mark. Only fixed_bit stays through the stage.
constexpr std::uint8_t fixed_bit = 1;
constexpr std::uint8_t lowered_bit = 2;
constexpr std::uint8_t routed_bit = 4;
constexpr std::uint8_t candidate_bit = 8;

class Slides {
public:
    Slides(Field2D<double>& bedrock, Field2D<double>& sediment, const DepressionFill& fill,
           const LandslideConfig& config, std::span<const double> k_factor,
           LandslideSpace& space, LakeGroups* lakes, RiverMouths* mouths, HandOver* hand_over)
        : bedrock_(bedrock.values()),
          sediment_(sediment.values()),
          fill_(fill),
          config_(config),
          k_factor_(k_factor),
          s_(space),
          lakes_(lakes),
          mouths_(mouths),
          hand_over_(hand_over),
          nx_(bedrock.nx()),
          ny_(bedrock.ny()),
          dx_(bedrock.dx()) {
        const double diagonal = dx_ * std::sqrt(2.0);
        for (std::size_t side = 0; side < sides.size(); ++side) {
            distance_[side] = side < 4 ? dx_ : diagonal;
        }
        const auto filled = fill.filled.values();
        detail::each_cell(bedrock_.size(), [&](std::size_t c) {
            const bool level = fill.holds_level(c);
            const bool held = level || (hand_over && hand_over->is_river(c));
            s_.mark[c] = held ? fixed_bit : 0;
            s_.value[c] = level ? filled[c] : bedrock_[c] + sediment_[c];
            s_.cut[c] = 0.0;
            s_.out[c] = 0.0;
        });
        detail::find_cells(bedrock_.size(), s_.candidates,
                           [&](std::size_t c) { return s_.mark[c] == 0; });
    }

    LandslideReport run() {
        LandslideReport report;
        if (find_targets() > landslide_tolerance_m) {
            cut_slides();
            apply_cut();
            report.cut_cells = s_.lowered.size();
            run_out();
            apply_runout();
            settle(report);
        }
        const double dx2 = dx_ * dx_;
        report.cut_m3 = cut_m_.value() * dx2;
        report.deposited_m3 = deposited_m_.value() * dx2;
        report.lake_m3 = lake_m_.value() * dx2;
        report.handed_m3 = handed_m_.value() * dx2;
        report.out_m3 = out_m_.value() * dx2;
        report.rounding_m3 = rounding_m_.value() * dx2;
        return report;
    }

private:
    bool fixed(std::size_t c) const { return (s_.mark[c] & fixed_bit) != 0; }

    // Calls visit(neighbour, side) for each neighbour of c.
    template <typename Visit>
    void for_sides(std::size_t c, Visit visit) const {
        const int i = static_cast<int>(c % static_cast<std::size_t>(nx_));
        const int j = static_cast<int>(c / static_cast<std::size_t>(nx_));
        for (std::size_t side = 0; side < sides.size(); ++side) {
            const int ni = i + sides[side][0];
            const int nj = j + sides[side][1];
            if (ni >= 0 && ni < nx_ && nj >= 0 && nj < ny_) {
                visit(static_cast<std::size_t>(nj) * static_cast<std::size_t>(nx_) +
                          static_cast<std::size_t>(ni),
                      side);
            }
        }
    }

    // F(c). Infinite for a cell without neighbours.
    double stable_height(std::size_t c) const {
        const bool hard = !k_factor_.empty() && is_hard_rock(k_factor_[c]);
        const double rock_slope = hard ? config_.hard_rock_slope : config_.soft_rock_slope;
        double ts = std::numeric_limits<double>::infinity();
        double tr = ts;
        for_sides(c, [&](std::size_t nb, std::size_t side) {
            ts = std::min(ts, s_.value[nb] + config_.sediment_slope * distance_[side]);
            tr = std::min(tr, s_.value[nb] + rock_slope * distance_[side]);
        });
        return std::max(ts, std::min(bedrock_[c], tr));
    }

    // F of every candidate, and the largest value - F among them, m.
    double find_targets() {
        parallel_for(s_.candidates.size(), cells_per_task, [&](std::size_t begin, std::size_t end) {
            for (std::size_t k = begin; k < end; ++k) {
                const std::size_t c = s_.candidates[k];
                s_.target[c] = stable_height(c);
            }
        });
        return detail::largest_of(s_.candidates.size(), [&](std::size_t k) {
            const std::uint32_t c = s_.candidates[k];
            return s_.value[c] - s_.target[c];
        });
    }

    void lower(std::uint32_t c, double to) {
        if ((s_.mark[c] & lowered_bit) == 0) {
            s_.mark[c] |= lowered_bit;
            s_.target[c] = s_.value[c];
            s_.lowered.push_back(c);
        }
        s_.value[c] = to;
        // A full queue holds entries of cells lowered again since. Drop them:
        // at most one a cell is left, and none for c, whose value just changed.
        if (s_.queue.size() == s_.value.size()) {
            std::erase_if(s_.queue, [&](const auto& e) { return e.first != s_.value[e.second]; });
            std::make_heap(s_.queue.begin(), s_.queue.end(), std::greater<>{});
        }
        s_.queue.emplace_back(to, c);
        std::push_heap(s_.queue.begin(), s_.queue.end(), std::greater<>{});
    }

    // CUT, on s_.value.
    void cut_slides() {
        s_.lowered.clear();
        s_.queue.clear();
        // The targets are all of the surface before the cut.
        auto& steep = s_.routed;  // places among the candidates; RUNOUT uses it later
        detail::find_cells(s_.candidates.size(), steep, [&](std::size_t k) {
            const std::uint32_t c = s_.candidates[k];
            return s_.target[c] < s_.value[c];
        });
        for (const std::uint32_t k : steep) {
            const std::uint32_t c = s_.candidates[k];
            lower(c, s_.target[c]);
        }
        while (!s_.queue.empty()) {
            std::pop_heap(s_.queue.begin(), s_.queue.end(), std::greater<>{});
            const auto [level, c] = s_.queue.back();
            s_.queue.pop_back();
            if (level != s_.value[c]) {
                continue;  // lowered again since
            }
            for_sides(c, [&](std::size_t nb, std::size_t) {
                // A cell at or below c cannot be made to fail by c.
                if (!fixed(nb) && s_.value[nb] > level) {
                    const double to = stable_height(nb);
                    if (to < s_.value[nb]) {
                        lower(static_cast<std::uint32_t>(nb), to);
                    }
                }
            });
        }
    }

    // Lowers c from its value h to `to`, into the layers. Returns what it lost.
    double take(std::size_t c, double h, double to) {
        const double lost = h - to;
        cut_m_.add(lost);
        rounding_m_.add(half_spacing(lost) + detail::split_into_layers(bedrock_[c], sediment_[c], h,
                                                                       to, half_spacing(h)));
        s_.value[c] = bedrock_[c] + sediment_[c];
        return lost;
    }

    // Adds v to c's sediment.
    void give(std::size_t c, double v) {
        sediment_[c] = sediment_[c] + v;
        deposited_m_.add(v);
        rounding_m_.add(half_spacing(sediment_[c]));
        s_.value[c] = bedrock_[c] + sediment_[c];
    }

    // The cut into the layers. s_.value is then the surface RUNOUT runs on.
    void apply_cut() {
        std::sort(s_.lowered.begin(), s_.lowered.end());
        for (const std::uint32_t c : s_.lowered) {
            s_.cut[c] = take(c, s_.target[c], s_.value[c]);
        }
    }

    // The slope from c, at its value, to a neighbour; 0 if that is not lower.
    double slope(std::size_t c, std::size_t nb, std::size_t side) const {
        const double drop = s_.value[c] - s_.value[nb];
        return drop > 0.0 ? drop / distance_[side] : 0.0;
    }

    // GATHERING: what the neighbours of c pass to it. weight(nb, c, side) is
    // the share nb has for c, out of its total_weight.
    template <typename Weight>
    double inflow(std::size_t c, Weight weight) const {
        std::array<double, 8> from{};
        for_sides(c, [&](std::size_t nb, std::size_t side) {
            if (s_.out[nb] > 0.0) {
                // The sides come in pairs of equal distance, so side serves
                // both ways.
                const double towards = weight(nb, c, side);
                if (towards > 0.0) {
                    from[side] = s_.out[nb] * (towards / s_.total_weight[nb]);
                }
            }
        });
        return gathered(from);
    }

    // How far c's value is above what sediment could stand at beside nb.
    double surplus(std::size_t c, std::size_t nb, std::size_t side) const {
        const double over = (s_.value[c] - s_.value[nb]) - config_.sediment_slope * distance_[side];
        return over > 0.0 ? over : 0.0;
    }

    auto by_slope() const {
        return [this](std::size_t from, std::size_t to, std::size_t side) {
            return slope(from, to, side);
        };
    }

    // WHAT REACHES A FIXED CELL, over s_.receivers.
    template <typename Weight>
    void leave(Weight weight) {
        std::sort(s_.receivers.begin(), s_.receivers.end());
        for (const std::uint32_t c : s_.receivers) {
            const double in = inflow(c, weight);
            rounding_m_.add(3.0 * unit_roundoff * in);
            switch (detail::give_to_fixed_cell(fill_, c, in, lakes_, mouths_, hand_over_)) {
                case detail::GivenTo::lake: lake_m_.add(in); break;
                case detail::GivenTo::river: handed_m_.add(in); break;
                case detail::GivenTo::out: out_m_.add(in); break;
            }
        }
    }

    // Lists c, once, among the free or the fixed cells that something reaches.
    // True the first time.
    bool reach(std::size_t c) {
        if ((s_.mark[c] & routed_bit) != 0) {
            return false;
        }
        s_.mark[c] |= routed_bit;
        (fixed(c) ? s_.receivers : s_.routed).push_back(static_cast<std::uint32_t>(c));
        return true;
    }

    void enqueue(std::uint32_t c) {
        if (reach(c) && !fixed(c)) {
            s_.queue.emplace_back(s_.value[c], c);
            std::push_heap(s_.queue.begin(), s_.queue.end());
        }
    }

    // One free cell of RUNOUT. Every cell that passes to it has been done.
    void route(std::uint32_t c) {
        const double in = inflow(c, by_slope());
        const double own = s_.cut[c];
        std::array<double, 8> slopes{};
        double steepest = 0.0;
        for_sides(c, [&](std::size_t nb, std::size_t side) {
            slopes[side] = slope(c, nb, side);
            steepest = std::max(steepest, slopes[side]);
        });
        double dep = 0.0;
        double rest = in;
        double out = 0.0;
        if (steepest == 0.0) {
            dep = in + own;
        } else {
            if (steepest < config_.sediment_slope) {
                const double ratio = steepest / config_.sediment_slope;
                dep = in * (1.0 - ratio * ratio);
                rest = in - dep;
            }
            if (rest <= landslide_trace_m) {
                dep = in;
                rest = 0.0;
            }
            out = rest + own;
        }
        rounding_m_.add(3.0 * unit_roundoff * in + half_spacing(dep) + half_spacing(rest) +
                        half_spacing(out) + 6.0 * unit_roundoff * out);
        s_.cut[c] = dep;  // 0 or more, and own is used up
        if (out > 0.0) {
            s_.out[c] = out;
            s_.total_weight[c] = gathered(slopes);
            for_sides(c, [&](std::size_t nb, std::size_t side) {
                if (slopes[side] > 0.0) {
                    enqueue(static_cast<std::uint32_t>(nb));
                }
            });
        }
    }

    // RUNOUT of the cuts, then WHAT REACHES A FIXED CELL.
    void run_out() {
        s_.routed.clear();
        s_.receivers.clear();
        s_.queue.clear();
        for (const std::uint32_t c : s_.lowered) {
            enqueue(c);
        }
        // The highest first: all that pass to a cell are higher than it.
        while (!s_.queue.empty()) {
            std::pop_heap(s_.queue.begin(), s_.queue.end());
            const std::uint32_t c = s_.queue.back().second;
            s_.queue.pop_back();
            route(c);
        }
        leave(by_slope());
    }

    // The runout's deposits into sediment.
    void apply_runout() {
        for (const std::uint32_t c : s_.routed) {
            if (s_.cut[c] > 0.0) {
                give(c, s_.cut[c]);
            }
        }
        next_candidates();
    }

    // SWEEPS.
    void settle(LandslideReport& report) {
        for (;;) {
            const double worst = find_targets();
            if (!(worst > landslide_tolerance_m)) {
                return;
            }
            if (report.sweeps == max_landslide_sweeps) {
                report.left_over_m = worst;
                return;
            }
            ++report.sweeps;
            sweep();
            report.cut_cells += s_.lowered.size();
        }
    }

    // One sweep, of the candidates whose F is in s_.target.
    void sweep() {
        s_.lowered.clear();
        s_.routed.clear();
        s_.receivers.clear();
        // The shares, all of the surface at the start.
        for (const std::uint32_t c : s_.candidates) {
            if (!(s_.value[c] - s_.target[c] > landslide_tolerance_m)) {
                continue;
            }
            s_.lowered.push_back(c);
            std::array<double, 8> over{};
            for_sides(c, [&](std::size_t nb, std::size_t side) {
                over[side] = surplus(c, nb, side);
                if (over[side] > 0.0) {
                    reach(nb);
                }
            });
            s_.total_weight[c] = gathered(over);
            s_.out[c] = s_.value[c] - (s_.value[c] - 0.5 * (s_.value[c] - s_.target[c]));
            rounding_m_.add(6.0 * unit_roundoff * s_.out[c]);
        }
        const auto share = [&](std::size_t from, std::size_t to, std::size_t side) {
            return surplus(from, to, side);
        };
        // What each cell gets, before any value changes.
        for (const std::uint32_t c : s_.routed) {
            s_.cut[c] = inflow(c, share);
            rounding_m_.add(3.0 * unit_roundoff * s_.cut[c]);
        }
        leave(share);
        for (const std::uint32_t c : s_.lowered) {
            take(c, s_.value[c], s_.value[c] - s_.out[c]);
        }
        for (const std::uint32_t c : s_.routed) {
            give(c, s_.cut[c]);
        }
        next_candidates();
    }

    // Clears the working arrays of the lowered and reached cells, and makes the
    // cells that may now fail the next candidates: those that changed and their
    // neighbours. No other cell can.
    void next_candidates() {
        s_.candidates.clear();
        const auto consider = [&](std::size_t c) {
            if (!fixed(c) && (s_.mark[c] & candidate_bit) == 0) {
                s_.mark[c] |= candidate_bit;
                s_.candidates.push_back(static_cast<std::uint32_t>(c));
            }
        };
        for (const auto* list : {&s_.lowered, &s_.routed}) {
            for (const std::uint32_t c : *list) {
                consider(c);
                for_sides(c, [&](std::size_t nb, std::size_t) { consider(nb); });
            }
        }
        for (const auto* list : {&s_.routed, &s_.receivers, &s_.lowered}) {
            for (const std::uint32_t c : *list) {
                s_.mark[c] &= fixed_bit;
                s_.cut[c] = 0.0;
                s_.out[c] = 0.0;
            }
        }
        for (const std::uint32_t c : s_.candidates) {
            s_.mark[c] &= fixed_bit;
        }
    }

    std::span<double> bedrock_;
    std::span<double> sediment_;
    const DepressionFill& fill_;
    const LandslideConfig& config_;
    std::span<const double> k_factor_;
    LandslideSpace& s_;
    LakeGroups* lakes_;
    RiverMouths* mouths_;
    HandOver* hand_over_;
    int nx_;
    int ny_;
    double dx_;
    std::array<double, 8> distance_{};
    CompensatedSum cut_m_;
    CompensatedSum deposited_m_;
    CompensatedSum lake_m_;
    CompensatedSum handed_m_;
    CompensatedSum out_m_;
    CompensatedSum rounding_m_;
};

}  // namespace

LandslideReport collapse_slopes(Field2D<double>& bedrock, Field2D<double>& sediment,
                                const DepressionFill& fill, const LandslideConfig& config,
                                std::span<const double> k_factor, LandslideSpace& space,
                                LakeGroups* lakes, RiverMouths* mouths,
                                HandOver* hand_over) {
    const std::size_t cells = bedrock.size();
    if (!(same_grid(sediment, bedrock) && same_grid(fill.filled, bedrock) &&
          same_grid(fill.lake_depth, bedrock) && same_grid(fill.base_level, bedrock) && same_grid(fill.sea, bedrock) &&
          space.value.size() == cells && (k_factor.empty() || k_factor.size() == cells))) {
        throw std::invalid_argument("collapse_slopes: the inputs are on different grids");
    }
    if (lakes && !lakes->empty() && lakes->slot.size() != cells) {
        throw std::invalid_argument("collapse_slopes: the lakes are on a different grid");
    }
    if (hand_over && !hand_over->fits(cells)) {
        throw std::invalid_argument("collapse_slopes: the river cells are on a different grid");
    }
    return Slides(bedrock, sediment, fill, config, k_factor, space, lakes, mouths, hand_over).run();
}

}  // namespace lm
