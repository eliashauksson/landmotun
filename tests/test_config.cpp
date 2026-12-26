#include <cstdint>
#include <filesystem>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_exception.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include "io/config.hpp"

using Catch::Matchers::ContainsSubstring;
using Catch::Matchers::Message;
using lm::Config;
using lm::ConfigError;

namespace {

namespace fs = std::filesystem;

// Line numbers in the tests below refer to this text.
const std::string base_text =
    "[map]\n"                      // 1
    "width_m = 2000.0\n"           // 2
    "nx = 20\n"                    // 3
    "ny = 10\n"                    // 4
    "\n"                           // 5
    "[terrain]\n"                  // 6
    "seed = 42\n"                  // 7
    "base_wavelength_m = 800.0\n"  // 8
    "relief_m = 100.0\n"           // 9
    "octaves = 4\n"                // 10
    "lacunarity = 2.0\n"           // 11
    "gain = 0.5\n"                 // 12
    "\n"                           // 13
    "[boundary]\n"                 // 14
    "west = \"outlet\"\n"          // 15
    "east = \"closed\"\n"          // 16
    "south = \"closed\"\n"         // 17
    "north = \"outlet\"\n"         // 18
    "\n"                           // 19
    "[climate]\n"                  // 20
    "rain_m_per_yr = 1.5\n"        // 21
    "\n"                           // 22
    "[time]\n"                     // 23
    "dt_yr = 250.0\n"              // 24
    "\n"                           // 25
    "[uplift]\n"                   // 26
    "rate_m_per_yr = 0.002\n"     // 27
    "fade_inland_m = 300.0\n"     // 28
    "fade_offshore_m = 700.0\n"   // 29
    "sinking_share = 0.25\n"      // 30
    "smoothing_m = 450.0\n"       // 31
    "full_rise_height_m = 80.0\n"    // 32
    "full_sinking_depth_m = 90.0\n"  // 33
    "\n"                           // 34
    "[sea]\n"                      // 35
    "fall_m = 110.0\n"             // 36
    "fall_yr = 70000.0\n"          // 37
    "rise_yr = 20000.0\n"          // 38
    "high_yr = 5000.0\n"           // 39
    "\n"                           // 40
    "[erosion]\n"                  // 41
    "k = 1e-5\n"                   // 42
    "m = 0.5\n"                   // 43
    "n = 1.5\n"                    // 44
    "g = 0.25\n"                   // 45
    "k_sediment = 3e-5\n"          // 46
    "g_sediment = 0.75\n"          // 47
    "channel_area_m2 = 60000.0\n"  // 48
    "gravel_scale_m = 1.5\n"       // 49
    "\n"                           // 50
    "[valley_floors]\n"            // 51
    "soft_rate_per_yr = 4e-10\n"   // 52
    "hard_rate_per_yr = 2e-10\n"   // 53
    "belt_depths = 300.0\n"        // 54
    "\n"                           // 55
    "[hillslope]\n"                // 56
    "diffusivity_m2_per_yr = 0.02\n"   // 57
    "\n"                           // 58
    "[delta]\n"                    // 59
    "topset_slope = 0.002\n"       // 60
    "foreset_slope = 0.2\n"        // 61
    "roughness = 4.0\n"            // 62
    "kept_share = 0.75\n"          // 63
    "lake_topset_slope = 0.005\n"  // 64
    "\n"                           // 65
    "[landslides]\n"               // 66
    "sediment_slope = 0.5\n"       // 67
    "soft_rock_slope = 0.75\n"     // 68
    "hard_rock_slope = 1.25\n"     // 69
    "\n"                           // 70
    "[geology]\n"                  // 71
    "layer_thickness_m = 50.0\n"   // 72
    "hard_fraction = 0.25\n"       // 73
    "hard_k_factor = 0.2\n"        // 74
    "dip_deg = 4.0\n"              // 75
    "dip_direction_deg = 120.0\n"  // 76
    "fold_amplitude_m = 30.0\n"    // 77
    "fold_wavelength_m = 900.0\n";  // 78

// What a config saved before S34 is read as: the fallback's geology without hard
// layers.
lm::GeologyConfig without_hard_layers(lm::GeologyConfig geology) {
    geology.hard_fraction = 0.0;
    return geology;
}

// base_text with `from` (which must occur) replaced by `to`.
std::string edited(std::string_view from, std::string_view to) {
    std::string text = base_text;
    const auto pos = text.find(from);
    REQUIRE(pos != std::string::npos);
    text.replace(pos, from.size(), to);
    return text;
}

ConfigError error_of(const std::string& text) {
    try {
        lm::parse_config(text, "c.toml");
    } catch (const ConfigError& e) {
        return e;
    }
    FAIL("parse_config accepted:\n" << text);
    throw std::logic_error("unreachable");
}

void check_error(const std::string& text, int line, const std::string& message) {
    CAPTURE(text);
    const ConfigError e = error_of(text);
    CHECK(e.line() == line);
    CHECK(e.source() == "c.toml");
    CHECK_THAT(e.what(), ContainsSubstring(message));
}

}  // namespace

TEST_CASE("config: all values are read into the right fields", "[config]") {
    const Config c = lm::parse_config(base_text, "c.toml");
    CHECK(c.map.width_m == 2000.0);
    CHECK(c.map.nx == 20);
    CHECK(c.map.ny == 10);
    CHECK(c.map.dx_m() == 100.0);
    CHECK(c.terrain.seed == 42);
    CHECK(c.terrain.base_wavelength_m == 800.0);
    CHECK(c.terrain.relief_m == 100.0);
    CHECK(c.terrain.octaves == 4);
    CHECK(c.terrain.lacunarity == 2.0);
    CHECK(c.terrain.gain == 0.5);
    CHECK(c.boundary == lm::BoundaryConfig{lm::EdgeKind::outlet, lm::EdgeKind::closed,
                                           lm::EdgeKind::closed, lm::EdgeKind::outlet});
    CHECK(c.climate.rain_m_per_yr == 1.5);
    CHECK(c.time.dt_yr == 250.0);
    CHECK(c.uplift.rate_m_per_yr == 0.002);
    CHECK(c.uplift.fade_inland_m == 300.0);
    CHECK(c.uplift.fade_offshore_m == 700.0);
    CHECK(c.uplift.sinking_share == 0.25);
    CHECK(c.uplift.smoothing_m == 450.0);
    CHECK(c.uplift.full_rise_height_m == 80.0);
    CHECK(c.uplift.full_sinking_depth_m == 90.0);
    CHECK(c.sea == lm::SeaCurve{110.0, 70000.0, 20000.0, 5000.0});
    CHECK(c.erosion == lm::ErosionConfig{1e-5, 0.5, 1.5, 0.25, 3e-5, 0.75, 60000.0, 1.5});
    CHECK(c.floors == lm::ValleyFloorConfig{4e-10, 2e-10, 300.0});
    CHECK(c.hillslope == lm::HillslopeConfig{0.02});
    CHECK(c.delta == lm::DeltaConfig{0.002, 0.2, 4.0, 0.75, 0.005});
    CHECK(c.geology == lm::GeologyConfig{50.0, 0.25, 0.2, 4.0, 120.0, 30.0, 900.0});
}

TEST_CASE("config: the shipped default.toml loads", "[config]") {
    const Config c = lm::load_config(fs::path(LM_SOURCE_DIR) / "configs" / "default.toml");
    CHECK(c.map.width_m == 51200.0);
    CHECK(c.map.nx == 512);
    CHECK(c.map.ny == 512);
    CHECK(c.map.dx_m() == 100.0);
    CHECK(c.terrain.seed == 1);
    CHECK(c.terrain.base_wavelength_m == 25600.0);
    CHECK(c.terrain.relief_m == 1500.0);
    CHECK(c.terrain.octaves == 8);
    CHECK(c.terrain.lacunarity == 2.0);
    CHECK(c.terrain.gain == 0.5);
    CHECK(c.boundary == lm::BoundaryConfig{lm::EdgeKind::outlet, lm::EdgeKind::outlet,
                                           lm::EdgeKind::outlet, lm::EdgeKind::outlet});
    CHECK(c.climate.rain_m_per_yr == 1.0);
    CHECK(c.time.dt_yr == 1000.0);
    CHECK(c.uplift.rate_m_per_yr == 0.001);
    CHECK(c.uplift.fade_inland_m == 2000.0);
    CHECK(c.uplift.fade_offshore_m == 5000.0);
    CHECK(c.uplift.sinking_share == 0.0);  // nothing sinks
    CHECK(c.uplift.smoothing_m == 6000.0);
    CHECK(c.uplift.full_rise_height_m == 100.0);
    CHECK(c.uplift.full_sinking_depth_m == 200.0);
    CHECK(c.sea == lm::SeaCurve{0.0, 80000.0, 10000.0, 10000.0});  // it stays at 0
    CHECK(c.erosion == lm::ErosionConfig{1.5e-5, 0.5, 1.0, 1.0, 3.75e-5, 1.0, 50000.0, 1.0});
    CHECK(c.floors == lm::ValleyFloorConfig{3.0e-10, 1.2e-10, 321.0});
    CHECK(c.hillslope == lm::HillslopeConfig{0.4});
    CHECK(c.delta == lm::DeltaConfig{0.001, 0.05, 3.0, 0.5, 0.001});
    CHECK(c.landslides == lm::LandslideConfig{0.6, 0.8, 1.5});
    CHECK(c.geology == lm::GeologyConfig{100.0, 0.4, 0.5, 3.0, 135.0, 150.0, 15000.0});
}

TEST_CASE("config: table and key order do not matter", "[config]") {
    const Config c = lm::parse_config(
        "[geology]\nfold_wavelength_m = 6\nfold_amplitude_m = 5\ndip_direction_deg = 4\n"
        "dip_deg = 3\nhard_k_factor = 1\nhard_fraction = 0\nlayer_thickness_m = 2\n"
        "[hillslope]\ndiffusivity_m2_per_yr = 4\n"
        "[delta]\nlake_topset_slope = 0.25\nkept_share = 1\nroughness = 7\nforeset_slope = 3\ntopset_slope = 1\n"
        "[landslides]\nhard_rock_slope = 100\nsediment_slope = 1\nsoft_rock_slope = 0\n"
        "[erosion]\nm = 1\ng = 0.5\ngravel_scale_m = 7\nchannel_area_m2 = 5\ng_sediment = 4\nk = 2\nn = 3\nk_sediment = 6\n"
        "[valley_floors]\nbelt_depths = 9\nhard_rate_per_yr = 1e-7\nsoft_rate_per_yr = 1e-6\n"
        "[uplift]\nfull_sinking_depth_m = 12\nrate_m_per_yr = 3\nfade_offshore_m = 9\n"
        "smoothing_m = 10\nfade_inland_m = 8\nfull_rise_height_m = 11\nsinking_share = 1\n"
        "[sea]\nhigh_yr = 16\nfall_yr = 14\nfall_m = 13\nrise_yr = 15\n"
        "[climate]\nrain_m_per_yr = 2\n"
        "[time]\ndt_yr = 7\n"
        "[boundary]\nnorth = \"closed\"\nsouth = \"outlet\"\neast = \"closed\"\n"
        "west = \"closed\"\n"
        "[terrain]\ngain = 1\nlacunarity = 3\noctaves = 1\nrelief_m = 0\n"
        "base_wavelength_m = 5\nseed = 0\n[map]\nny = 2\nnx = 16384\nwidth_m = 51200\n",
        "c.toml");
    // Integers are accepted for the keys that hold a double.
    CHECK(c.map.width_m == 51200.0);
    CHECK(c.map.nx == 16384);
    CHECK(c.map.ny == 2);
    CHECK(c.terrain.seed == 0);
    CHECK(c.terrain.base_wavelength_m == 5.0);
    CHECK(c.terrain.relief_m == 0.0);
    CHECK(c.terrain.octaves == 1);
    CHECK(c.terrain.lacunarity == 3.0);
    CHECK(c.terrain.gain == 1.0);
    CHECK(c.boundary.south == lm::EdgeKind::outlet);
    CHECK(c.boundary.north == lm::EdgeKind::closed);
    CHECK(c.climate.rain_m_per_yr == 2.0);
    CHECK(c.time.dt_yr == 7.0);
    CHECK(c.uplift.rate_m_per_yr == 3.0);
    CHECK(c.uplift.fade_inland_m == 8.0);
    CHECK(c.uplift == lm::UpliftConfig{3.0, 8.0, 9.0, 1.0, 10.0, 11.0, 12.0});
    CHECK(c.sea == lm::SeaCurve{13.0, 14.0, 15.0, 16.0});
    CHECK(c.erosion == lm::ErosionConfig{2.0, 1.0, 3.0, 0.5, 6.0, 4.0, 5.0, 7.0});
    CHECK(c.floors == lm::ValleyFloorConfig{1e-6, 1e-7, 9.0});
    CHECK(c.hillslope == lm::HillslopeConfig{4.0});
    CHECK(c.delta == lm::DeltaConfig{1.0, 3.0, 7.0, 1.0, 0.25});
    CHECK(c.landslides == lm::LandslideConfig{1.0, 0.0, 100.0});
    CHECK(c.geology == lm::GeologyConfig{2.0, 0.0, 1.0, 3.0, 4.0, 5.0, 6.0});
}

TEST_CASE("config: limits that are accepted", "[config]") {
    CHECK(lm::parse_config(edited("seed = 42", "seed = 9223372036854775807"), "c.toml")
              .terrain.seed ==
          static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max()));
    CHECK(lm::parse_config(edited("octaves = 4", "octaves = 32"), "c.toml").terrain.octaves == 32);
    // No rain is allowed.
    CHECK(lm::parse_config(edited("rain_m_per_yr = 1.5", "rain_m_per_yr = 0"), "c.toml")
              .climate.rain_m_per_yr == 0.0);
    // Nor any uplift.
    CHECK(lm::parse_config(edited("rate_m_per_yr = 0.002", "rate_m_per_yr = 0"), "c.toml")
              .uplift.rate_m_per_yr == 0.0);
    // Nothing sinks, or as fast as the land rises; and no smoothing.
    CHECK(lm::parse_config(edited("sinking_share = 0.25", "sinking_share = 0"), "c.toml")
              .uplift.sinking_share == 0.0);
    CHECK(lm::parse_config(edited("sinking_share = 0.25", "sinking_share = 1"), "c.toml")
              .uplift.sinking_share == 1.0);
    CHECK(lm::parse_config(edited("smoothing_m = 450.0", "smoothing_m = 0"), "c.toml")
              .uplift.smoothing_m == 0.0);
    // The sea may stay at 0, and may fall again at once.
    CHECK(lm::parse_config(edited("fall_m = 110.0", "fall_m = 0"), "c.toml").sea.fall_m == 0.0);
    CHECK(lm::parse_config(edited("high_yr = 5000.0", "high_yr = 0"), "c.toml").sea.high_yr ==
          0.0);
    // No erosion is allowed, and the exponent may be 0 or 2.
    CHECK(lm::parse_config(edited("k = 1e-5", "k = 0"), "c.toml").erosion.k == 0.0);
    CHECK(lm::parse_config(edited("m = 0.5", "m = 0"), "c.toml").erosion.m == 0.0);
    CHECK(lm::parse_config(edited("m = 0.5", "m = 2"), "c.toml").erosion.m == 2.0);
    // The slope exponent may be 0.5 or 4, but not 0.
    CHECK(lm::parse_config(edited("n = 1.5", "n = 0.5"), "c.toml").erosion.n == 0.5);
    CHECK(lm::parse_config(edited("n = 1.5", "n = 4"), "c.toml").erosion.n == 4.0);
    // The delta slopes at their limits.
    CHECK(lm::parse_config(edited("topset_slope = 0.002", "topset_slope = 1e-6"), "c.toml")
              .delta.topset_slope == 1e-6);
    CHECK(lm::parse_config(edited("foreset_slope = 0.2", "foreset_slope = 10"), "c.toml")
              .delta.foreset_slope == 10.0);
    CHECK(lm::parse_config(edited("roughness = 4.0", "roughness = 0"), "c.toml")
              .delta.roughness == 0.0);
    CHECK(lm::parse_config(edited("roughness = 4.0", "roughness = 10"), "c.toml")
              .delta.roughness == 10.0);
    CHECK(lm::parse_config(edited("kept_share = 0.75", "kept_share = 0"), "c.toml")
              .delta.kept_share == 0.0);
    CHECK(lm::parse_config(edited("kept_share = 0.75", "kept_share = 1"), "c.toml")
              .delta.kept_share == 1.0);
    // A lake's topset slope may be 0, and one below the deltas' least counts as 0.
    for (const auto& [value, slope, fans] : {std::tuple{"0", 0.0, false}, {"9e-7", 9e-7, false},
                                             {"1e-6", 1e-6, true}, {"1", 1.0, true}}) {
        const lm::DeltaConfig delta =
            lm::parse_config(edited("lake_topset_slope = 0.005",
                                    std::string("lake_topset_slope = ") + value), "c.toml").delta;
        CHECK(delta.lake_topset_slope == slope);
        CHECK(delta.lake_fans() == fans);
    }
    // 2^53, the largest integer accepted for a double.
    CHECK(lm::parse_config(edited("relief_m = 100.0", "relief_m = 9007199254740992"), "c.toml")
              .terrain.relief_m == 9007199254740992.0);
}

TEST_CASE("config: syntax errors come through", "[config]") {
    check_error(edited("nx = 20", "nx = [20]"), 3, "c.toml:3: arrays are not supported");
}

TEST_CASE("config: unknown keys and tables", "[config]") {
    check_error(edited("ny = 10\n", "ny = 10\nnz = 3\n"), 5, "unknown key 'nz' in [map]");
    check_error(base_text + "[watr]\n", 79, "unknown table [watr]");
    check_error("seed = 1\n" + base_text, 1, "unknown key 'seed' before the first [table]");
    // A key in the wrong table.
    check_error(base_text + "nx = 5\n", 79, "unknown key 'nx' in [geology]");
    // Key names are case-sensitive.
    check_error(edited("gain =", "Gain ="), 12, "unknown key 'Gain' in [terrain]");
}

TEST_CASE("config: the first unknown name in file order is reported", "[config]") {
    check_error(edited("nx = 20", "bad = 20") + "[other]\n", 3, "unknown key 'bad'");
}

TEST_CASE("config: a typo is reported as unknown, not as missing", "[config]") {
    check_error(edited("width_m", "widht_m"), 2, "c.toml:2: unknown key 'widht_m' in [map]");
    // Even when an earlier table is missing a key.
    check_error(edited("nx = 20\n", "") + "oops = 1\n", 78, "unknown key 'oops'");
}

TEST_CASE("config: missing keys and tables", "[config]") {
    check_error(edited("ny = 10\n", ""), 1, "missing key 'ny' in [map]");
    check_error(edited("gain = 0.5\n", ""), 6, "missing key 'gain' in [terrain]");
    check_error(base_text.substr(0, base_text.find("[terrain]")), 0,
                "c.toml: missing table [terrain]");
    check_error("", 0, "c.toml: missing table [map]");
    check_error(base_text.substr(0, base_text.find("[boundary]")), 0,
                "c.toml: missing table [boundary]");
    check_error(edited("east = \"closed\"\n", ""), 14, "missing key 'east' in [boundary]");
    check_error(base_text.substr(0, base_text.find("[climate]")), 0,
                "c.toml: missing table [climate]");
    check_error(edited("rain_m_per_yr = 1.5\n", ""), 20,
                "missing key 'rain_m_per_yr' in [climate]");
    check_error(base_text.substr(0, base_text.find("[time]")), 0, "c.toml: missing table [time]");
    check_error(edited("dt_yr = 250.0\n", ""), 23, "missing key 'dt_yr' in [time]");
    check_error(base_text.substr(0, base_text.find("[uplift]")), 0,
                "c.toml: missing table [uplift]");
    check_error(edited("fade_inland_m = 300.0\n", ""), 26, "missing key 'fade_inland_m' in [uplift]");
    check_error(edited("fade_offshore_m = 700.0\n", ""), 26,
                "missing key 'fade_offshore_m' in [uplift]");
    check_error(edited("rate_m_per_yr = 0.002\n", ""), 26,
                "missing key 'rate_m_per_yr' in [uplift]");
    check_error(edited("sinking_share = 0.25\n", ""), 26,
                "missing key 'sinking_share' in [uplift]");
    check_error(edited("smoothing_m = 450.0\n", ""), 26, "missing key 'smoothing_m' in [uplift]");
    check_error(edited("full_rise_height_m = 80.0\n", ""), 26,
                "missing key 'full_rise_height_m' in [uplift]");
    check_error(edited("full_sinking_depth_m = 90.0\n", ""), 26,
                "missing key 'full_sinking_depth_m' in [uplift]");
    check_error(base_text.substr(0, base_text.find("[sea]")), 0, "c.toml: missing table [sea]");
    check_error(edited("fall_m = 110.0\n", ""), 35, "missing key 'fall_m' in [sea]");
    check_error(edited("fall_yr = 70000.0\n", ""), 35, "missing key 'fall_yr' in [sea]");
    check_error(edited("rise_yr = 20000.0\n", ""), 35, "missing key 'rise_yr' in [sea]");
    check_error(edited("high_yr = 5000.0\n", ""), 35, "missing key 'high_yr' in [sea]");
    check_error(base_text.substr(0, base_text.find("[erosion]")), 0,
                "c.toml: missing table [erosion]");
    check_error(edited("k = 1e-5\n", ""), 41, "missing key 'k' in [erosion]");
    check_error(edited("m = 0.5\n", ""), 41, "missing key 'm' in [erosion]");
    check_error(edited("n = 1.5\n", ""), 41, "missing key 'n' in [erosion]");
    check_error(edited("g = 0.25\n", ""), 41, "missing key 'g' in [erosion]");
    check_error(edited("k_sediment = 3e-5\n", ""), 41, "missing key 'k_sediment' in [erosion]");
    check_error(edited("g_sediment = 0.75\n", ""), 41, "missing key 'g_sediment' in [erosion]");
    check_error(edited("k_sediment = 3e-5", "k_sediment = -1"), 46,
                "[erosion] k_sediment must be at least 0");
    check_error(edited("g_sediment = 0.75", "g_sediment = 11"), 47,
                "[erosion] g_sediment must be at least 0");
    check_error(base_text.substr(0, base_text.find("[hillslope]")), 0,
                "c.toml: missing table [hillslope]");
    check_error(edited("channel_area_m2 = 60000.0\n", ""), 41,
                "missing key 'channel_area_m2' in [erosion]");
    check_error(edited("channel_area_m2 = 60000.0", "channel_area_m2 = -1"), 48,
                "[erosion] channel_area_m2 must be at least 0, got -1");
    check_error(edited("gravel_scale_m = 1.5\n", ""), 41,
                "missing key 'gravel_scale_m' in [erosion]");
    for (const char* bad : {"gravel_scale_m = -0.1", "gravel_scale_m = 100.1"}) {
        check_error(edited("gravel_scale_m = 1.5", bad), 49,
                    "[erosion] gravel_scale_m must be at least 0");
    }
    check_error(edited("diffusivity_m2_per_yr = 0.02\n", ""), 56,
                "missing key 'diffusivity_m2_per_yr' in [hillslope]");
    check_error(base_text.substr(0, base_text.find("[delta]")), 0, "c.toml: missing table [delta]");
    check_error(edited("topset_slope = 0.002\n", ""), 59,
                "missing key 'topset_slope' in [delta]");
    check_error(edited("roughness = 4.0\n", ""), 59, "missing key 'roughness' in [delta]");
    check_error(edited("roughness = 4.0", "roughness = -0.1"), 62,
                "[delta] roughness must be at least 0");
    check_error(edited("roughness = 4.0", "roughness = 10.1"), 62,
                "[delta] roughness must be at least 0");
    check_error(edited("kept_share = 0.75\n", ""), 59, "missing key 'kept_share' in [delta]");
    check_error(edited("kept_share = 0.75", "kept_share = -0.1"), 63,
                "[delta] kept_share must be at least 0");
    check_error(edited("kept_share = 0.75", "kept_share = 1.1"), 63,
                "[delta] kept_share must be at least 0");
    check_error(edited("lake_topset_slope = 0.005\n", ""), 59,
                "missing key 'lake_topset_slope' in [delta]");
    for (const char* bad : {"lake_topset_slope = -0.1", "lake_topset_slope = 1.1"}) {
        check_error(edited("lake_topset_slope = 0.005", bad), 64,
                    "[delta] lake_topset_slope must be at least 0");
    }
    check_error(base_text.substr(0, base_text.find("[landslides]")), 0,
                "c.toml: missing table [landslides]");
    check_error(edited("soft_rock_slope = 0.75\n", ""), 66,
                "missing key 'soft_rock_slope' in [landslides]");
    check_error(base_text.substr(0, base_text.find("[geology]")), 0,
                "c.toml: missing table [geology]");
    check_error(edited("dip_deg = 4.0\n", ""), 71, "missing key 'dip_deg' in [geology]");
}

TEST_CASE("config: missing keys are reported before bad values", "[config]") {
    std::string text = edited("nx = 20", "nx = -1");
    text.erase(text.find("gain = 0.5\n"));
    check_error(text, 6, "missing key 'gain'");
}

TEST_CASE("config: wrong types", "[config]") {
    check_error(edited("nx = 20", "nx = 20.0"), 3, "[map] nx must be an integer, got a float");
    check_error(edited("nx = 20", "nx = true"), 3, "[map] nx must be an integer, got a bool");
    check_error(edited("octaves = 4", "octaves = \"4\""), 10,
                "[terrain] octaves must be an integer, got a string");
    check_error(edited("seed = 42", "seed = 4e1"), 7, "seed must be an integer, got a float");
    check_error(edited("width_m = 2000.0", "width_m = \"2 km\""), 2,
                "[map] width_m must be a number, got a string");
    check_error(edited("gain = 0.5", "gain = false"), 12, "gain must be a number, got a bool");
}

TEST_CASE("config: integers too large to convert exactly", "[config]") {
    // 2^53 + 1 has no exact double.
    check_error(edited("relief_m = 100.0", "relief_m = 9007199254740993"), 9,
                "[terrain] relief_m is too large an integer");
    check_error(edited("width_m = 2000.0", "width_m = -9007199254740993"), 2,
                "width_m is too large an integer");
}

TEST_CASE("config: range checks", "[config]") {
    check_error(edited("width_m = 2000.0", "width_m = 0.0"), 2,
                "[map] width_m must be greater than 0, got 0.0");
    check_error(edited("width_m = 2000.0", "width_m = -5"), 2, "width_m must be greater than 0");

    check_error(edited("nx = 20", "nx = 1"), 3, "[map] nx must be between 2 and 16384, got 1");
    check_error(edited("nx = 20", "nx = 16385"), 3, "nx must be between 2 and 16384");
    check_error(edited("ny = 10", "ny = 0"), 4, "ny must be between 2 and 16384");
    // Must not wrap around when narrowed to int (2^32 + 20).
    check_error(edited("nx = 20", "nx = 4294967316"), 3, "got 4294967316");

    check_error(edited("seed = 42", "seed = -1"), 7, "[terrain] seed must be at least 0, got -1");
    check_error(edited("base_wavelength_m = 800.0", "base_wavelength_m = 0"), 8,
                "base_wavelength_m must be greater than 0");
    check_error(edited("relief_m = 100.0", "relief_m = -0.1"), 9,
                "relief_m must be at least 0, got -0.1");
    check_error(edited("octaves = 4", "octaves = 0"), 10, "octaves must be between 1 and 32");
    check_error(edited("octaves = 4", "octaves = 33"), 10, "octaves must be between 1 and 32");
    check_error(edited("lacunarity = 2.0", "lacunarity = 1.0"), 11,
                "lacunarity must be greater than 1, got 1.0");
    check_error(edited("gain = 0.5", "gain = 0.0"), 12,
                "gain must be greater than 0 and at most 1");
    check_error(edited("gain = 0.5", "gain = 1.5"), 12,
                "gain must be greater than 0 and at most 1, got 1.5");
    check_error(edited("rain_m_per_yr = 1.5", "rain_m_per_yr = -0.5"), 21,
                "[climate] rain_m_per_yr must be at least 0, got -0.5");
    check_error(edited("dt_yr = 250.0", "dt_yr = 0"), 24,
                "[time] dt_yr must be greater than 0, got 0.0");
    check_error(edited("rate_m_per_yr = 0.002", "rate_m_per_yr = -0.001"), 27,
                "[uplift] rate_m_per_yr must be at least 0, got -0.001");
    check_error(edited("fade_inland_m = 300.0", "fade_inland_m = -1"), 28,
                "[uplift] fade_inland_m must be at least 0");
    check_error(edited("fade_offshore_m = 700.0", "fade_offshore_m = -1"), 29,
                "[uplift] fade_offshore_m must be at least 0");
    check_error(edited("sinking_share = 0.25", "sinking_share = -0.1"), 30,
                "[uplift] sinking_share must be at least 0.0 and at most 1.0, got -0.1");
    check_error(edited("sinking_share = 0.25", "sinking_share = 1.1"), 30,
                "[uplift] sinking_share must be at least 0.0 and at most 1.0, got 1.1");
    check_error(edited("smoothing_m = 450.0", "smoothing_m = -1"), 31,
                "[uplift] smoothing_m must be at least 0, got -1.0");
    check_error(edited("full_rise_height_m = 80.0", "full_rise_height_m = 0"), 32,
                "[uplift] full_rise_height_m must be greater than 0, got 0.0");
    check_error(edited("full_sinking_depth_m = 90.0", "full_sinking_depth_m = 0"), 33,
                "[uplift] full_sinking_depth_m must be greater than 0, got 0.0");
    check_error(edited("fall_m = 110.0", "fall_m = -1"), 36,
                "[sea] fall_m must be at least 0, got -1.0");
    check_error(edited("fall_yr = 70000.0", "fall_yr = 0"), 37,
                "[sea] fall_yr must be greater than 0, got 0.0");
    check_error(edited("rise_yr = 20000.0", "rise_yr = 0"), 38,
                "[sea] rise_yr must be greater than 0, got 0.0");
    check_error(edited("high_yr = 5000.0", "high_yr = -1"), 39,
                "[sea] high_yr must be at least 0, got -1.0");
    check_error(edited("k = 1e-5", "k = -1e-5"), 42, "[erosion] k must be at least 0, got -1e-05");
    check_error(edited("m = 0.5", "m = -0.1"), 43,
                "[erosion] m must be at least 0.0 and at most 2.0, got -0.1");
    check_error(edited("m = 0.5", "m = 2.5"), 43,
                "[erosion] m must be at least 0.0 and at most 2.0, got 2.5");
    check_error(edited("n = 1.5", "n = 0.4"), 44,
                "[erosion] n must be at least 0.5 and at most 4.0, got 0.4");
    check_error(edited("n = 1.5", "n = 4.5"), 44,
                "[erosion] n must be at least 0.5 and at most 4.0, got 4.5");
    check_error(edited("g = 0.25", "g = -1"), 45,
                "[erosion] g must be at least 0.0 and at most 10.0, got -1.0");
    check_error(edited("g = 0.25", "g = 10.5"), 45,
                "[erosion] g must be at least 0.0 and at most 10.0, got 10.5");
}

TEST_CASE("config: boundary edges", "[config]") {
    check_error(edited("east = \"closed\"", "east = \"open\""), 16,
                "[boundary] east must be \"outlet\" or \"closed\", got \"open\"");
    // Names are case-sensitive.
    check_error(edited("west = \"outlet\"", "west = \"Outlet\""), 15, "west must be");
    check_error(edited("south = \"closed\"", "south = 0"), 17,
                "[boundary] south must be a string, got an integer");

    // All four closed: reported at the table's header.
    std::string all_closed = edited("west = \"outlet\"", "west = \"closed\"");
    all_closed.replace(all_closed.find("north = \"outlet\""), 16, "north = \"closed\"");
    check_error(all_closed, 14, "[boundary] at least one edge must be \"outlet\"");

    // One outlet is enough, on any edge.
    for (const char* edge : {"west", "east", "south", "north"}) {
        std::string text = base_text.substr(0, base_text.find("west ="));
        for (const char* key : {"west", "east", "south", "north"}) {
            text += std::string(key) + (std::string(key) == edge ? " = \"outlet\"\n"
                                                                : " = \"closed\"\n");
        }
        text += base_text.substr(base_text.find("\n[climate]"));
        CAPTURE(text);
        CHECK_NOTHROW(lm::parse_config(text, "c.toml"));
    }
}

TEST_CASE("config: files that cannot be read", "[config]") {
    const fs::path missing = fs::path(LM_TEST_TMP_DIR) / "config_does_not_exist.toml";
    const fs::path directory = fs::path(LM_TEST_TMP_DIR);
    for (const fs::path& path : {missing, directory}) {
        CAPTURE(path);
        try {
            lm::load_config(path);
            FAIL("load_config succeeded");
        } catch (const ConfigError& e) {
            CHECK(e.line() == 0);
            CHECK(e.source() == path.string());
            CHECK_THAT(e.what(), ContainsSubstring("file"));
        }
    }
}

TEST_CASE("format_config: the written text reads back to an equal config", "[config]") {
    const auto round_trips = [](const Config& config) {
        const std::string text = lm::format_config(config, "two header\nlines");
        CAPTURE(text);
        CHECK(lm::parse_config(text, "resolved.toml") == config);
    };
    round_trips(lm::parse_config(base_text, "c.toml"));
    round_trips(lm::load_config(fs::path(LM_SOURCE_DIR) / "configs" / "default.toml"));

    // Values that need all their digits, an exponent, and the largest seed.
    Config awkward;
    awkward.map = {1e+20, 3, 16384};
    awkward.terrain = {static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max()),
                       0.1 + 0.2, 0.0, 32, 1.0000000000000002, 1e-300};
    awkward.boundary = {lm::EdgeKind::closed, lm::EdgeKind::outlet, lm::EdgeKind::closed,
                        lm::EdgeKind::closed};
    awkward.climate = {0.1 + 0.7};
    awkward.time = {0.1 + 0.2};
    awkward.uplift = {1e-300,    0.1 + 0.2, 0.1 + 0.7, 0.1 + 0.2,
                      0.1 + 0.7, 1e-300,    1e300};
    awkward.sea = {0.1 + 0.2, 1e-300, 0.1 + 0.7, 1e300};
    awkward.erosion = {1e-300, 0.1 + 0.2, 0.5 + 0.1 + 0.2, 0.1 + 0.2, 1e-299, 0.1 + 0.7, 1e5 + 0.1,
                       0.1 + 0.2};
    awkward.floors = {1e-300, 0.1e-6 + 0.2e-6, 0.1 + 0.2};
    awkward.hillslope = {0.1 + 0.2};
    awkward.delta = {0.1 + 0.2, 0.1 + 0.7, 0.1 + 0.2, 0.1 + 0.7};
    awkward.landslides = {0.1 + 0.2, 0.1 + 0.7, 100.0};
    awkward.geology = {1e-300, 0.1 + 0.2, 1e-300, 0.1 + 0.7, 360.0, 0.1 + 0.2, 1e300};
    round_trips(awkward);
}

TEST_CASE("format_config: header comment and cell size", "[config]") {
    const std::string text =
        lm::format_config(lm::parse_config(base_text, "c.toml"), "made by a test");
    CHECK(text.starts_with("# made by a test\n# cell size dx = 100.0 m\n"));
}

TEST_CASE("format_config: a seed too large for TOML is rejected", "[config]") {
    Config c = lm::parse_config(base_text, "c.toml");
    c.terrain.seed = std::uint64_t{1} << 63;
    CHECK_THROWS_MATCHES(lm::format_config(c, ""), std::invalid_argument,
                         Message("[terrain] seed must be at most 9223372036854775807"));
}

TEST_CASE("ConfigError: message() is the problem without source and line", "[config]") {
    const ConfigError e = error_of(edited("nx = 20", "nx = 1"));
    CHECK(e.message() == "[map] nx must be between 2 and 16384, got 1");
    CHECK_THAT(e.what(), ContainsSubstring("c.toml:3"));
}

TEST_CASE("check_config: accepts what a config file may hold", "[config]") {
    CHECK_NOTHROW(lm::check_config(lm::parse_config(base_text, "c.toml")));
    CHECK_NOTHROW(
        lm::check_config(lm::load_config(fs::path(LM_SOURCE_DIR) / "configs" / "default.toml")));
}

TEST_CASE("config: a gravel cover needs sediment that rivers can take away", "[config]") {
    const auto with_scale = [](const std::string& scale, const std::string& k_sediment) {
        std::string text = edited("gravel_scale_m = 1.5", "gravel_scale_m = " + scale);
        const std::string old = "k_sediment = 3e-5";
        return text.replace(text.find(old), old.size(), "k_sediment = " + k_sediment);
    };
    const auto erosion = [&](const std::string& scale, const std::string& k_sediment) {
        return lm::parse_config(with_scale(scale, k_sediment), "c.toml").erosion;
    };
    // Below 0.01 m counts as none.
    CHECK_FALSE(erosion("0", "3e-5").keeps_gravel());
    CHECK_FALSE(erosion("0.005", "3e-5").keeps_gravel());
    CHECK(erosion("0.01", "3e-5").keeps_gravel());
    CHECK(erosion("100", "3e-5").gravel_scale_m == 100.0);
    CHECK(erosion("0", "0").k_sediment == 0.0);
    CHECK(erosion("0.005", "0").k_sediment == 0.0);
    check_error(with_scale("0.01", "0"), 49, "[erosion] gravel_scale_m needs k_sediment above 0");
}

TEST_CASE("config: the valley floors' rates are both 0 or both above 0", "[config]") {
    const auto with_rates = [](const std::string& soft, const std::string& hard) {
        std::string text = edited("soft_rate_per_yr = 4e-10", "soft_rate_per_yr = " + soft);
        const std::string old = "hard_rate_per_yr = 2e-10";
        return text.replace(text.find(old), old.size(), "hard_rate_per_yr = " + hard);
    };
    const auto floors = [&](const std::string& soft, const std::string& hard) {
        return lm::parse_config(with_rates(soft, hard), "c.toml").floors;
    };
    CHECK(floors("4e-10", "2e-10") == lm::ValleyFloorConfig{4e-10, 2e-10, 300.0});
    CHECK(floors("1e-6", "1e-6").on());
    CHECK_FALSE(floors("0", "0").on());
    const std::string both = "must both be 0 (no floors) or both be above 0";
    check_error(with_rates("0", "2e-10"), 53, both);
    check_error(with_rates("4e-10", "0"), 53, both);
    check_error(with_rates("2e-6", "2e-10"), 52, "[valley_floors] soft_rate_per_yr");
    check_error(with_rates("4e-10", "-1e-10"), 53, "[valley_floors] hard_rate_per_yr");
    check_error(edited("belt_depths = 300.0", "belt_depths = 0"), 54, "belt_depths");
    check_error(edited("belt_depths = 300.0", "belt_depths = 5001"), 54, "belt_depths");
    for (const char* key : {"soft_rate_per_yr = 4e-10\n", "hard_rate_per_yr = 2e-10\n",
                            "belt_depths = 300.0\n"}) {
        check_error(edited(key, ""), 51, "missing key");
    }
}

TEST_CASE("check_config: rejects bad values and names the key", "[config]") {
    const Config good = lm::parse_config(base_text, "c.toml");
    const auto rejects = [&good](auto change, const std::string& message) {
        Config bad = good;
        change(bad);
        CAPTURE(message);
        try {
            lm::check_config(bad);
            FAIL("check_config accepted it");
        } catch (const ConfigError& e) {
            CHECK(e.source() == "settings");
            CHECK(e.line() == 0);
            CHECK_THAT(e.message(), ContainsSubstring(message));
        }
    };
    constexpr double inf = std::numeric_limits<double>::infinity();
    constexpr double nan = std::numeric_limits<double>::quiet_NaN();

    rejects([](Config& c) { c.map.width_m = 0.0; }, "[map] width_m must be greater than 0");
    // nx = 0 makes the derived cell size infinite.
    rejects([](Config& c) { c.map.nx = 0; }, "[map] nx must be between 2 and 16384, got 0");
    rejects([](Config& c) { c.map.nx = -5; }, "[map] nx must be between 2 and 16384, got -5");
    rejects([](Config& c) { c.map.ny = 16385; }, "[map] ny must be between 2 and 16384");
    rejects([](Config& c) { c.terrain.base_wavelength_m = -1.0; },
            "[terrain] base_wavelength_m must be greater than 0");
    rejects([](Config& c) { c.terrain.relief_m = -1.0; },
            "[terrain] relief_m must be at least 0");
    rejects([](Config& c) { c.terrain.octaves = 33; },
            "[terrain] octaves must be between 1 and 32");
    rejects([](Config& c) { c.terrain.lacunarity = 1.0; },
            "[terrain] lacunarity must be greater than 1");
    rejects([](Config& c) { c.terrain.gain = 1.5; }, "[terrain] gain must be greater than 0");
    rejects([](Config& c) { c.boundary = lm::BoundaryConfig{}; },
            "[boundary] at least one edge must be");
    rejects([](Config& c) { c.climate.rain_m_per_yr = -1.0; },
            "[climate] rain_m_per_yr must be at least 0");
    rejects([](Config& c) { c.climate.rain_m_per_yr = nan; },
            "[climate] rain_m_per_yr must be finite");
    rejects([](Config& c) { c.time.dt_yr = 0.0; }, "[time] dt_yr must be greater than 0");
    rejects([](Config& c) { c.time.dt_yr = inf; }, "[time] dt_yr must be finite");
    rejects([](Config& c) { c.uplift.rate_m_per_yr = -1.0; },
            "[uplift] rate_m_per_yr must be at least 0");
    rejects([](Config& c) { c.uplift.rate_m_per_yr = nan; },
            "[uplift] rate_m_per_yr must be finite");
    rejects([](Config& c) { c.uplift.sinking_share = 1.5; },
            "[uplift] sinking_share must be at least 0");
    rejects([](Config& c) { c.uplift.smoothing_m = nan; }, "[uplift] smoothing_m must be finite");
    rejects([](Config& c) { c.erosion.k = -1.0; }, "[erosion] k must be at least 0");
    rejects([](Config& c) { c.erosion.k = nan; }, "[erosion] k must be finite");
    rejects([](Config& c) { c.erosion.m = 2.5; }, "[erosion] m must be at least 0");
    rejects([](Config& c) { c.erosion.m = inf; }, "[erosion] m must be finite");
    rejects([](Config& c) { c.erosion.n = 0.0; }, "[erosion] n must be at least 0.5");
    rejects([](Config& c) { c.erosion.n = 4.5; }, "[erosion] n must be at least 0.5");
    rejects([](Config& c) { c.erosion.n = nan; }, "[erosion] n must be finite");
    rejects([](Config& c) { c.erosion.g = -0.5; }, "[erosion] g must be at least 0");
    rejects([](Config& c) { c.erosion.g = 11.0; }, "[erosion] g must be at least 0");
    rejects([](Config& c) { c.erosion.g = nan; }, "[erosion] g must be finite");
    rejects([](Config& c) { c.erosion.k_sediment = -1.0; },
            "[erosion] k_sediment must be at least 0");
    rejects([](Config& c) { c.erosion.k_sediment = nan; }, "[erosion] k_sediment must be finite");
    rejects([](Config& c) { c.erosion.g_sediment = -1.0; },
            "[erosion] g_sediment must be at least 0");
    rejects([](Config& c) { c.erosion.g_sediment = inf; }, "[erosion] g_sediment must be finite");
    rejects([](Config& c) { c.erosion.gravel_scale_m = -1.0; },
            "[erosion] gravel_scale_m must be at least 0");
    rejects([](Config& c) { c.erosion.gravel_scale_m = nan; },
            "[erosion] gravel_scale_m must be finite");
    rejects([](Config& c) { c.erosion.k_sediment = 0.0; },
            "[erosion] gravel_scale_m needs k_sediment above 0");
    rejects([](Config& c) { c.floors.soft_rate_per_yr = -1e-10; },
            "[valley_floors] soft_rate_per_yr must be at least 0");
    rejects([](Config& c) { c.floors.soft_rate_per_yr = nan; },
            "[valley_floors] soft_rate_per_yr must be finite");
    rejects([](Config& c) { c.floors.hard_rate_per_yr = 2e-6; },
            "[valley_floors] hard_rate_per_yr must be at least 0");
    rejects([](Config& c) { c.floors.hard_rate_per_yr = inf; },
            "[valley_floors] hard_rate_per_yr must be finite");
    rejects([](Config& c) { c.floors.hard_rate_per_yr = 0.0; },
            "must both be 0 (no floors) or both be above 0");
    rejects([](Config& c) { c.floors.belt_depths = 0.0; },
            "[valley_floors] belt_depths must be greater than 0");
    rejects([](Config& c) { c.floors.belt_depths = nan; },
            "[valley_floors] belt_depths must be finite");
    rejects([](Config& c) { c.hillslope.diffusivity_m2_per_yr = -1.0; },
            "[hillslope] diffusivity_m2_per_yr must be at least 0");
    rejects([](Config& c) { c.hillslope.diffusivity_m2_per_yr = nan; },
            "[hillslope] diffusivity_m2_per_yr must be finite");
    rejects([](Config& c) { c.delta.topset_slope = 0.0; }, "[delta] topset_slope must be");
    rejects([](Config& c) { c.delta.foreset_slope = 11.0; }, "[delta] foreset_slope must be");
    rejects([](Config& c) { c.delta.foreset_slope = nan; },
            "[delta] foreset_slope must be finite");
    rejects([](Config& c) { c.delta.roughness = 11.0; }, "[delta] roughness must be at least 0");
    rejects([](Config& c) { c.delta.roughness = nan; }, "[delta] roughness must be finite");
    rejects([](Config& c) { c.delta.kept_share = 1.5; }, "[delta] kept_share must be at least 0");
    rejects([](Config& c) { c.delta.kept_share = nan; }, "[delta] kept_share must be finite");
    rejects([](Config& c) { c.delta.lake_topset_slope = 1.5; },
            "[delta] lake_topset_slope must be at least 0");
    rejects([](Config& c) { c.delta.lake_topset_slope = nan; },
            "[delta] lake_topset_slope must be finite");
    rejects([](Config& c) { c.landslides.sediment_slope = -1.0; },
            "[landslides] sediment_slope must be at least 0");
    rejects([](Config& c) { c.landslides.soft_rock_slope = 101.0; },
            "[landslides] soft_rock_slope must be at least 0");
    rejects([](Config& c) { c.landslides.hard_rock_slope = nan; },
            "[landslides] hard_rock_slope must be finite");
    rejects([](Config& c) { c.geology.layer_thickness_m = 0.0; },
            "[geology] layer_thickness_m must be greater than 0");
    rejects([](Config& c) { c.geology.hard_fraction = 1.5; },
            "[geology] hard_fraction must be at least 0");
    rejects([](Config& c) { c.geology.hard_k_factor = 0.0; },
            "[geology] hard_k_factor must be greater than 0");
    rejects([](Config& c) { c.geology.dip_deg = 90.0; }, "[geology] dip_deg must be at least 0");
    rejects([](Config& c) { c.geology.dip_direction_deg = -1.0; },
            "[geology] dip_direction_deg must be at least 0");
    rejects([](Config& c) { c.geology.fold_amplitude_m = -1.0; },
            "[geology] fold_amplitude_m must be at least 0");
    rejects([](Config& c) { c.geology.fold_wavelength_m = 0.0; },
            "[geology] fold_wavelength_m must be greater than 0");
    rejects([](Config& c) { c.geology.fold_wavelength_m = inf; },
            "[geology] fold_wavelength_m must be finite");
    rejects([](Config& c) { c.map.width_m = nan; }, "[map] width_m must be finite");
    rejects([](Config& c) { c.terrain.relief_m = inf; }, "[terrain] relief_m must be finite");
    rejects([](Config& c) { c.terrain.seed = std::uint64_t{1} << 63; },
            "[terrain] seed must be at most 9223372036854775807");
}

TEST_CASE("format_config: names the key of a number that is not finite", "[config]") {
    Config bad = lm::parse_config(base_text, "c.toml");
    bad.erosion.k = std::numeric_limits<double>::quiet_NaN();
    CHECK_THROWS_MATCHES(lm::format_config(bad, ""), std::invalid_argument,
                         Message("[erosion] k must be finite"));
    bad = lm::parse_config(base_text, "c.toml");
    bad.delta.kept_share = std::numeric_limits<double>::infinity();
    CHECK_THROWS_MATCHES(lm::format_config(bad, ""), std::invalid_argument,
                         Message("[delta] kept_share must be finite"));
}

TEST_CASE("settings_from_snapshot: a matching stored config is taken whole", "[config]") {
    const Config fallback = lm::parse_config(base_text, "c.toml");
    Config stored = fallback;
    // (1000 / 15) * 15 is not 1000 in double, so a width rebuilt from the
    // grid would differ from the one the map was made with.
    stored.map = {1000.0, 15, 7};
    stored.terrain.seed = 99;
    REQUIRE(15.0 * stored.map.dx_m() != 1000.0);

    lm::Snapshot snapshot;
    snapshot.nx = 15;
    snapshot.ny = 7;
    snapshot.dx_m = stored.map.dx_m();
    snapshot.config_text = lm::format_config(stored, "");

    const lm::SnapshotSettings settings = lm::settings_from_snapshot(snapshot, fallback);
    CHECK(settings.config == stored);
    CHECK(settings.note.empty());
}

TEST_CASE("settings_from_snapshot: a config saved before S31 has no fade", "[config]") {
    const Config fallback = lm::parse_config(base_text, "c.toml");  // fades 300 and 700
    Config stored = fallback;
    stored.map = {1000.0, 20, 10};
    stored.terrain.seed = 99;
    stored.uplift.fade_inland_m = 0.0;
    stored.uplift.fade_offshore_m = 0.0;
    std::string text = lm::format_config(stored, "");
    // What a file saved before S31 held: no fade keys.
    for (const char* key : {"fade_inland_m", "fade_offshore_m"}) {
        const auto at = text.find(key);
        REQUIRE(at != std::string::npos);
        text.erase(at, text.find('\n', at) + 1 - at);
    }
    lm::Snapshot snapshot;
    snapshot.nx = 20;
    snapshot.ny = 10;
    snapshot.dx_m = stored.map.dx_m();
    snapshot.config_text = text;
    const lm::SnapshotSettings settings = lm::settings_from_snapshot(snapshot, fallback);
    CHECK(settings.note.empty());
    CHECK(settings.config == stored);
}

TEST_CASE("settings_from_snapshot: a config saved before S61 has no sinking ground",
          "[config]") {
    const Config fallback = lm::parse_config(base_text, "c.toml");  // a share of 0.25
    Config stored = fallback;
    stored.map = {1000.0, 20, 10};
    stored.uplift.fade_inland_m = 123.0;
    stored.uplift.smoothing_m = 1.0;  // no value of the text's own is there to be read
    std::string text = lm::format_config(stored, "");
    for (const char* key :
         {"sinking_share", "smoothing_m", "full_rise_height_m", "full_sinking_depth_m"}) {
        const auto at = text.find(key);
        REQUIRE(at != std::string::npos);
        text.erase(at, text.find('\n', at) + 1 - at);
    }
    lm::Snapshot snapshot;
    snapshot.nx = 20;
    snapshot.ny = 10;
    snapshot.dx_m = stored.map.dx_m();
    snapshot.config_text = text;
    const lm::SnapshotSettings settings = lm::settings_from_snapshot(snapshot, fallback);
    CHECK(settings.note.empty());
    // The rate, 123 m, 700 m, nothing sinks, and the fallback's other three.
    stored.uplift = {0.002, 123.0, 700.0, 0.0, 450.0, 80.0, 90.0};
    CHECK(settings.config == stored);
}

TEST_CASE("settings_from_snapshot: a config saved before S62 has a sea that stays at 0",
          "[config]") {
    const Config fallback = lm::parse_config(base_text, "c.toml");  // a fall of 110 m
    Config stored = fallback;
    stored.map = {1000.0, 20, 10};
    stored.sea = {1.0, 2.0, 3.0, 4.0};  // no value of the text's own is there to be read
    std::string text = lm::format_config(stored, "");
    const auto from = text.find("\n[sea]");
    REQUIRE(from != std::string::npos);
    text.erase(from, text.find("\n[erosion]") - from);
    lm::Snapshot snapshot;
    snapshot.nx = 20;
    snapshot.ny = 10;
    snapshot.dx_m = stored.map.dx_m();
    snapshot.config_text = text;
    const lm::SnapshotSettings settings = lm::settings_from_snapshot(snapshot, fallback);
    CHECK(settings.note.empty());
    stored.sea = {0.0, 70000.0, 20000.0, 5000.0};  // the lengths are the fallback's
    CHECK(settings.config == stored);
}

TEST_CASE("settings_from_snapshot: a config saved before S32 takes the fallback's deltas",
          "[config]") {
    const Config fallback = lm::parse_config(base_text, "c.toml");
    Config stored = fallback;
    stored.map = {1000.0, 20, 10};
    stored.terrain.seed = 99;
    const std::string text = lm::format_config(stored, "");
    stored.geology = without_hard_layers(fallback.geology);  // nor had it [geology]
    stored.landslides = {};                                  // or [landslides]
    lm::Snapshot snapshot;
    snapshot.nx = 20;
    snapshot.ny = 10;
    snapshot.dx_m = stored.map.dx_m();
    snapshot.config_text = text.substr(0, text.find("\n[delta]"));
    const lm::SnapshotSettings settings = lm::settings_from_snapshot(snapshot, fallback);
    CHECK(settings.note.empty());
    CHECK(settings.config == stored);
    // The record's other settings are still read, for lmcli's comparison of edges
    // and when the panel's slopes are not valid ones.
    CHECK(lm::parse_stored_config(snapshot.config_text, "c.toml", fallback).boundary == stored.boundary);
    for (const double bad : {0.0, std::numeric_limits<double>::quiet_NaN()}) {
        Config typed = fallback;
        typed.delta.topset_slope = bad;
        const lm::SnapshotSettings loaded = lm::settings_from_snapshot(snapshot, typed);
        CHECK(loaded.note.empty());
        CHECK(loaded.config.terrain.seed == 99);
        CHECK(loaded.config.delta.foreset_slope == typed.delta.foreset_slope);
    }
}

TEST_CASE("settings_from_snapshot: a config saved before one of its keys came", "[config]") {
    // base_text has another value for each.
    const Config fallback = lm::parse_config(base_text, "c.toml");
    // The value that a text without the key had: smooth fans before S41b, all kept before
    // AF3, lakes filling level before S54, no river cells before AF1 and no gravel on
    // river beds before S55.
    struct Added {
        const char* key;
        double& (*of)(Config&);
        double value;
    };
    const Added added = GENERATE(
        Added{"roughness = ", [](Config& c) -> double& { return c.delta.roughness; }, 0.0},
        Added{"kept_share = ", [](Config& c) -> double& { return c.delta.kept_share; }, 1.0},
        Added{"lake_topset_slope = ",
              [](Config& c) -> double& { return c.delta.lake_topset_slope; }, 0.0},
        Added{"channel_area_m2 = ",
              [](Config& c) -> double& { return c.erosion.channel_area_m2; }, 0.0},
        Added{"gravel_scale_m = ",
              [](Config& c) -> double& { return c.erosion.gravel_scale_m; }, 0.0});
    CAPTURE(added.key);
    Config stored = fallback;
    stored.map = {1000.0, 20, 10};
    stored.terrain.seed = 99;
    std::string text = lm::format_config(stored, "");
    const auto at = text.find(added.key);
    REQUIRE(at != std::string::npos);
    text.erase(at, text.find('\n', at) + 1 - at);
    lm::Snapshot snapshot;
    snapshot.nx = 20;
    snapshot.ny = 10;
    snapshot.dx_m = stored.map.dx_m();
    snapshot.config_text = text;
    const lm::SnapshotSettings settings = lm::settings_from_snapshot(snapshot, fallback);
    CHECK(settings.note.empty());
    REQUIRE(added.of(stored) != added.value);
    added.of(stored) = added.value;
    CHECK(settings.config == stored);
}

TEST_CASE("settings_from_snapshot: a config saved before S56 has no valley floors",
          "[config]") {
    const Config fallback = lm::parse_config(base_text, "c.toml");  // rates above 0
    Config stored = fallback;
    stored.map = {1000.0, 20, 10};
    std::string text = lm::format_config(stored, "");
    const auto from = text.find("\n[valley_floors]");
    REQUIRE(from != std::string::npos);
    text.erase(from, text.find("\n[hillslope]") - from);
    lm::Snapshot snapshot;
    snapshot.nx = 20;
    snapshot.ny = 10;
    snapshot.dx_m = stored.map.dx_m();
    snapshot.config_text = text;
    const lm::SnapshotSettings settings = lm::settings_from_snapshot(snapshot, fallback);
    CHECK(settings.note.empty());
    stored.floors = {0.0, 0.0, 300.0};  // the belt is the fallback's
    CHECK(settings.config == stored);
}

TEST_CASE("settings_from_snapshot: a config saved before S33 has one material", "[config]") {
    const Config fallback = lm::parse_config(base_text, "c.toml");  // sediment 3e-5 and 0.75
    Config stored = fallback;
    stored.map = {1000.0, 20, 10};
    stored.erosion.k = 4e-6;
    stored.erosion.g = 0.5;
    stored.erosion.k_sediment = 4e-6;
    stored.erosion.g_sediment = 0.5;
    stored.erosion.gravel_scale_m = 0.0;  // which came later
    std::string text = lm::format_config(stored, "");
    // What a file saved before S33 held: no sediment keys.
    for (const char* key : {"k_sediment", "g_sediment"}) {
        const auto at = text.find(key);
        REQUIRE(at != std::string::npos);
        text.erase(at, text.find('\n', at) + 1 - at);
    }
    lm::Snapshot snapshot;
    snapshot.nx = 20;
    snapshot.ny = 10;
    snapshot.dx_m = stored.map.dx_m();
    snapshot.config_text = text;
    const lm::SnapshotSettings settings = lm::settings_from_snapshot(snapshot, fallback);
    CHECK(settings.note.empty());
    CHECK(settings.config == stored);
}

TEST_CASE("settings_from_snapshot: a config saved before S34 has uniform rock", "[config]") {
    const Config fallback = lm::parse_config(base_text, "c.toml");  // rock layers
    Config stored = fallback;
    stored.map = {1000.0, 20, 10};
    stored.terrain.seed = 99;
    const std::string text = lm::format_config(stored, "");
    lm::Snapshot snapshot;
    snapshot.nx = 20;
    snapshot.ny = 10;
    snapshot.dx_m = stored.map.dx_m();
    snapshot.config_text = text.substr(0, text.find("\n[geology]"));
    const lm::SnapshotSettings settings = lm::settings_from_snapshot(snapshot, fallback);
    CHECK(settings.note.empty());
    stored.geology = without_hard_layers(fallback.geology);
    CHECK(settings.config == stored);
}

TEST_CASE("settings_from_snapshot: a config saved before S35 has no landslides", "[config]") {
    const Config fallback = lm::parse_config(base_text, "c.toml");  // landslides on
    Config stored = fallback;
    stored.map = {1000.0, 20, 10};
    stored.terrain.seed = 99;
    std::string text = lm::format_config(stored, "");
    const auto from = text.find("\n[landslides]");
    REQUIRE(from != std::string::npos);
    text.erase(from, text.find("\n[geology]") - from);
    lm::Snapshot snapshot;
    snapshot.nx = 20;
    snapshot.ny = 10;
    snapshot.dx_m = stored.map.dx_m();
    snapshot.config_text = text;
    const lm::SnapshotSettings settings = lm::settings_from_snapshot(snapshot, fallback);
    CHECK(settings.note.empty());
    stored.landslides = {};
    CHECK(settings.config == stored);
}

TEST_CASE("settings_from_snapshot: otherwise the grid comes from the header", "[config]") {
    const Config fallback = lm::parse_config(base_text, "c.toml");
    Config other = fallback;
    other.terrain.seed = 99;

    lm::Snapshot snapshot;
    snapshot.nx = 30;
    snapshot.ny = 15;
    snapshot.dx_m = 50.0;

    std::string expected_reason;
    SECTION("unreadable config text") {
        snapshot.config_text = "not a config";
        expected_reason = "snapshot config:1";
    }
    SECTION("config from before [boundary] existed") {
        // For this very grid, as every snapshot saved before S16 has it.
        Config same_grid = other;
        same_grid.map = {1500.0, 30, 15};
        const std::string text = lm::format_config(same_grid, "");
        snapshot.config_text = text.substr(0, text.find("\n[boundary]"));
        REQUIRE(snapshot.config_text.find("boundary") == std::string::npos);
        expected_reason =
            "missing table [boundary]). The app keeps its own, except for the size of the map";
    }
    SECTION("config from before [climate] existed") {
        // As every snapshot saved by S16 or S17 has it.
        Config same_grid = other;
        same_grid.map = {1500.0, 30, 15};
        const std::string text = lm::format_config(same_grid, "");
        snapshot.config_text = text.substr(0, text.find("\n[climate]"));
        REQUIRE(snapshot.config_text.find("climate") == std::string::npos);
        expected_reason = "missing table [climate])";
    }
    SECTION("config from before [time] and [uplift] existed") {
        // As every snapshot saved from S18 to S21 has it.
        Config same_grid = other;
        same_grid.map = {1500.0, 30, 15};
        const std::string text = lm::format_config(same_grid, "");
        snapshot.config_text = text.substr(0, text.find("\n[time]"));
        REQUIRE(snapshot.config_text.find("uplift") == std::string::npos);
        expected_reason = "missing table [time])";
    }
    SECTION("config from before [erosion] existed") {
        // As every snapshot saved by S22 has it.
        Config same_grid = other;
        same_grid.map = {1500.0, 30, 15};
        const std::string text = lm::format_config(same_grid, "");
        snapshot.config_text = text.substr(0, text.find("\n[erosion]"));
        REQUIRE(snapshot.config_text.find("erosion") == std::string::npos);
        expected_reason = "missing table [erosion])";
    }
    SECTION("config from before [hillslope] existed") {
        // As every snapshot saved from S23 to S25 has it.
        Config same_grid = other;
        same_grid.map = {1500.0, 30, 15};
        const std::string text = lm::format_config(same_grid, "");
        snapshot.config_text = text.substr(0, text.find("\n[hillslope]"));
        REQUIRE(snapshot.config_text.find("hillslope") == std::string::npos);
        expected_reason = "missing table [hillslope])";
    }
    SECTION("config for a different grid") {
        snapshot.config_text = lm::format_config(other, "");
        expected_reason = "its grid differs";
    }
    const lm::SnapshotSettings settings = lm::settings_from_snapshot(snapshot, fallback);
    CHECK(settings.config.map == lm::MapConfig{1500.0, 30, 15});
    CHECK(settings.config.terrain == fallback.terrain);
    CHECK(settings.config.boundary == fallback.boundary);
    CHECK(settings.config.climate == fallback.climate);
    CHECK(settings.config.time == fallback.time);
    CHECK(settings.config.uplift == fallback.uplift);
    CHECK(settings.config.floors == fallback.floors);
    CHECK(settings.config.hillslope == fallback.hillslope);
    CHECK(settings.config.erosion == fallback.erosion);
    CHECK(settings.config.delta == fallback.delta);
    CHECK(settings.config.landslides == fallback.landslides);
    CHECK(settings.config.geology == fallback.geology);
    CHECK_THAT(settings.note, ContainsSubstring(expected_reason));
}

TEST_CASE("config: the routing check's config loads", "[config]") {
    // The Python checks of ctest run on it. This also pins what they rely on: its
    // size and its closed edge.
    const Config c = lm::load_config(fs::path(LM_SOURCE_DIR) / "configs" / "check-64.toml");
    CHECK(c.map.nx == 64);
    CHECK(c.map.ny == 64);
    CHECK(c.boundary.west == lm::EdgeKind::closed);
}
