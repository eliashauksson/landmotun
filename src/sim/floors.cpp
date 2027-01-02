#include "sim/floors.hpp"

#include <algorithm>
#include <cmath>

#include "core/parallel.hpp"
#include "core/river_shape.hpp"
#include "sim/cell_loops.hpp"

namespace lm {

namespace {

// Where a cell lies and the way to its receiver, both in cells. Every river cell has a
// receiver of its own, since only base-level cells are their own.
struct Link {
    int i;
    int j;
    double ux;
    double uy;

    Link(const FlowRouting& routing, std::size_t c)
        : i(column(routing, c)),
          j(row(routing, c)),
          ux(column(routing, routing.receiver.values()[c]) - i),
          uy(row(routing, routing.receiver.values()[c]) - j) {}

    static int column(const FlowRouting& routing, std::size_t c) {
        return static_cast<int>(c % static_cast<std::size_t>(routing.receiver.nx()));
    }
    static int row(const FlowRouting& routing, std::size_t c) {
        return static_cast<int>(c / static_cast<std::size_t>(routing.receiver.nx()));
    }
};

// Whether the centre of a cell is within `half` cells of a link.
bool within(const Link& link, int x, int y, double half) {
    const double px = x - link.i;
    const double py = y - link.j;
    const double t = std::clamp((px * link.ux + py * link.uy) /
                                    (link.ux * link.ux + link.uy * link.uy),
                                0.0, 1.0);
    const double ex = px - t * link.ux;
    const double ey = py - t * link.uy;
    return ex * ex + ey * ey <= half * half;
}

// The ground at a place in cells, up(s) of THE NEW WIDTHS.
double ground_at(const Field2D<double>& h, double x, double y) {
    x = std::clamp(x, 0.0, h.nx() - 1.0);
    y = std::clamp(y, 0.0, h.ny() - 1.0);
    const int i = std::min(static_cast<int>(x), std::max(h.nx() - 2, 0));
    const int j = std::min(static_cast<int>(y), std::max(h.ny() - 2, 0));
    const int east = std::min(i + 1, h.nx() - 1);  // i itself only on a map one cell wide
    const int north = std::min(j + 1, h.ny() - 1);
    const double a = x - i;
    const double b = y - j;
    return (h(i, j) * (1.0 - a) + h(east, j) * a) * (1.0 - b) +
           (h(i, north) * (1.0 - a) + h(east, north) * a) * b;
}

// The mean rise of the ground over the bed at d_m from the river on both sides.
double wall_rise_m(const Field2D<double>& h, const Link& link, double bed_m, double d_m) {
    const double length = std::sqrt(link.ux * link.ux + link.uy * link.uy);
    const double px = -link.uy / length * d_m / h.dx();
    const double py = link.ux / length * d_m / h.dx();
    return (std::max(ground_at(h, link.i + px, link.j + py) - bed_m, 0.0) +
            std::max(ground_at(h, link.i - px, link.j - py) - bed_m, 0.0)) /
           2.0;
}

}  // namespace

FloorCells cover_floors(const Field2D<double>& width_m, const DepressionFill& fill,
                        const FlowRouting& routing, const Drainage& drainage,
                        RiverCells& cells) {
    FloorCells out;
    if (width_m.empty()) {
        return out;
    }
    const int nx = width_m.nx();
    const int ny = width_m.ny();
    const double dx = width_m.dx();
    const auto widths = width_m.values();
    const auto area = drainage.area_m2.values();
    std::vector<std::uint32_t> wide;
    detail::find_cells(area.size(), wide, [&](std::size_t c) {
        return !(cells.river[c] == 0 || area[c] < floor_least_area_m2 || widths[c] <= dx);
    });
    for (const std::uint32_t c : wide) {
        if (out.owner.empty()) {
            fill_values(out.owner, area.size(), FloorCells::none);
        }
        const Link link(routing, c);
        const double half = widths[c] / 2.0 / dx;
        const int reach = static_cast<int>(std::min<double>(half, std::max(nx, ny))) + 1;
        for (int y = std::max(0, link.j - reach); y <= std::min(ny - 1, link.j + reach); ++y) {
            for (int x = std::max(0, link.i - reach); x <= std::min(nx - 1, link.i + reach);
                 ++x) {
                const std::size_t f = width_m.index(x, y);
                if (fill.holds_level(f) || area[f] >= floor_least_area_m2 ||
                    !within(link, x, y, half)) {
                    continue;
                }
                std::uint32_t& owner = out.owner[f];
                if (owner == FloorCells::none || area[c] > area[owner]) {
                    owner = static_cast<std::uint32_t>(c);
                }
            }
        }
    }
    if (out.owner.empty()) {
        return out;
    }
    // THE CLOSURE, on `cells`, which has the covered cells below as river cells already.
    std::vector<std::uint32_t> owned;  // places in the stack
    detail::find_cells(routing.stack.size(), owned, [&](std::size_t at) {
        return out.owner[routing.stack[at]] != FloorCells::none;
    });
    for (const std::uint32_t at : owned) {
        const std::uint32_t f = routing.stack[at];
        const std::uint32_t r = routing.receiver.values()[f];
        if (cells.river[r] == 0 && !fill.holds_level(r)) {
            continue;  // given back
        }
        if (cells.river[f] == 0) {
            cells.river[f] = 1;
            ++cells.rivers;
            --cells.hillsides;
        }
        ++out.covered;
    }
    return out;
}

FloorDrainage owners_drainage(const Drainage& drainage, const FloorCells& floors,
                              std::span<const std::uint8_t> river) {
    FloorDrainage out{drainage.area_m2, drainage.upstream_cells};
    detail::each_cell(floors.owner.size(), [&](std::size_t f) {
        const std::uint32_t owner = floors.owner[f];
        if (owner != FloorCells::none && river[f] != 0) {  // not given back
            out.area_m2.values()[f] = drainage.area_m2.values()[owner];
            out.upstream_cells.values()[f] = drainage.upstream_cells.values()[owner];
        }
    });
    return out;
}

double settled_extra_m(double q_l_m2_per_yr, double belt_m, double cut_m_per_yr) {
    const double u = std::max(cut_m_per_yr, floor_least_cut_m_per_yr);
    return q_l_m2_per_yr / u * std::log1p(u * belt_m / q_l_m2_per_yr);
}

double approach_extra_m(double extra_m, double settled_m, double dt_yr, double q_l_m2_per_yr,
                        double belt_m, double wall_m) {
    if (extra_m >= settled_m) {
        return settled_m;
    }
    return settled_m +
           (extra_m - settled_m) * std::exp(-dt_yr * q_l_m2_per_yr / (belt_m * wall_m));
}

FloorWidths grow_floors(const FloorLaw& law, const Field2D<double>& old_width_m,
                        const Field2D<double>& old_cut_m_per_yr, const FloorGround& ground,
                        const DepressionFill& fill, const FlowRouting& routing,
                        const Drainage& drainage, std::span<const std::uint8_t> river,
                        const FloorCells& floors) {
    const Field2D<double>& h = ground.h;
    const auto bed = h.values();
    const auto h_up = ground.h_up.values();
    const auto area = drainage.area_m2.values();
    const auto discharge = drainage.discharge_m3_s.values();
    const auto old_width = old_width_m.values();
    const auto old_cut = old_cut_m_per_yr.values();
    const Field2D<double> none(h.nx(), h.ny(), h.dx(), h.origin_x(), h.origin_y());
    FloorWidths out{none, none};
    const auto width = out.width_m.values();
    const auto cut = out.cut_m_per_yr.values();
    const double keep = std::exp(-law.dt_yr / floor_mean_yr);
    parallel_for(area.size(), cells_per_task, [&](std::size_t begin, std::size_t end) {
        for (std::size_t c = begin; c < end; ++c) {
            if (river[c] == 0 || area[c] < floor_least_area_m2) {
                continue;
            }
            const double own = river_width_m(discharge[c]);
            const double depth = channel_depth_m(floor_bankfull_factor * discharge[c]);
            const double before = old_width.empty() ? 0.0 : old_width[c];
            const double now = (h_up[c] - bed[c]) / law.dt_yr;
            cut[c] = before > 0.0 ? keep * old_cut[c] + (1.0 - keep) * now : now;
            const double w = std::max(before, own);
            const double d = w / 2.0 + floor_wall_distance_m;
            const double rise = wall_rise_m(h, Link(routing, c), bed[c], d);
            const double wall = std::max(depth, rise * (w / 2.0) / d);
            const bool hard =
                !ground.geology.uniform() &&
                is_hard_rock(rock_k_factor_at(ground.bedrock, ground.geology, c)) &&
                ground.sediment.values()[c] < wall;
            const double q_l = (hard ? law.floors.hard_rate_per_yr
                                     : law.floors.soft_rate_per_yr) *
                               area[c];
            const double belt = law.floors.belt_depths * depth;
            const double settled = settled_extra_m(q_l, belt, cut[c]);
            width[c] =
                own + approach_extra_m(w - own, settled, law.dt_yr, q_l, belt, wall);
        }
    });
    for (std::size_t f = 0; f < floors.owner.size(); ++f) {
        const std::uint32_t owner = floors.owner[f];
        if (owner != FloorCells::none) {
            width[f] = width[owner];
            cut[f] = cut[owner];
        }
    }
    detail::each_cell(old_width.size(), [&](std::size_t c) {
        if (fill.lake_depth.values()[c] > 0.0) {
            width[c] = old_width[c];
            cut[c] = old_cut[c];
        }
    });
    return out;
}

}  // namespace lm
