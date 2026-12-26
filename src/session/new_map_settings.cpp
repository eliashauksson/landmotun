#include "session/new_map_settings.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace lm {

namespace {

constexpr double m_per_km = 1000.0;
constexpr double mm_per_m = 1000.0;

constexpr std::array main_numbers = {
    NumberSetting{"terrain", "relief_m", "Land", "m",
                  [](Config& c) -> double& { return c.terrain.relief_m; },
                  SliderRange{0.0, 5000.0, false}},
    NumberSetting{"terrain", "base_wavelength_m", "Land", "km",
                  [](Config& c) -> double& { return c.terrain.base_wavelength_m; },
                  SliderRange{2.0, 200.0, true, false}, m_per_km},
    NumberSetting{"map", "width_m", "Size", "km",
                  [](Config& c) -> double& { return c.map.width_m; },
                  SliderRange{1.0, 1000.0, true, false}, m_per_km},
    NumberSetting{"geology", "hard_fraction", "Rock", "%",
                  [](Config& c) -> double& { return c.geology.hard_fraction; },
                  SliderRange{0.0, 100.0, false}, 1.0, 100.0},
    NumberSetting{"uplift", "rate_m_per_yr", "At the start (can be changed later)", "mm/yr",
                  [](Config& c) -> double& { return c.uplift.rate_m_per_yr; }, {}, 1.0,
                  mm_per_m},
    NumberSetting{"climate", "rain_m_per_yr", "At the start (can be changed later)", "m/yr",
                  [](Config& c) -> double& { return c.climate.rain_m_per_yr; }},
};

constexpr std::array more_numbers = {
    NumberSetting{"terrain", "lacunarity", "Land", "",
                  [](Config& c) -> double& { return c.terrain.lacunarity; }},
    NumberSetting{"terrain", "gain", "Land", "",
                  [](Config& c) -> double& { return c.terrain.gain; }},
    NumberSetting{"geology", "layer_thickness_m", "Rock", "m",
                  [](Config& c) -> double& { return c.geology.layer_thickness_m; }},
    NumberSetting{"geology", "hard_k_factor", "Rock", "x soft",
                  [](Config& c) -> double& { return c.geology.hard_k_factor; }},
    NumberSetting{"geology", "dip_deg", "Rock", "\u00b0",
                  [](Config& c) -> double& { return c.geology.dip_deg; }},
    NumberSetting{"geology", "dip_direction_deg", "Rock", "\u00b0",
                  [](Config& c) -> double& { return c.geology.dip_direction_deg; }},
    NumberSetting{"geology", "fold_amplitude_m", "Rock", "m",
                  [](Config& c) -> double& { return c.geology.fold_amplitude_m; }},
    NumberSetting{"geology", "fold_wavelength_m", "Rock", "km",
                  [](Config& c) -> double& { return c.geology.fold_wavelength_m; }, {},
                  m_per_km},
    NumberSetting{"sea", "fall_m", "Sea", "m",
                  [](Config& c) -> double& { return c.sea.fall_m; }},
    NumberSetting{"sea", "fall_yr", "Sea", "yr",
                  [](Config& c) -> double& { return c.sea.fall_yr; }},
    NumberSetting{"sea", "rise_yr", "Sea", "yr",
                  [](Config& c) -> double& { return c.sea.rise_yr; }},
    NumberSetting{"sea", "high_yr", "Sea", "yr",
                  [](Config& c) -> double& { return c.sea.high_yr; }},
    NumberSetting{"uplift", "fade_inland_m", "Where the land rises", "km",
                  [](Config& c) -> double& { return c.uplift.fade_inland_m; }, {}, m_per_km},
    NumberSetting{"uplift", "fade_offshore_m", "Where the land rises", "km",
                  [](Config& c) -> double& { return c.uplift.fade_offshore_m; }, {}, m_per_km},
    NumberSetting{"uplift", "sinking_share", "Where the land rises", "%",
                  [](Config& c) -> double& { return c.uplift.sinking_share; }, {}, 1.0, 100.0},
    NumberSetting{"uplift", "smoothing_m", "Where the land rises", "km",
                  [](Config& c) -> double& { return c.uplift.smoothing_m; }, {}, m_per_km},
    NumberSetting{"uplift", "full_rise_height_m", "Where the land rises", "m",
                  [](Config& c) -> double& { return c.uplift.full_rise_height_m; }},
    NumberSetting{"uplift", "full_sinking_depth_m", "Where the land rises", "m",
                  [](Config& c) -> double& { return c.uplift.full_sinking_depth_m; }},
};

constexpr std::array whole_numbers = {
    WholeSetting{"terrain", "seed", [](const Config& c) { return c.terrain.seed; },
                 [](Config& c, std::uint64_t value) { c.terrain.seed = value; }},
    WholeSetting{"terrain", "octaves",
                 [](const Config& c) { return static_cast<std::uint64_t>(c.terrain.octaves); },
                 [](Config& c, std::uint64_t value) {
                     c.terrain.octaves = static_cast<int>(value);
                 }},
    WholeSetting{"map", "nx",
                 [](const Config& c) { return static_cast<std::uint64_t>(c.map.nx); },
                 [](Config& c, std::uint64_t value) { c.map.nx = static_cast<int>(value); }},
    WholeSetting{"map", "ny",
                 [](const Config& c) { return static_cast<std::uint64_t>(c.map.ny); },
                 [](Config& c, std::uint64_t value) { c.map.ny = static_cast<int>(value); }},
};

constexpr std::array edges = {EdgeSetting{"west", &BoundaryConfig::west},
                              EdgeSetting{"east", &BoundaryConfig::east},
                              EdgeSetting{"south", &BoundaryConfig::south},
                              EdgeSetting{"north", &BoundaryConfig::north}};

}  // namespace

std::span<const NumberSetting> new_map_main_numbers() { return main_numbers; }

std::span<const NumberSetting> new_map_more_numbers() { return more_numbers; }

std::span<const WholeSetting> new_map_whole_numbers() { return whole_numbers; }

std::span<const EdgeSetting> new_map_edges() { return edges; }

IntegerRange whole_range(const WholeSetting& setting) {
    return allowed_range<IntegerRange>(setting.section, setting.key);
}

Config with_new_map(const Config& base, const Config& from) {
    Config config = base;
    config.map = from.map;
    config.terrain = from.terrain;
    config.boundary = from.boundary;
    config.climate = from.climate;
    config.uplift = from.uplift;
    config.sea = from.sea;
    config.geology = from.geology;
    return config;
}

std::optional<std::string> new_map_refusal(const NumberSetting& setting, Config config) {
    config.boundary = {EdgeKind::outlet, EdgeKind::outlet, EdgeKind::outlet, EdgeKind::outlet};
    return refusal(setting, config);
}

MapConfig with_cells(MapConfig map, int longer) {
    const double part = static_cast<double>(longer) / std::max(map.nx, map.ny);
    const auto side = [part](int cells) {
        return std::max(2, static_cast<int>(std::lround(part * cells)));
    };
    map.nx = side(map.nx);
    map.ny = side(map.ny);
    return map;
}

}  // namespace lm
