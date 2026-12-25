#include "session/process_settings.hpp"

#include <algorithm>
#include <array>

namespace lm {

namespace {

constexpr double m2_per_km2 = 1e6;

constexpr std::array table = {
    NumberSetting{"erosion", "k", "Rivers", "/yr",
                  [](Config& c) -> double& { return c.erosion.k; },
                  SliderRange{1e-6, 1e-4, true}},
    NumberSetting{"erosion", "k_sediment", "Rivers", "/yr",
                  [](Config& c) -> double& { return c.erosion.k_sediment; }},
    NumberSetting{"erosion", "m", "Rivers", "",
                  [](Config& c) -> double& { return c.erosion.m; }},
    NumberSetting{"erosion", "n", "Rivers", "",
                  [](Config& c) -> double& { return c.erosion.n; }},
    NumberSetting{"erosion", "g", "Rivers", "",
                  [](Config& c) -> double& { return c.erosion.g; }},
    NumberSetting{"erosion", "g_sediment", "Rivers", "",
                  [](Config& c) -> double& { return c.erosion.g_sediment; }},
    NumberSetting{"erosion", "gravel_scale_m", "Rivers", "m",
                  [](Config& c) -> double& { return c.erosion.gravel_scale_m; }},
    NumberSetting{"erosion", "channel_area_m2", "Rivers", "km\u00b2",
                  [](Config& c) -> double& { return c.erosion.channel_area_m2; },
                  {}, m2_per_km2},

    NumberSetting{"valley_floors", "soft_rate_per_yr", "Valley floors", "/yr",
                  [](Config& c) -> double& { return c.floors.soft_rate_per_yr; },
                  SliderRange{1e-11, 1e-9, true}},
    NumberSetting{"valley_floors", "hard_rate_per_yr", "Valley floors", "/yr",
                  [](Config& c) -> double& { return c.floors.hard_rate_per_yr; }},
    NumberSetting{"valley_floors", "belt_depths", "Valley floors", "",
                  [](Config& c) -> double& { return c.floors.belt_depths; }},

    NumberSetting{"hillslope", "diffusivity_m2_per_yr", "Hillsides", "m\u00b2/yr",
                  [](Config& c) -> double& { return c.hillslope.diffusivity_m2_per_yr; },
                  SliderRange{0.001, 10.0, true}},

    NumberSetting{"landslides", "sediment_slope", "Landslides", "",
                  [](Config& c) -> double& { return c.landslides.sediment_slope; },
                  SliderRange{0.1, 10.0, true}, 1.0, 1.0, true, "off"},
    NumberSetting{"landslides", "soft_rock_slope", "Landslides", "",
                  [](Config& c) -> double& { return c.landslides.soft_rock_slope; },
                  {}, 1.0, 1.0, true},
    NumberSetting{"landslides", "hard_rock_slope", "Landslides", "",
                  [](Config& c) -> double& { return c.landslides.hard_rock_slope; },
                  {}, 1.0, 1.0, true},

    NumberSetting{"delta", "kept_share", "Deltas", "%",
                  [](Config& c) -> double& { return c.delta.kept_share; },
                  SliderRange{0.0, 100.0, false}, 1.0, 100.0},
    NumberSetting{"delta", "topset_slope", "Deltas", "",
                  [](Config& c) -> double& { return c.delta.topset_slope; }},
    NumberSetting{"delta", "foreset_slope", "Deltas", "",
                  [](Config& c) -> double& { return c.delta.foreset_slope; }},
    NumberSetting{"delta", "roughness", "Deltas", "",
                  [](Config& c) -> double& { return c.delta.roughness; }},
    NumberSetting{"delta", "lake_topset_slope", "Deltas", "",
                  [](Config& c) -> double& { return c.delta.lake_topset_slope; }},
};

}  // namespace

std::span<const NumberSetting> process_settings() {
    return table;
}

const NumberSetting* find_process_setting(std::string_view section, std::string_view key) {
    const auto at = std::ranges::find_if(table, [&](const NumberSetting& setting) {
        return setting.section == section && setting.key == key;
    });
    return at == table.end() ? nullptr : &*at;
}

Config with_processes(const Config& base, const Config& from) {
    Config config = base;
    config.erosion = from.erosion;
    config.floors = from.floors;
    config.hillslope = from.hillslope;
    config.landslides = from.landslides;
    config.delta = from.delta;
    return config;
}

}  // namespace lm
