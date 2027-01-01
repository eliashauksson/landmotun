#include "sim/lakes.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <span>
#include <stdexcept>
#include <vector>

#include "sim/cell_loops.hpp"

namespace lm {

LakeGroups find_lake_groups(const Field2D<double>& ground, const DepressionFill& fill,
                            const FlowRouting& routing, const CellRise& rise) {
    const auto same_grid = [&ground](const auto& field) {
        return field.nx() == ground.nx() && field.ny() == ground.ny();
    };
    if (!(same_grid(fill.filled) && same_grid(fill.lake_depth) && same_grid(fill.base_level) &&
          same_grid(routing.receiver) && routing.stack.size() == ground.size())) {
        throw std::invalid_argument("lakes: the layers are on different grids");
    }
    if (ground.size() >= (std::size_t{1} << 31)) {
        throw std::invalid_argument("lakes: the map has too many cells");
    }
    LakeGroups groups;
    const auto depth = fill.lake_depth.values();
    if (std::none_of(depth.begin(), depth.end(), [](double d) { return d > 0.0; })) {
        return groups;
    }

    // Receivers come before their donors in the stack, so the exit of a lake
    // cell is known when its turn comes.
    const auto receiver = routing.receiver.values();
    groups.slot.assign(ground.size(), LakeGroups::none);
    auto& slot = groups.slot;
    std::vector<std::uint32_t> places;  // of the lake cells in the stack
    detail::find_cells(routing.stack.size(), places,
                       [&](std::size_t at) { return depth[routing.stack[at]] > 0.0; });
    for (const std::uint32_t at : places) {
        const std::uint32_t c = routing.stack[at];
        const std::uint32_t r = receiver[c];
        if (depth[r] > 0.0) {
            slot[c] = slot[r];
            continue;
        }
        if (slot[r] == LakeGroups::none) {
            slot[r] = -2 - static_cast<std::int32_t>(groups.exit.size());
            groups.exit.push_back(r);
            groups.first_at.push_back(at);
        }
        slot[c] = static_cast<std::int32_t>(groups.group_of_exit(r));
    }

    // Room and capacity, in increasing cell index.
    const auto filled = fill.filled.values();
    const auto z = ground.values();
    std::vector<CompensatedSum> capacity(groups.exit.size());
    std::vector<std::uint32_t> lake_cells;
    detail::find_cells(z.size(), lake_cells, [&](std::size_t c) { return depth[c] > 0.0; });
    for (const std::uint32_t c : lake_cells) {
        const auto g = static_cast<std::size_t>(slot[c]);
        const double top = filled[c] + rise(groups.exit[g]);
        const double room = std::max(0.0, top - (z[c] + rise(c)));
        groups.cells.push_back(static_cast<std::uint32_t>(c));
        groups.room.push_back(room);
        groups.top.push_back(top);
        capacity[g].add(room);
    }
    groups.capacity.reserve(capacity.size());
    for (const CompensatedSum& sum : capacity) {
        groups.capacity.push_back(sum.value());
    }
    groups.pending.assign(groups.exit.size(), 0.0);
    groups.river.assign(groups.exit.size(), 0.0);
    groups.creep.assign(groups.exit.size(), CompensatedSum{});
    return groups;
}

void make_room_for_fans(LakeGroups& groups, FanSpace& space) {
    groups.inflow.assign(groups.cells.size(), 0.0);
    space.order.reserve(groups.cells.size());
    space.fit(groups.cells.size());  // no group has more
}

namespace {

// The sediment s of a cell with this bedrock after FILLING of a full group: the
// least value from `start` up that keeps bedrock + s at or above top.
double raise_to_top(double bedrock, double start, double top) {
    double s = start;
    while (bedrock + s < top) {
        const double deficit = top - (bedrock + s);
        s = std::max(std::nextafter(s, std::numeric_limits<double>::infinity()), s + deficit);
    }
    return s;
}

// What FANS leave to LEVEL FILL, one value per group.
struct AfterFans {
    std::vector<double> placed;        // by the fans, m
    std::vector<CompensatedSum> open;  // the room they left, m
};

// FANS, then the room of each cell after them, into groups.room. Adds the fans' ROUNDING.
AfterFans build_fans(LakeGroups& groups, const Field2D<double>& bedrock,
                     Field2D<double>& sediment, const LakeFanLaw& law, double& rounding_m) {
    AfterFans after{std::vector<double>(groups.exit.size(), 0.0),
                    std::vector<CompensatedSum>(groups.exit.size())};
    const auto group_of = [&groups](std::size_t k) { return groups.slot[groups.cells[k]]; };
    std::vector<std::size_t>& order = law.space.order;
    order.clear();
    for (std::size_t k = 0; k < groups.cells.size(); ++k) {
        if (groups.inflow[k] > 0.0 && groups.river[static_cast<std::size_t>(group_of(k))] > 0.0) {
            order.push_back(k);
        }
    }
    // Group by group. The cells are in increasing index, so ties are taken in that order.
    std::sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) {
        if (group_of(a) != group_of(b)) {
            return group_of(a) < group_of(b);
        }
        const double va = groups.inflow[a];
        const double vb = groups.inflow[b];
        return va > vb || (va == vb && a < b);
    });

    const DeltaConfig shape{.topset_slope = law.topset_slope,
                            .foreset_slope = law.foreset_slope,
                            .roughness = 0.0,
                            .kept_share = 1.0};
    for (std::size_t first = 0; first < order.size();) {
        const std::int32_t slot = group_of(order[first]);
        const auto g = static_cast<std::size_t>(slot);
        CompensatedSum total;
        std::size_t end = first;
        for (; end < order.size() && group_of(order[end]) == slot; ++end) {
            total.add(groups.inflow[order[end]]);
        }
        const double share = groups.river[g] / total.value();
        Fan fan(groups.slot, slot, groups.top[order[first]], shape, bedrock, sediment,
                law.space);
        FanTotals totals;
        for (; first < end; ++first) {
            const std::size_t k = order[first];
            fan.place(groups.cells[k], groups.inflow[k] * share, totals);
        }
        after.placed[g] = totals.placed_m.value();
        rounding_m += totals.rounding_m;
    }

    const auto b = bedrock.values();
    const auto s = sediment.values();
    for (std::size_t k = 0; k < groups.cells.size(); ++k) {
        const std::size_t c = groups.cells[k];
        groups.room[k] = std::max(0.0, groups.top[k] - (b[c] + s[c]));
        after.open[static_cast<std::size_t>(groups.slot[c])].add(groups.room[k]);
    }
    return after;
}

// Raises each lake cell by its group's fraction of its room, and adds its ROUNDING. After
// fans a cell without room keeps its ground.
void raise_cells(const LakeGroups& groups, std::span<const double> fraction, bool after_fans,
                 std::span<const double> bedrock, std::span<double> sediment,
                 double& rounding_m) {
    constexpr double inf = std::numeric_limits<double>::infinity();
    for (std::size_t k = 0; k < groups.cells.size(); ++k) {
        const std::size_t c = groups.cells[k];
        const auto g = static_cast<std::size_t>(groups.slot[c]);
        if (fraction[g] == 0.0 || (after_fans && groups.room[k] == 0.0)) {
            continue;
        }
        const double before = sediment[c];
        double after = 0.0;
        if (fraction[g] < 1.0) {
            const double d = fraction[g] * groups.room[k];
            after = before + d;
            rounding_m += half_spacing(d) + half_spacing(after);
        } else {
            double top = groups.top[k];
            // The exit's ground after uplift is (b + rise) + s, and top above is
            // (b + s) + rise: a rounding apart. The lake must not stand a rounding
            // below its exit, or it would be a pit the next fill finds, for ever.
            const std::size_t x = groups.exit[g];
            const double exit_ground = bedrock[x] + sediment[x];
            if (exit_ground > top &&
                exit_ground - top <= exit_nudge_ulps * (std::nextafter(top, inf) - top)) {
                top = exit_ground;
            }
            const double with_room = before + groups.room[k];
            after = raise_to_top(bedrock[c], with_room, top);
            rounding_m += half_spacing(with_room) + (after - with_room);
        }
        sediment[c] = after;
    }
}

}  // namespace

LakeFill fill_lakes(LakeGroups& groups, const Field2D<double>& bedrock,
                    Field2D<double>& sediment, const LakeFanLaw* fans) {
    LakeFill result;
    if (groups.empty()) {
        return result;
    }
    if (fans && !(groups.inflow.size() == groups.cells.size() &&
                  fans->space.is_queued.size() == bedrock.size())) {
        throw std::invalid_argument("lakes: fans need an inflow per lake cell and their space");
    }
    const std::size_t count = groups.exit.size();
    std::vector<double> fraction(count, 0.0);
    CompensatedSum river_m;
    CompensatedSum creep_m;
    CompensatedSum excess_m;
    double rounding_m = 0.0;  // a bound, so a plain sum is enough
    AfterFans after;
    if (fans) {
        after = build_fans(groups, bedrock, sediment, *fans, rounding_m);
    }
    for (std::size_t g = 0; g < count; ++g) {
        const double capacity = groups.capacity[g];
        const double creep = groups.creep[g].value();
        if (!(capacity > 0.0)) {
            excess_m.add(creep);
            continue;
        }
        const double river = groups.river[g];
        const double remaining = capacity - river;
        const bool overfilled = creep >= remaining;
        double kept = overfilled ? remaining : creep;
        if (overfilled) {
            excess_m.add(creep - remaining);
        }
        if (fans) {  // LEVEL FILL
            const double rest = river - after.placed[g];
            const double level = kept + std::max(0.0, rest);
            const double room = after.open[g].value();
            rounding_m += 4.0 * unit_roundoff * river + half_spacing(rest) +
                          half_spacing(level) + std::max(0.0, -rest) +
                          5.0 * unit_roundoff * level;
            if (level >= room) {
                fraction[g] = 1.0;
                excess_m.add(level - room);
                kept -= level - room;
            } else {
                fraction[g] = level / room;
            }
        } else {
            fraction[g] = overfilled ? 1.0 : std::min(1.0, (river + kept) / capacity);
        }
        river_m.add(river);
        creep_m.add(kept);
        rounding_m += unit_roundoff * (5.0 * (river + kept) + 2.0 * creep);
        if (fraction[g] >= 1.0) {
            ++result.full_groups;
        }
    }
    raise_cells(groups, fraction, fans != nullptr, bedrock.values(), sediment.values(),
                rounding_m);

    const double dx2 = bedrock.dx() * bedrock.dx();
    result.river_m3 = river_m.value() * dx2;
    result.creep_m3 = creep_m.value() * dx2;
    result.excess_m3 = excess_m.value() * dx2;
    result.rounding_m3 = rounding_m * dx2;
    return result;
}

}  // namespace lm
