#include "sim/fan.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <tuple>

#include "core/rng.hpp"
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

}  // namespace

void FanSpace::fit(std::size_t cells) {
    queued.reserve(cells);
    covered.reserve(cells);
    floor.reserve(cells);
    deposit.reserve(cells);
    events.reserve(cells);
}

Fan::Fan(const DepressionFill& fill, const BoundaryConfig& boundary, const DeltaConfig& delta,
         const Field2D<double>& bedrock, Field2D<double>& sediment,
         const Field2D<double>* offsets, bool backfills, FanSpace& space)
    : Fan(delta, bedrock, sediment, space) {
    fill_ = &fill;
    boundary_ = &boundary;
    level_m_ = fill.sea_level_m;
    offsets_ = offsets;
    backfills_ = backfills;
}

Fan::Fan(const DeltaConfig& delta, const Field2D<double>& bedrock, Field2D<double>& sediment,
         FanSpace& space)
    : delta_(delta),
      bedrock_(bedrock),
      sediment_(sediment),
      amplitude_m_(delta.roughness * delta.topset_slope * bedrock.dx()),
      space_(space),
      width_(static_cast<std::uint32_t>(bedrock.nx())) {}

Fan::Fan(std::span<const std::int32_t> slot, std::int32_t group, double level_m,
         const DeltaConfig& delta, const Field2D<double>& bedrock, Field2D<double>& sediment,
         FanSpace& space)
    : Fan(delta, bedrock, sediment, space) {
    slot_ = slot;
    group_ = group;
    level_m_ = level_m;
}

// THE SHARE, FILL and DEPOSITS for a volume v at cell m.
void Fan::place(std::uint32_t m, double v, FanTotals& totals) {
    const double kept = delta_.kept_share * v;
    totals.bypass_m.add(v - kept);
    if (!(kept > 0.0)) {
        return;
    }
    source_i_ = m % width_;
    source_j_ = m / width_;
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

std::uint64_t Fan::dist2(std::uint32_t c) const {
    const std::int64_t di = static_cast<std::int64_t>(c % width_) - source_i_;
    const std::int64_t dj = static_cast<std::int64_t>(c / width_) - source_j_;
    return static_cast<std::uint64_t>(di * di + dj * dj);
}

double Fan::distance(std::uint64_t d2) const {
    return bedrock_.dx() * std::sqrt(static_cast<double>(d2));
}

// The o of ROUGHNESS.
double Fan::offset(std::uint32_t c) const {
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
double Fan::ground(std::uint32_t c) const {
    return (bedrock_.values()[c] - offset(c)) + sediment_.values()[c];
}

double Fan::surface(double r, double d) const {
    const double slope = r >= d ? delta_.topset_slope : delta_.foreset_slope;
    return level_m_ + slope * (r - d);
}

// E of SHAPE for a floor z at distance d.
double Fan::entry_radius(double z, double d) const {
    const double slope = z > level_m_ ? delta_.topset_slope : delta_.foreset_slope;
    return d + (z - level_m_) / slope;
}

void Fan::push_event(const FanEvent& event) {
    space_.events.push_back(event);
    std::push_heap(space_.events.begin(), space_.events.end(), later);
}

void Fan::queue_entry(std::uint32_t c, double floor, double r_now) {
    space_.is_queued[c] = 1;
    space_.queued.push_back(c);
    const std::uint64_t d2 = dist2(c);
    const double d = distance(d2);
    push_event({std::max(entry_radius(floor, d), r_now), floor, d2, c, entry_kind});
}

// From c, which is not an outlet cell. Returns how many of them are of the basin.
std::size_t Fan::queue_neighbours(std::uint32_t c, double r_now) {
    std::size_t of_basin = 0;
    const bool from_land = on_land(c);
    detail::for_neighbours(c, bedrock_.nx(), bedrock_.ny(), [&](std::uint32_t nb) {
        if (space_.is_queued[nb] == 0 && (in_basin(nb) || on_land(nb)) &&
            !(from_land && outlet(nb))) {
            const double floor = outlet(nb) ? std::max(ground(nb), ground(c)) : ground(nb);
            queue_entry(nb, floor, r_now);
            of_basin += in_basin(nb) ? 1 : 0;
        }
    });
    return of_basin;
}

bool Fan::in_basin(std::uint32_t c) const {
    return slot_.empty() ? fill_->sea.values()[c] != 0 : slot_[c] == group_;
}

bool Fan::on_land(std::uint32_t c) const {
    return backfills_ && !fill_->holds_level(c);
}

bool Fan::outlet(std::uint32_t c) const {
    return slot_.empty() && is_outlet_cell(bedrock_.nx(), bedrock_.ny(), c, *boundary_);
}

// FILL for a fan of volume kept, the K of THE SHARE: finds the covered cells, R*,
// whether there is a LAST CELL and whether the fan is SHUT IN.
void Fan::grow(std::uint32_t source, double kept) {
    partial_last_ = false;
    shut_in_ = false;
    queue_entry(source, ground(source), -std::numeric_limits<double>::infinity());
    double r_now = space_.events.front().r;
    double v_now = 0.0;
    std::size_t fore = 0;
    std::size_t top = 0;
    std::size_t waiting = 1;  // the queued cells of the basin that are not covered yet
    const auto rate = [&] {
        return delta_.foreset_slope * static_cast<double>(fore) +
               delta_.topset_slope * static_cast<double>(top);
    };
    while (!space_.events.empty()) {
        const FanEvent event = space_.events.front();
        if (waiting == 0 && fore == 0 && event.r > r_now) {
            break;  // only LAND is left, and all of it above the fan
        }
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
        waiting -= in_basin(c) ? 1 : 0;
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
            waiting += queue_neighbours(c, r_now);
        }
    }
    shut_in_ = true;
    r_end_ = r_now;
}

// DEPOSITS into the sediment, and off the map at outlet cells and from a SHUT IN
// fan: v is the source's V, kept its K.
void Fan::deposit(double v, double kept, FanTotals& totals) {
    const std::vector<std::uint32_t>& covered = space_.covered;
    std::vector<double>& dep = space_.deposit;
    dep.resize(covered.size());
    // The LAST CELL, covered partly, is the last one covered.
    const std::size_t partial = partial_last_ ? covered.size() - 1 : covered.size();
    CompensatedSum sum;
    std::size_t largest = 0;  // not an outlet cell: the first covered is the source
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

}  // namespace lm
