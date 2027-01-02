#include "sim/lakes.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <limits>
#include <optional>
#include <span>
#include <stdexcept>
#include <vector>

#include "core/parallel.hpp"
#include "sim/cell_loops.hpp"

namespace lm {

namespace {

// What one of the PIECES OF THE STACK (sim/flow.hpp) has of lakes.
struct PieceOfLakes {
    std::vector<std::uint32_t> cells;
    std::vector<std::uint32_t> exit;  // of its groups, in the order of first_at
    std::vector<std::uint32_t> first_at;
    std::int32_t groups_before = 0;
};

// The slot, exit and first_at of the groups, numbered as the stack meets them.
void number_groups(LakeGroups& groups, const DepressionFill& fill, const FlowRouting& routing) {
    const auto depth = fill.lake_depth.values();
    const auto receiver = routing.receiver.values();
    auto& slot = groups.slot;
    std::vector<PieceOfLakes> pieces(routing.pieces());
    for_stack_pieces(routing, [&](std::size_t i, std::span<const std::uint32_t> piece) {
        PieceOfLakes& own = pieces[i];
        const auto begin = static_cast<std::uint32_t>(piece.data() - routing.stack.data());
        // Receivers come before their donors in the stack, so the exit of a lake
        // cell is known when its turn comes.
        for (std::size_t k = 0; k < piece.size(); ++k) {
            const std::uint32_t c = piece[k];
            if (!(depth[c] > 0.0)) {
                continue;
            }
            own.cells.push_back(c);
            const std::uint32_t r = receiver[c];
            if (depth[r] > 0.0) {
                slot[c] = slot[r];
                continue;
            }
            if (slot[r] == LakeGroups::none) {
                slot[r] = -2 - static_cast<std::int32_t>(own.exit.size());
                own.exit.push_back(r);
                own.first_at.push_back(begin + static_cast<std::uint32_t>(k));
            }
            slot[c] = static_cast<std::int32_t>(groups.group_of_exit(r));
        }
    });
    for (PieceOfLakes& own : pieces) {
        own.groups_before = static_cast<std::int32_t>(groups.exit.size());
        groups.exit.insert(groups.exit.end(), own.exit.begin(), own.exit.end());
        groups.first_at.insert(groups.first_at.end(), own.first_at.begin(), own.first_at.end());
    }
    parallel_for(pieces.size(), 1, [&](std::size_t i, std::size_t) {
        for (const std::uint32_t c : pieces[i].cells) {
            slot[c] += pieces[i].groups_before;
        }
        for (const std::uint32_t x : pieces[i].exit) {
            slot[x] -= pieces[i].groups_before;
        }
    });
}

}  // namespace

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

    fill_values(groups.slot, ground.size(), LakeGroups::none);
    number_groups(groups, fill, routing);

    // Room and capacity, in increasing cell index.
    const auto filled = fill.filled.values();
    const auto z = ground.values();
    detail::find_cells(z.size(), groups.cells, [&](std::size_t c) { return depth[c] > 0.0; });
    groups.room.resize(groups.cells.size());
    groups.top.resize(groups.cells.size());
    detail::each_cell(groups.cells.size(), [&](std::size_t k) {
        const std::uint32_t c = groups.cells[k];
        groups.top[k] = filled[c] + rise(groups.exit[static_cast<std::size_t>(groups.slot[c])]);
        groups.room[k] = std::max(0.0, groups.top[k] - (z[c] + rise(c)));
    });
    std::vector<CompensatedSum> capacity(groups.exit.size());
    for (std::size_t k = 0; k < groups.cells.size(); ++k) {
        capacity[static_cast<std::size_t>(groups.slot[groups.cells[k]])].add(groups.room[k]);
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
    groups.sources.reserve(groups.exit.size());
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
    groups.sources.clear();
    for (std::size_t first = 0; first < order.size();) {
        const std::int32_t slot = group_of(order[first]);
        CompensatedSum total;
        std::size_t end = first;
        for (; end < order.size() && group_of(order[end]) == slot; ++end) {
            total.add(groups.inflow[order[end]]);
        }
        groups.sources.push_back(
            {.next = first,
             .end = end,
             .share = groups.river[static_cast<std::size_t>(slot)] / total.value(),
             .totals = {}});
        first = end;
    }
    // The fans of a group from its next source on, as far as the room reaches. They read and
    // write only the group's cells, so the groups can go side by side.
    const auto build = [&](LakeGroups::Sources& sources, std::optional<std::size_t> lane) {
        if (sources.next == sources.end) {
            return;
        }
        const std::size_t first = order[sources.next];
        Fan fan(groups.slot, group_of(first), groups.top[first], shape, bedrock, sediment,
                law.space);
        if (lane) {
            fan.use_lane(*lane);
        }
        for (; sources.next < sources.end; ++sources.next) {
            const std::size_t k = order[sources.next];
            if (!fan.place(groups.cells[k], groups.inflow[k] * sources.share, sources.totals)) {
                return;
            }
        }
    };
    std::atomic<std::size_t> taken = 0;
    parallel_for(FanSpace::lane_count, 1, [&](std::size_t lane, std::size_t) {
        for (std::size_t g = taken++; g < groups.sources.size(); g = taken++) {
            build(groups.sources[g], lane);
        }
    });
    for (LakeGroups::Sources& sources : groups.sources) {
        const auto g = static_cast<std::size_t>(group_of(order[sources.end - 1]));
        build(sources, std::nullopt);  // what needs more room than a lane has
        after.placed[g] = sources.totals.placed_m.value();
        rounding_m += sources.totals.rounding_m;
    }

    const auto b = bedrock.values();
    const auto s = sediment.values();
    detail::each_cell(groups.cells.size(), [&](std::size_t k) {
        const std::size_t c = groups.cells[k];
        groups.room[k] = std::max(0.0, groups.top[k] - (b[c] + s[c]));
    });
    for (std::size_t k = 0; k < groups.cells.size(); ++k) {
        after.open[static_cast<std::size_t>(group_of(k))].add(groups.room[k]);
    }
    return after;
}

// Raises each lake cell by its group's fraction of its room, and adds its ROUNDING. After
// fans a cell without room keeps its ground.
void raise_cells(const LakeGroups& groups, std::span<const double> fraction, bool after_fans,
                 std::span<const double> bedrock, std::span<double> sediment,
                 double& rounding_m) {
    constexpr double inf = std::numeric_limits<double>::infinity();
    const auto [raised_m] = detail::sum_cells<1>(groups.cells.size(), [&](std::size_t k, auto& sum) {
        const std::size_t c = groups.cells[k];
        const auto g = static_cast<std::size_t>(groups.slot[c]);
        if (fraction[g] == 0.0 || (after_fans && groups.room[k] == 0.0)) {
            return;
        }
        const double before = sediment[c];
        double after = 0.0;
        if (fraction[g] < 1.0) {
            const double d = fraction[g] * groups.room[k];
            after = before + d;
            sum[0].add(half_spacing(d) + half_spacing(after));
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
            sum[0].add(half_spacing(with_room) + (after - with_room));
        }
        sediment[c] = after;
    });
    rounding_m += raised_m;
}

}  // namespace

LakeFill fill_lakes(LakeGroups& groups, const Field2D<double>& bedrock,
                    Field2D<double>& sediment, const LakeFanLaw* fans) {
    LakeFill result;
    if (groups.empty()) {
        return result;
    }
    if (fans && !(groups.inflow.size() == groups.cells.size() &&
                  fans->space.marks.size() == bedrock.size())) {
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
