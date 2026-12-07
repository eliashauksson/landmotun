#include "sim/lakes.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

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
    const auto base = fill.base_level.values();
    groups.slot.assign(ground.size(), LakeGroups::none);
    auto& slot = groups.slot;
    for (const std::uint32_t c : routing.stack) {
        if (!(depth[c] > 0.0)) {
            continue;
        }
        const std::uint32_t r = receiver[c];
        if (depth[r] > 0.0) {
            slot[c] = slot[r];
            continue;
        }
        if (slot[r] == LakeGroups::none) {
            slot[r] = -2 - static_cast<std::int32_t>(groups.exit.size());
            groups.exit.push_back(r);
            groups.exit_is_base.push_back(base[r] != 0 ? 1 : 0);
        }
        slot[c] = static_cast<std::int32_t>(groups.group_of_exit(r));
    }

    // Room and capacity, in increasing cell index.
    const auto filled = fill.filled.values();
    const auto z = ground.values();
    std::vector<CompensatedSum> capacity(groups.exit.size());
    for (std::size_t c = 0; c < z.size(); ++c) {
        if (!(depth[c] > 0.0)) {
            continue;
        }
        const auto g = static_cast<std::size_t>(slot[c]);
        const double top =
            groups.exit_is_base[g] != 0 ? filled[c] : filled[c] + rise(groups.exit[g]);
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

namespace {

// How many spacings above its top a lake is raised to meet its exit (FILLING).
constexpr double exit_nudge_ulps = 8.0;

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

}  // namespace

LakeFill fill_lakes(const LakeGroups& groups, const Field2D<double>& bedrock,
                    Field2D<double>& sediment) {
    LakeFill result;
    if (groups.empty()) {
        return result;
    }
    constexpr double u = std::numeric_limits<double>::epsilon() / 2.0;  // 2^-53
    constexpr double inf = std::numeric_limits<double>::infinity();
    const std::size_t count = groups.exit.size();
    std::vector<double> fraction(count, 0.0);
    CompensatedSum river_m;
    CompensatedSum creep_m;
    CompensatedSum excess_m;
    double rounding_m = 0.0;  // a bound, so a plain sum is enough
    for (std::size_t g = 0; g < count; ++g) {
        const double capacity = groups.capacity[g];
        const double creep = groups.creep[g].value();
        if (!(capacity > 0.0)) {
            excess_m.add(creep);
            continue;
        }
        const double river = groups.river[g];
        const double remaining = capacity - river;
        double kept = creep;
        if (creep >= remaining) {
            kept = remaining;
            fraction[g] = 1.0;
            excess_m.add(creep - remaining);
        } else {
            fraction[g] = std::min(1.0, (river + kept) / capacity);
        }
        river_m.add(river);
        creep_m.add(kept);
        rounding_m += u * (5.0 * (river + kept) + 2.0 * creep);
        if (fraction[g] >= 1.0) {
            ++result.full_groups;
        }
    }

    const auto bedrock_values = bedrock.values();
    const auto sediment_values = sediment.values();
    for (std::size_t k = 0; k < groups.cells.size(); ++k) {
        const std::size_t c = groups.cells[k];
        const auto g = static_cast<std::size_t>(groups.slot[c]);
        if (fraction[g] == 0.0) {
            continue;
        }
        const double before = sediment_values[c];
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
            const double exit_ground = bedrock_values[x] + sediment_values[x];
            if (groups.exit_is_base[g] == 0 && exit_ground > top &&
                exit_ground - top <= exit_nudge_ulps * (std::nextafter(top, inf) - top)) {
                top = exit_ground;
            }
            const double with_room = before + groups.room[k];
            after = raise_to_top(bedrock_values[c], with_room, top);
            rounding_m += half_spacing(with_room) + (after - with_room);
        }
        sediment_values[c] = after;
    }
    const double dx2 = bedrock.dx() * bedrock.dx();
    result.river_m3 = river_m.value() * dx2;
    result.creep_m3 = creep_m.value() * dx2;
    result.excess_m3 = excess_m.value() * dx2;
    result.rounding_m3 = rounding_m * dx2;
    return result;
}

}  // namespace lm
