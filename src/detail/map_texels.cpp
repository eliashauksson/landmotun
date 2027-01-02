#include "detail/map_texels.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <functional>
#include <stdexcept>

#include "core/parallel.hpp"
#include "core/river_lines.hpp"
#include "sim/geology.hpp"
#include "sim/hillshade.hpp"

namespace lm {
namespace {

// Sets texels[k] = value(k) for every texel of a vector or span, on any threads
// (core/parallel.hpp).
template <typename Texels, typename Value>
void set_texels(Texels&& texels, Value value) {
    parallel_for(texels.size(), cells_per_task, [&](std::size_t begin, std::size_t end) {
        for (std::size_t k = begin; k < end; ++k) {
            texels[k] = value(k);
        }
    });
}

float finite_float(double v) {
    const float texel = static_cast<float>(v);
    if (!std::isfinite(texel)) {
        throw std::invalid_argument("map_texels: value is not finite as a float");
    }
    return texel;
}

// The field as floats for the GPU, row j = 0 (south) first.
std::vector<float> float_texels(const Field2D<double>& field) {
    const auto values = field.values();
    std::vector<float> texels(field.size());
    set_texels(texels, [&](std::size_t k) { return finite_float(values[k]); });
    return texels;
}

// 1 on hard rock (a k factor below 1), else 0: decided on the doubles, since a
// factor just below 1 rounds to 1 as a float.
std::vector<float> hardness_texels(const Field2D<double>& k_factor) {
    const auto values = k_factor.values();
    std::vector<float> texels(k_factor.size());
    set_texels(texels, [&](std::size_t k) { return is_hard_rock(values[k]) ? 1.0f : 0.0f; });
    return texels;
}

// Each cell's water value (core/view3d.hpp, drawn_water, SHALLOW LAKES), as floats. A
// lake is never so shallow that its depth rounds to 0 as a float: a depth is a
// difference of two heights, far above the smallest float.
std::vector<float> water_texels(const DepressionFill& fill) {
    const auto depth = fill.lake_depth.values();
    const auto sea = fill.sea.values();
    std::vector<float> texels(fill.lake_depth.size());
    set_texels(texels, [&](std::size_t k) {
        return finite_float(drawn_water(depth[k], sea[k] != 0));
    });
    return texels;
}

// Each cell's link byte (core/river_lines.hpp, RIVERS).
Field2D<std::uint8_t> link_bytes(const DepressionFill& fill,
                                 const Field2D<std::uint32_t>& receiver) {
    const auto depth = fill.lake_depth.values();
    const auto sea = fill.sea.values();
    const auto to = receiver.values();
    const auto width = static_cast<std::size_t>(receiver.nx());
    const auto water = [&](std::size_t k) { return drawn_water(depth[k], sea[k] != 0); };
    Field2D<std::uint8_t> links(receiver.nx(), receiver.ny(), receiver.dx());
    set_texels(links.values(), [&](std::size_t k) {
        const std::size_t r = to[k];
        if (r >= to.size()) {
            throw std::invalid_argument("map_texels: a receiver is outside the grid");
        }
        return river_link_byte(
            static_cast<int>(r % width) - static_cast<int>(k % width),
            static_cast<int>(r / width) - static_cast<int>(k / width), water(k), water(r));
    });
    return links;
}

// Each cell's share of the gravel tint in 255ths, 0 everywhere without a field.
std::vector<std::uint8_t> gravel_texels(const Field2D<double>& gravel, std::size_t cells) {
    std::vector<std::uint8_t> texels(cells);
    if (!gravel.empty()) {
        const auto values = gravel.values();
        set_texels(texels, [&](std::size_t k) {
            return static_cast<std::uint8_t>(
                std::lround(255.0f * std::clamp(finite_float(values[k]), 0.0f, 1.0f)));
        });
    }
    return texels;
}

}  // namespace

MapTexels map_texels(const Field2D<double>& z, const DepressionFill& fill,
                     const Field2D<double>& drainage_area_m2,
                     const Field2D<std::uint32_t>& receiver,
                     const Field2D<double>& uplift_factor, const Field2D<double>& sediment,
                     const Field2D<double>& k_factor, double discharge_per_m2,
                     const Field2D<double>& gravel, double colours_from_m) {
    if (z.empty()) {
        throw std::invalid_argument("map_texels: field is empty");
    }
    if (!(std::isfinite(discharge_per_m2) && discharge_per_m2 >= 0.0)) {
        throw std::invalid_argument("map_texels: the discharge must be finite and >= 0");
    }
    if (!std::isfinite(colours_from_m)) {
        throw std::invalid_argument("map_texels: the colours must start at a finite height");
    }
    const auto same_size = [&z](const auto& field) {
        return field.nx() == z.nx() && field.ny() == z.ny();
    };
    if (!(same_size(fill.lake_depth) && same_size(fill.sea) && same_size(drainage_area_m2) &&
          same_size(receiver) && same_size(sediment) &&
          (uplift_factor.empty() || same_size(uplift_factor)) &&
          (k_factor.empty() || same_size(k_factor)) &&
          (gravel.empty() || same_size(gravel)))) {
        throw std::invalid_argument(
            "map_texels: the water, drainage, uplift, sediment, hardness or gravel map is on "
            "a different grid");
    }
    MapTexels texels;
    texels.extent = map_extent(z);
    texels.discharge_per_m2 = discharge_per_m2;
    texels.sea_level_m = fill.sea_level_m;
    texels.colours_from_m = colours_from_m;
    // Each array is cleared by one thread before it is filled, so some are made side by side.
    const std::array<std::function<void()>, 4> parts{
        [&] {
            texels.heights = height_range(z);
            texels.elevation = float_texels(z);
        },
        [&] {
            texels.area_max_m2 = *std::ranges::max_element(drainage_area_m2.values());
            texels.area = float_texels(drainage_area_m2);
        },
        [&] {
            texels.water = water_texels(fill);
            texels.links = link_bytes(fill, receiver);
            texels.nearby = nearby_river_areas(texels.links, drainage_area_m2);
        },
        [&] {
            texels.uplift = float_texels(uplift_factor);
            texels.sediment = float_texels(sediment);
            texels.hardness = hardness_texels(k_factor);
            texels.gravel = gravel_texels(gravel, z.size());
        }};
    parallel_for(parts.size(), 1, [&](std::size_t begin, std::size_t end) {
        for (std::size_t k = begin; k < end; ++k) {
            parts[k]();
        }
    });
    return texels;
}

}  // namespace lm
