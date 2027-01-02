#pragma once

#include <algorithm>

#include "detail/map_texels.hpp"

// Whether two maps' texels are equal in every array and number.
inline bool same_texels(const lm::MapTexels& a, const lm::MapTexels& b) {
    const auto same_field = [](const auto& one, const auto& other) {
        return one.nx() == other.nx() && one.ny() == other.ny() &&
               std::ranges::equal(one.values(), other.values());
    };
    return a.extent.nx == b.extent.nx && a.extent.ny == b.extent.ny &&
           a.extent.dx == b.extent.dx && a.extent.origin_x == b.extent.origin_x &&
           a.extent.origin_y == b.extent.origin_y && a.heights.min_m == b.heights.min_m &&
           a.heights.max_m == b.heights.max_m && a.area_max_m2 == b.area_max_m2 &&
           a.discharge_per_m2 == b.discharge_per_m2 && a.sea_level_m == b.sea_level_m &&
           a.colours_from_m == b.colours_from_m && a.elevation == b.elevation &&
           a.water == b.water && a.area == b.area && same_field(a.links, b.links) &&
           same_field(a.nearby, b.nearby) && a.uplift == b.uplift && a.sediment == b.sediment &&
           a.hardness == b.hardness && a.gravel == b.gravel && a.same_uplift == b.same_uplift;
}
