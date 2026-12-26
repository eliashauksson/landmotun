#include "session/sea_text.hpp"

#include <algorithm>
#include <cmath>

#include "core/number_text.hpp"

namespace lm {

namespace {

SeaText text_of(double level_m, SeaMoment moment) {
    return {.level = "sea " + grouped_text(std::round(level_m)) + " m",
            .part = std::string(sea_part_name(moment.part)) + ", " +
                    grouped_text(std::round(moment.left_yr)) + " yr left"};
}

}  // namespace

SeaText sea_text(const MapData& map) {
    return text_of(map.water->fill.sea_level_m, sea_moment_at(map.world.sea, map.world.time_s));
}

SeaText widest_sea_text(const SeaCurve& curve) {
    return text_of(lowest_sea_level(curve),
                   {.part = SeaPart::falling,  // the longest word
                    .left_yr = std::max({curve.fall_yr, curve.rise_yr, curve.high_yr})});
}

}  // namespace lm
