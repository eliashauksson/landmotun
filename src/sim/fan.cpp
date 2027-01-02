#include "sim/fan.hpp"

#include <algorithm>
#include <atomic>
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

void FanLists::fit(std::size_t cells) {
    queued.reserve(cells);
    covered.reserve(cells);
    floor.reserve(cells);
    deposit.reserve(cells);
    events.reserve(cells);
    room = std::max(room, cells);
}

void FanLists::clear() {
    queued.clear();
    covered.clear();
    floor.clear();
    events.clear();
}

void FanSpace::fit(std::size_t cells) {
    alone.fit(cells);
    lanes.resize(lane_count);
    for (FanLists& lane : lanes) {
        lane.fit(std::min(cells, lane_cells));
    }
    grown.resize(batch);
    raised.reserve(cells);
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
      lists_(&space.alone),
      width_(static_cast<std::uint32_t>(bedrock.nx())) {}

Fan::Fan(std::span<const std::int32_t> slot, std::int32_t group, double level_m,
         const DeltaConfig& delta, const Field2D<double>& bedrock, Field2D<double>& sediment,
         FanSpace& space)
    : Fan(delta, bedrock, sediment, space) {
    slot_ = slot;
    group_ = group;
    level_m_ = level_m;
}

void Fan::use_lane(std::size_t lane) {
    lists_ = &space_.lanes[lane];
    queued_bit_ = static_cast<std::uint16_t>(1U << lane);
    shares_marks_ = true;
}

void Fan::set_source(std::uint32_t m) {
    source_i_ = m % width_;
    source_j_ = m / width_;
}

bool Fan::place(std::uint32_t m, double v, FanTotals& totals) {
    const double kept = delta_.kept_share * v;
    if (kept > 0.0) {
        lists_->clear();
        const std::optional<GrownFan> fan = grow(m, kept);
        if (!fan) {
            return false;
        }
        deposit(v, kept, *fan, *lists_, totals);
    }
    totals.bypass_m.add(v - kept);
    return true;
}

std::optional<GrownFan> Fan::grow_ahead(std::uint32_t m, double v) {
    const double kept = delta_.kept_share * v;
    return kept > 0.0 ? grow(m, kept) : std::nullopt;
}

void Fan::place_grown(std::uint32_t m, double v, const std::optional<GrownFan>& grown,
                      const FanLists& lane, FanTotals& totals) {
    notes_raised_ = true;
    if (!grown || std::any_of(lane.queued.begin() + static_cast<std::ptrdiff_t>(grown->first_queued),
                              lane.queued.begin() + static_cast<std::ptrdiff_t>(grown->end_queued),
                              [this](std::uint32_t c) {
                                  return is_marked(c, FanSpace::raised_bit);
                              })) {
        place(m, v, totals);
        return;
    }
    const double kept = delta_.kept_share * v;
    set_source(m);
    deposit(v, kept, *grown, lane, totals);
    totals.bypass_m.add(v - kept);
}

void Fan::end_batch() {
    for (const std::uint32_t c : space_.raised) {
        unmark(c, FanSpace::raised_bit);
    }
    space_.raised.clear();
}

bool Fan::is_marked(std::uint32_t c, std::uint16_t bit) const {
    const std::atomic_ref<std::uint16_t> marks(space_.marks[c]);
    return (marks.load(std::memory_order_relaxed) & bit) != 0;
}

void Fan::mark(std::uint32_t c, std::uint16_t bit) {
    if (shares_marks_) {
        std::atomic_ref<std::uint16_t>(space_.marks[c]).fetch_or(bit, std::memory_order_relaxed);
    } else {
        space_.marks[c] |= bit;
    }
}

void Fan::unmark(std::uint32_t c, std::uint16_t bit) {
    const auto others = static_cast<std::uint16_t>(~bit);
    if (shares_marks_) {
        std::atomic_ref<std::uint16_t>(space_.marks[c])
            .fetch_and(others, std::memory_order_relaxed);
    } else {
        space_.marks[c] &= others;
    }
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
    lists_->events.push_back(event);
    std::push_heap(lists_->events.begin(), lists_->events.end(), later);
}

void Fan::queue_entry(std::uint32_t c, double floor, double r_now) {
    mark(c, queued_bit_);
    lists_->queued.push_back(c);
    const std::uint64_t d2 = dist2(c);
    const double d = distance(d2);
    push_event({std::max(entry_radius(floor, d), r_now), floor, d2, c, entry_kind});
}

// From c, which is not an outlet cell. Returns how many of them are of the basin.
std::size_t Fan::queue_neighbours(std::uint32_t c, double r_now) {
    std::size_t of_basin = 0;
    const bool from_land = on_land(c);
    detail::for_neighbours(c, bedrock_.nx(), bedrock_.ny(), [&](std::uint32_t nb) {
        if (!is_marked(nb, queued_bit_) && (in_basin(nb) || on_land(nb)) &&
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

// FILL for a fan of volume kept, the K of THE SHARE, behind what the lists hold. Takes its
// own marks back. Empty, and the lists as before, if it finds too little room.
std::optional<GrownFan> Fan::grow(std::uint32_t source, double kept) {
    set_source(source);
    GrownFan fan{.first_queued = lists_->queued.size(), .first_covered = lists_->covered.size()};
    lists_->events.clear();
    const bool fits = fill(source, kept, fan);
    for (std::size_t k = fan.first_queued; k < lists_->queued.size(); ++k) {
        unmark(lists_->queued[k], queued_bit_);
    }
    if (!fits) {
        lists_->queued.resize(fan.first_queued);
        lists_->covered.resize(fan.first_covered);
        lists_->floor.resize(fan.first_covered);
        return std::nullopt;
    }
    fan.end_queued = lists_->queued.size();
    fan.end_covered = lists_->covered.size();
    return fan;
}

// Finds the covered cells, R*, whether there is a LAST CELL and whether the fan is SHUT IN.
// Returns false as soon as the room may end.
bool Fan::fill(std::uint32_t source, double kept, GrownFan& fan) {
    const bool limited = lists_ != &space_.alone;
    const auto room_for = [&](std::size_t more) {
        return !limited || lists_->queued.size() + more <= lists_->room;
    };
    if (!room_for(1)) {
        return false;
    }
    std::vector<FanEvent>& events = lists_->events;
    queue_entry(source, ground(source), -std::numeric_limits<double>::infinity());
    double r_now = events.front().r;
    double v_now = 0.0;
    std::size_t fore = 0;
    std::size_t top = 0;
    std::size_t waiting = 1;  // the queued cells of the basin that are not covered yet
    const auto rate = [&] {
        return delta_.foreset_slope * static_cast<double>(fore) +
               delta_.topset_slope * static_cast<double>(top);
    };
    while (!events.empty()) {
        const FanEvent event = events.front();
        if (waiting == 0 && fore == 0 && event.r > r_now) {
            break;  // only LAND is left, and all of it above the fan
        }
        const double at = v_now + rate() * (event.r - r_now);
        if (!(at < kept)) {
            fan.r_end = r_now + (kept - v_now) / rate();
            return true;
        }
        std::pop_heap(events.begin(), events.end(), later);
        events.pop_back();
        r_now = event.r;
        v_now = at;
        if (event.kind == switch_kind) {
            --fore;
            ++top;
            continue;
        }
        const std::uint32_t c = event.cell;
        waiting -= in_basin(c) ? 1 : 0;
        lists_->covered.push_back(c);
        lists_->floor.push_back(event.floor);
        const double d = distance(event.dist2);
        const double jump = event.r > entry_radius(event.floor, d)
                                ? std::max(0.0, surface(r_now, d) - event.floor)
                                : 0.0;
        if (v_now + jump >= kept) {
            fan.partial_last = true;
            fan.r_end = r_now;
            return true;
        }
        v_now += jump;
        if (d > r_now) {
            ++fore;
            push_event({d, 0.0, event.dist2, c, switch_kind});
        } else {
            ++top;
        }
        if (!outlet(c)) {
            if (!room_for(8)) {
                return false;
            }
            waiting += queue_neighbours(c, r_now);
        }
    }
    fan.shut_in = true;
    fan.r_end = r_now;
    return true;
}

// DEPOSITS into the sediment, and off the map at outlet cells and from a SHUT IN
// fan: v is the source's V, kept its K.
void Fan::deposit(double v, double kept, const GrownFan& fan, const FanLists& lists,
                  FanTotals& totals) {
    const std::size_t cells = fan.end_covered - fan.first_covered;
    const auto covered = std::span(lists.covered).subspan(fan.first_covered, cells);
    const auto floor = std::span(lists.floor).subspan(fan.first_covered, cells);
    std::vector<double>& dep = lists_->deposit;
    dep.resize(covered.size());
    // The LAST CELL, covered partly, is the last one covered.
    const std::size_t partial = fan.partial_last ? covered.size() - 1 : covered.size();
    CompensatedSum sum;
    std::size_t largest = 0;  // not an outlet cell: the first covered is the source
    for (std::size_t k = 0; k < covered.size(); ++k) {
        const std::uint32_t c = covered[k];
        dep[k] = k == partial
                     ? 0.0
                     : std::max(0.0, surface(fan.r_end, distance(dist2(c))) - floor[k]);
        sum.add(dep[k]);
        const bool larger =
            dep[k] > dep[largest] || (dep[k] == dep[largest] && c < covered[largest]);
        if (larger && !outlet(c)) {
            largest = k;
        }
    }
    const double rest = kept - sum.value();
    const bool rest_leaves = fan.shut_in && rest > 0.0;
    double rounding = 4.0 * unit_roundoff * v + half_spacing(rest);
    if (!rest_leaves) {
        const std::size_t target = fan.partial_last && rest >= 0.0 ? partial : largest;
        dep[target] = std::max(0.0, dep[target] + rest);
        rounding += half_spacing(dep[target]);
    }
    totals.rounding_m += rounding;
    if (!fan.partial_last && !fan.shut_in) {  // else rest is a share of the volume
        totals.largest_rest = std::max(totals.largest_rest, std::abs(rest) / kept);
    }
    totals.shut_in += fan.shut_in ? 1 : 0;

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
            if (notes_raised_ && !is_marked(c, FanSpace::raised_bit)) {
                mark(c, FanSpace::raised_bit);
                space_.raised.push_back(c);
            }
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
