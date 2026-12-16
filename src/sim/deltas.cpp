#include "sim/deltas.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <tuple>

#include "core/ledger.hpp"
#include "core/rng.hpp"
#include "core/sea_level.hpp"
#include "sim/neighbours.hpp"

namespace lm {

namespace {

constexpr int switch_kind = 0;
constexpr int entry_kind = 1;

using detail::FanEvent;

// The heap order, reversed so that its front is the smallest.
bool later(const FanEvent& a, const FanEvent& b) {
    return std::tie(a.r, a.kind, a.dist2, a.cell) > std::tie(b.r, b.kind, b.dist2, b.cell);
}

bool is_outlet(std::uint32_t c, int nx, int ny, const BoundaryConfig& boundary) {
    const auto width = static_cast<std::uint32_t>(nx);
    return is_outlet_cell(nx, ny, static_cast<int>(c % width), static_cast<int>(c / width),
                          boundary);
}

// The running totals of the fans, in metres of height over one cell.
struct FanTotals {
    CompensatedSum placed_m;
    CompensatedSum export_m;
    CompensatedSum bypass_m;
    std::size_t shut_in = 0;
    double rounding_m = 0.0;  // a bound, so a plain sum is enough
    double largest_rest = 0.0;
};

// One source at a time.
class Fan {
public:
    Fan(const DepressionFill& fill, const BoundaryConfig& boundary, const DeltaConfig& delta,
        const Field2D<double>& bedrock, Field2D<double>& sediment,
        const Field2D<double>* offsets, FanSpace& space)
        : fill_(fill),
          boundary_(boundary),
          delta_(delta),
          bedrock_(bedrock),
          sediment_(sediment),
          offsets_(offsets),
          amplitude_m_(delta.roughness * delta.topset_slope * bedrock.dx()),
          space_(space),
          width_(static_cast<std::uint32_t>(bedrock.nx())) {}

    // THE SHARE, FILL and DEPOSITS for one source of volume v at cell m.
    void place(std::uint32_t m, double v, FanTotals& totals) {
        const double kept = delta_.kept_share * v;
        totals.bypass_m.add(v - kept);
        if (!(kept > 0.0)) {
            return;
        }
        mouth_i_ = m % width_;
        mouth_j_ = m / width_;
        grow(m, kept);
        deposit(v, kept, totals);
        for (const std::uint32_t c : space_.queued) {
            space_.is_queued[c] = 0;
        }
        space_.queued.clear();
        space_.covered.clear();
        space_.floor.clear();
        space_.events.clear();
    }

private:
    std::uint64_t dist2(std::uint32_t c) const {
        const std::int64_t di = static_cast<std::int64_t>(c % width_) - mouth_i_;
        const std::int64_t dj = static_cast<std::int64_t>(c / width_) - mouth_j_;
        return static_cast<std::uint64_t>(di * di + dj * dj);
    }
    double distance(std::uint64_t d2) const {
        return bedrock_.dx() * std::sqrt(static_cast<double>(d2));
    }
    // The o of ROUGHNESS.
    double offset(std::uint32_t c) const {
        if (offsets_ != nullptr) {
            return offsets_->values()[c];
        }
        if (amplitude_m_ == 0.0) {
            return 0.0;
        }
        const double u = u64_to_unit_double(splitmix64_mix(std::uint64_t{c} + 1));
        return amplitude_m_ * (2.0 * u - 1.0);
    }
    // The z of ROUGHNESS.
    double ground(std::uint32_t c) const {
        return (bedrock_.values()[c] - offset(c)) + sediment_.values()[c];
    }
    double surface(double r, double d) const {
        const double slope = r >= d ? delta_.topset_slope : delta_.foreset_slope;
        return sea_level_m + slope * (r - d);
    }
    // E of SHAPE for a floor z at distance d.
    double entry_radius(double z, double d) const {
        const double slope = z > sea_level_m ? delta_.topset_slope : delta_.foreset_slope;
        return d + (z - sea_level_m) / slope;
    }

    void push_event(const FanEvent& event) {
        space_.events.push_back(event);
        std::push_heap(space_.events.begin(), space_.events.end(), later);
    }

    void queue_entry(std::uint32_t c, double floor, double r_now) {
        space_.is_queued[c] = 1;
        space_.queued.push_back(c);
        const std::uint64_t d2 = dist2(c);
        const double d = distance(d2);
        push_event({std::max(entry_radius(floor, d), r_now), floor, d2, c, entry_kind});
    }

    // From c, which is not an outlet cell.
    void queue_neighbours(std::uint32_t c, double r_now) {
        detail::for_neighbours(c, bedrock_.nx(), bedrock_.ny(), [&](std::uint32_t nb) {
            if (space_.is_queued[nb] == 0 && fill_.sea.values()[nb] != 0) {
                const double floor = outlet(nb) ? std::max(ground(nb), ground(c)) : ground(nb);
                queue_entry(nb, floor, r_now);
            }
        });
    }

    bool outlet(std::uint32_t c) const {
        return is_outlet(c, bedrock_.nx(), bedrock_.ny(), boundary_);
    }

    // FILL for a fan of volume kept, the K of THE SHARE: finds the covered cells, R*,
    // whether there is a LAST CELL and whether the fan is SHUT IN.
    void grow(std::uint32_t mouth, double kept) {
        partial_last_ = false;
        shut_in_ = false;
        queue_entry(mouth, ground(mouth), -std::numeric_limits<double>::infinity());
        double r_now = space_.events.front().r;
        double v_now = 0.0;
        std::size_t fore = 0;
        std::size_t top = 0;
        const auto rate = [&] {
            return delta_.foreset_slope * static_cast<double>(fore) +
                   delta_.topset_slope * static_cast<double>(top);
        };
        while (!space_.events.empty()) {
            const FanEvent event = space_.events.front();
            const double at = v_now + rate() * (event.r - r_now);
            if (!(at < kept)) {
                r_end_ = r_now + (kept - v_now) / rate();
                return;
            }
            std::pop_heap(space_.events.begin(), space_.events.end(), later);
            space_.events.pop_back();
            r_now = event.r;
            v_now = at;
            if (event.kind == switch_kind) {
                --fore;
                ++top;
                continue;
            }
            const std::uint32_t c = event.cell;
            space_.covered.push_back(c);
            space_.floor.push_back(event.floor);
            const double d = distance(event.dist2);
            const double jump = event.r > entry_radius(event.floor, d)
                                    ? std::max(0.0, surface(r_now, d) - event.floor)
                                    : 0.0;
            if (v_now + jump >= kept) {
                partial_last_ = true;
                r_end_ = r_now;
                return;
            }
            v_now += jump;
            if (d > r_now) {
                ++fore;
                push_event({d, 0.0, event.dist2, c, switch_kind});
            } else {
                ++top;
            }
            if (!outlet(c)) {
                queue_neighbours(c, r_now);
            }
        }
        shut_in_ = true;
        r_end_ = r_now;
    }

    // DEPOSITS into the sediment, and off the map at outlet cells and from a SHUT IN
    // fan: v is the source's V, kept its K.
    void deposit(double v, double kept, FanTotals& totals) {
        const std::vector<std::uint32_t>& covered = space_.covered;
        std::vector<double>& dep = space_.deposit;
        dep.resize(covered.size());
        // The LAST CELL, covered partly, is the last one covered.
        const std::size_t partial = partial_last_ ? covered.size() - 1 : covered.size();
        CompensatedSum sum;
        std::size_t largest = 0;  // not an outlet cell: the first covered is the mouth
        for (std::size_t k = 0; k < covered.size(); ++k) {
            const std::uint32_t c = covered[k];
            dep[k] = k == partial
                         ? 0.0
                         : std::max(0.0, surface(r_end_, distance(dist2(c))) - space_.floor[k]);
            sum.add(dep[k]);
            const bool larger =
                dep[k] > dep[largest] || (dep[k] == dep[largest] && c < covered[largest]);
            if (larger && !outlet(c)) {
                largest = k;
            }
        }
        const double rest = kept - sum.value();
        const bool rest_leaves = shut_in_ && rest > 0.0;
        double rounding = 4.0 * unit_roundoff * v + half_spacing(rest);
        if (!rest_leaves) {
            const std::size_t target = partial_last_ && rest >= 0.0 ? partial : largest;
            dep[target] = std::max(0.0, dep[target] + rest);
            rounding += half_spacing(dep[target]);
        }
        totals.rounding_m += rounding;
        if (!partial_last_ && !shut_in_) {  // else rest is a share of the volume
            totals.largest_rest = std::max(totals.largest_rest, std::abs(rest) / kept);
        }
        totals.shut_in += shut_in_ ? 1 : 0;

        CompensatedSum exported;
        const auto sediment = sediment_.values();
        for (std::size_t k = 0; k < covered.size(); ++k) {
            const std::uint32_t c = covered[k];
            if (dep[k] == 0.0) {
                continue;
            }
            if (outlet(c)) {
                exported.add(dep[k]);
            } else {
                sediment[c] = sediment[c] + dep[k];
                totals.rounding_m += half_spacing(sediment[c]);
            }
        }
        if (rest_leaves) {
            exported.add(rest);
        }
        totals.placed_m.add(kept - exported.value());
        totals.export_m.add(exported.value());
    }

    const DepressionFill& fill_;
    const BoundaryConfig& boundary_;
    const DeltaConfig& delta_;
    const Field2D<double>& bedrock_;
    Field2D<double>& sediment_;
    const Field2D<double>* offsets_;
    double amplitude_m_;

    FanSpace& space_;
    std::uint32_t width_;
    std::uint32_t mouth_i_ = 0;
    std::uint32_t mouth_j_ = 0;
    bool partial_last_ = false;
    bool shut_in_ = false;
    double r_end_ = 0.0;
};

}  // namespace

void RiverMouths::add(std::size_t cell, double v) {
    const auto found = std::lower_bound(cells.begin(), cells.end(), cell);
    if (found == cells.end() || *found != cell) {
        return;
    }
    double& volume = volume_m[static_cast<std::size_t>(found - cells.begin())];
    volume += v;
    rounding_m += half_spacing(volume);
}

RiverMouths find_river_mouths(const DepressionFill& fill, const BoundaryConfig& boundary) {
    const int nx = fill.sea.nx();
    const int ny = fill.sea.ny();
    if (fill.sea.size() > std::numeric_limits<std::uint32_t>::max()) {
        throw std::invalid_argument("find_river_mouths: too many cells");
    }
    const auto sea = fill.sea.values();
    RiverMouths mouths;
    std::size_t sea_cells = 0;
    for (std::size_t k = 0; k < sea.size(); ++k) {
        if (sea[k] == 0) {
            continue;
        }
        ++sea_cells;
        const auto c = static_cast<std::uint32_t>(k);
        bool coast = false;
        detail::for_neighbours(c, nx, ny,
                               [&](std::uint32_t nb) { coast = coast || sea[nb] == 0; });
        if (coast && !is_outlet(c, nx, ny, boundary)) {
            mouths.cells.push_back(c);
        }
    }
    mouths.volume_m.assign(mouths.cells.size(), 0.0);
    // A fan covers sea cells only.
    mouths.space.is_queued.assign(sea.size(), 0);
    mouths.space.queued.reserve(sea_cells);
    mouths.space.covered.reserve(sea_cells);
    mouths.space.floor.reserve(sea_cells);
    mouths.space.deposit.reserve(sea_cells);
    mouths.space.events.reserve(sea_cells);
    mouths.space.order.reserve(mouths.cells.size());
    return mouths;
}

DeltaFill fill_deltas(RiverMouths& mouths, const DepressionFill& fill,
                      const BoundaryConfig& boundary, const DeltaConfig& delta,
                      const Field2D<double>& bedrock, Field2D<double>& sediment,
                      const Field2D<double>* offsets) {
    if (!(same_grid(sediment, bedrock) && same_grid(fill.sea, bedrock) &&
          (offsets == nullptr || same_grid(*offsets, bedrock)) &&
          mouths.space.is_queued.size() == bedrock.size())) {
        throw std::invalid_argument("fill_deltas: the layers are on different grids");
    }
    if (!(std::isfinite(delta.topset_slope) && delta.topset_slope > 0.0 &&
          std::isfinite(delta.foreset_slope) && delta.foreset_slope > 0.0)) {
        throw std::invalid_argument("fill_deltas: the slopes must be finite and positive");
    }
    if (!(std::isfinite(delta.roughness) && delta.roughness >= 0.0)) {
        throw std::invalid_argument("fill_deltas: the roughness must be finite and 0 or more");
    }
    if (!(delta.kept_share >= 0.0 && delta.kept_share <= 1.0)) {
        throw std::invalid_argument("fill_deltas: the kept share must be 0 to 1");
    }
    std::vector<std::size_t>& order = mouths.space.order;
    order.clear();
    for (std::size_t k = 0; k < mouths.cells.size(); ++k) {
        if (mouths.volume_m[k] > 0.0) {
            order.push_back(k);
        }
    }
    // The cells are in increasing index, so ties are taken in that order. Not
    // std::stable_sort, which may allocate.
    std::sort(order.begin(), order.end(), [&mouths](std::size_t a, std::size_t b) {
        const double va = mouths.volume_m[a];
        const double vb = mouths.volume_m[b];
        return va > vb || (va == vb && a < b);
    });

    FanTotals totals;
    totals.rounding_m = mouths.rounding_m;
    Fan fan(fill, boundary, delta, bedrock, sediment, offsets, mouths.space);
    for (const std::size_t k : order) {
        fan.place(mouths.cells[k], mouths.volume_m[k], totals);
    }
    const double dx2 = bedrock.dx() * bedrock.dx();
    return {.placed_m3 = totals.placed_m.value() * dx2,
            .export_m3 = totals.export_m.value() * dx2,
            .bypass_m3 = totals.bypass_m.value() * dx2,
            .rounding_m3 = totals.rounding_m * dx2,
            .sources = order.size(),
            .shut_in = totals.shut_in,
            .largest_rest = totals.largest_rest};
}

}  // namespace lm
