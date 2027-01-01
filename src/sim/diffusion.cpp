#include "sim/diffusion.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

#include "core/ledger.hpp"
#include "core/parallel.hpp"
#include "sim/cell_loops.hpp"
#include "sim/fixed_cells.hpp"

namespace lm {

std::int64_t diffusion_substeps(double d_dt_m2, double dx_m) {
    if (!(std::isfinite(d_dt_m2) && d_dt_m2 >= 0.0)) {
        throw std::invalid_argument("diffusion: D * dt must be finite and at least 0");
    }
    if (!(std::isfinite(dx_m) && dx_m > 0.0)) {
        throw std::invalid_argument("diffusion: the cell size must be finite and positive");
    }
    const double needed = std::ceil(4.0 * (d_dt_m2 / (dx_m * dx_m)));
    if (!(needed <= static_cast<double>(max_diffusion_substeps))) {
        throw std::invalid_argument(
            "diffusion: one step would need more than " + std::to_string(max_diffusion_substeps) +
            " substeps (the diffusivity or the step is too large for the cell size)");
    }
    return std::max<std::int64_t>(1, static_cast<std::int64_t>(needed));
}

namespace {

// The cells beside c in the order of their fluxes: west, east, south, north.
template <class Visit>
void for_sides(std::size_t c, std::size_t width, std::size_t cells, Visit visit) {
    const std::size_t i = c % width;
    if (i > 0) {
        visit(c - 1);
    }
    if (i + 1 < width) {
        visit(c + 1);
    }
    if (c >= width) {
        visit(c - width);
    }
    if (c + width < cells) {
        visit(c + width);
    }
}

}  // namespace

CreepEdge::CreepEdge(const DepressionFill& fill, std::span<const std::uint8_t> river) {
    const std::size_t cells = fill.filled.size();
    const auto width = static_cast<std::size_t>(fill.filled.nx());
    if (!river.empty() && river.size() != cells) {
        throw std::invalid_argument("creep edge: the river cells are on a different grid");
    }
    if (cells == 0) {
        return;
    }
    const auto fixed = [&](std::size_t c) {
        return fill.holds_level(c) || (!river.empty() && river[c] != 0);
    };
    const std::size_t part_cells = rows_per_part * width;
    parts.resize((cells + part_cells - 1) / part_cells);
    parallel_for(cells, part_cells, [&](std::size_t begin, std::size_t end) {
        std::size_t contacts = 0;
        for (std::size_t c = begin; c < end; ++c) {
            if (!fixed(c)) {
                for_sides(c, width, cells, [&](std::size_t nb) { contacts += fixed(nb); });
            }
        }
        parts[begin / part_cells].flux.reserve(contacts);
    });
}

DiffusionReport diffuse_hillslope(Field2D<double>& ground, const DepressionFill& fill,
                                  double d_dt_m2, std::vector<double>& old,
                                  LakeGroups* lakes, RiverMouths* mouths,
                                  HandOver* hand_over, CreepEdge* edge) {
    const auto same_grid = [&ground](const auto& field) {
        return field.nx() == ground.nx() && field.ny() == ground.ny();
    };
    if (!(same_grid(fill.filled) && same_grid(fill.lake_depth) && same_grid(fill.base_level))) {
        throw std::invalid_argument("diffuse_hillslope: the layers are on different grids");
    }
    DiffusionReport report;
    const double dx = ground.dx();
    report.substeps = diffusion_substeps(d_dt_m2, dx);
    const double r = (d_dt_m2 / (dx * dx)) / static_cast<double>(report.substeps);

    const auto width = static_cast<std::size_t>(ground.nx());
    const auto height = static_cast<std::size_t>(ground.ny());
    const auto heights = ground.values();
    const auto filled = fill.filled.values();
    if (lakes && !lakes->empty() && lakes->slot.size() != heights.size()) {
        throw std::invalid_argument("diffuse_hillslope: the lakes are on a different grid");
    }
    if (hand_over && !hand_over->fits(heights.size())) {
        throw std::invalid_argument("diffuse_hillslope: the river cells are on a different grid");
    }
    std::optional<CreepEdge> own_edge;
    if (!edge) {
        edge = &own_edge.emplace(fill,
                                 hand_over ? hand_over->river : std::span<const std::uint8_t>());
    }
    constexpr std::size_t rows_per_part = CreepEdge::rows_per_part;
    if (edge->parts.size() != (height + rows_per_part - 1) / rows_per_part) {
        throw std::invalid_argument("diffuse_hillslope: the edge is that of a different grid");
    }
    const auto is_river = [hand_over](std::size_t c) {
        return hand_over && hand_over->is_river(c);
    };

    CompensatedSum in_m;
    CompensatedSum out_m;
    CompensatedSum handed_m;
    CompensatedSum rounding_m;
    old.resize(heights.size());
    for (std::int64_t substep = 0; substep < report.substeps; ++substep) {
        detail::each_cell(heights.size(), [&](std::size_t c) { old[c] = heights[c]; });
        parallel_for(height, rows_per_part, [&](std::size_t row_begin, std::size_t row_end) {
            CreepEdge::Part& part = edge->parts[row_begin / rows_per_part];
            part.flux.clear();
            CompensatedSum part_rounding_m;
            for (std::size_t j = row_begin; j < row_end; ++j) {
                for (std::size_t i = 0; i < width; ++i) {
                    const std::size_t c = j * width + i;
                    if (fill.holds_level(c) || is_river(c)) {
                        continue;
                    }
                    const double z = old[c];
                    const auto flux = [&](std::size_t nb) {
                        const bool river = is_river(nb);
                        if (!river && !fill.holds_level(nb)) {
                            return r * (old[nb] - z);
                        }
                        const double f = r * ((river ? old[nb] : filled[nb]) - z);
                        if (river && f > 0.0) {
                            return 0.0;  // no creep leaves a river cell
                        }
                        if (f != 0.0) {
                            part.flux.emplace_back(nb, f);
                        }
                        return f;
                    };
                    const double west = i > 0 ? flux(c - 1) : 0.0;
                    const double east = i + 1 < width ? flux(c + 1) : 0.0;
                    const double south = j > 0 ? flux(c - width) : 0.0;
                    const double north = j + 1 < height ? flux(c + width) : 0.0;
                    const double along_x = west + east;
                    const double along_y = south + north;
                    const double net = along_x + along_y;
                    heights[c] = z + net;
                    for (const double rounded : {along_x, along_y, net, heights[c]}) {
                        part_rounding_m.add(half_spacing(rounded));
                    }
                }
            }
            part.rounding_m = part_rounding_m;
        });
        // In the cells' order, as what a lake, a river or a mouth gets moves rock.
        for (const CreepEdge::Part& part : edge->parts) {
            for (const auto& [fixed, f] : part.flux) {
                if (f > 0.0) {
                    in_m.add(f);
                    continue;
                }
                const auto where =
                    detail::give_to_fixed_cell(fill, fixed, -f, lakes, mouths, hand_over);
                if (where == detail::GivenTo::out) {
                    out_m.add(-f);
                } else if (where == detail::GivenTo::river) {
                    handed_m.add(-f);
                }
            }
            rounding_m.add(part.rounding_m);
        }
    }
    const double dx2 = dx * dx;
    report.in_m3 = in_m.value() * dx2;
    report.out_m3 = out_m.value() * dx2;
    report.handed_m3 = handed_m.value() * dx2;
    report.rounding_m3 = rounding_m.value() * dx2;
    return report;
}

}  // namespace lm
