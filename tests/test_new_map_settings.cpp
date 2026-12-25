#include <algorithm>
#include <cstdint>
#include <limits>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "io/config.hpp"
#include "io/settings_help.hpp"
#include "io/toml_subset.hpp"
#include "session/new_map_settings.hpp"

using Catch::Matchers::WithinAbs;
using lm::NumberSetting;

namespace {

using Keys = std::set<std::string>;

lm::Config defaults() { return lm::load_config(LM_SOURCE_DIR "/configs/default.toml"); }

std::vector<NumberSetting> numbers() {
    const auto main = lm::new_map_main_numbers();
    std::vector<NumberSetting> all(main.begin(), main.end());
    const auto more = lm::new_map_more_numbers();
    all.insert(all.end(), more.begin(), more.end());
    return all;
}

std::string name_of(std::string_view section, std::string_view key) {
    return std::string(section) + "." + std::string(key);
}

// The keys whose values differ between the two configs as written.
Keys changed_keys(const lm::Config& a, const lm::Config& b) {
    const lm::toml::Document doc_a = lm::toml::parse(lm::format_config(a, ""), "a");
    const lm::toml::Document doc_b = lm::toml::parse(lm::format_config(b, ""), "b");
    Keys keys;
    for (const lm::toml::Table& table : doc_a.tables) {
        for (const lm::toml::Entry& entry : table.entries) {
            if (doc_b.find(table.name)->find(entry.key)->data != entry.value.data) {
                keys.insert(name_of(table.name, entry.key));
            }
        }
    }
    return keys;
}

const NumberSetting& number(std::string_view key) {
    static const std::vector<NumberSetting> all = numbers();
    return *std::ranges::find(all, key, &NumberSetting::key);
}

}  // namespace

TEST_CASE("each setting of a new map changes the value of its key", "[session][new_map]") {
    const lm::Config usual = defaults();
    for (const NumberSetting& setting : numbers()) {
        const std::string name = name_of(setting.section, setting.key);
        INFO(name);
        lm::Config config = usual;
        // Another value that every range allows: 0.5 becomes 0.675, 2 becomes 1.8.
        lm::set_shown_value(setting, config, 0.75 * lm::shown_value(setting, usual) + 0.3, usual);
        CHECK_NOTHROW(lm::check_config(config));
        CHECK(changed_keys(usual, config) == Keys{name});
        CHECK_FALSE(lm::new_map_refusal(setting, config));
    }
    for (const lm::WholeSetting& setting : lm::new_map_whole_numbers()) {
        const std::string name = name_of(setting.section, setting.key);
        INFO(name);
        lm::Config config = usual;
        setting.set(config, 7);
        CHECK(setting.value(config) == 7);
        CHECK(changed_keys(usual, config) == Keys{name});
    }
    for (const lm::EdgeSetting& setting : lm::new_map_edges()) {
        lm::Config config = usual;
        config.boundary.*setting.edge = lm::EdgeKind::closed;
        CHECK(changed_keys(usual, config) == Keys{name_of("boundary", setting.key)});
    }
}

TEST_CASE("the settings of a new map are those of the help table", "[session][new_map]") {
    const std::set<std::string_view> sections{"map",     "terrain", "boundary",
                                              "climate", "uplift",  "geology"};
    Keys helped;
    for (const lm::SettingHelp& entry : lm::settings_help()) {
        if (sections.contains(entry.section)) {
            helped.insert(name_of(entry.section, entry.key));
            INFO(entry.section << " " << entry.key);
            CHECK_FALSE(entry.name.empty());
        }
    }
    CHECK(lm::new_map_main_numbers().size() == 6);
    CHECK(lm::new_map_more_numbers().size() == 10);
    Keys shown;
    for (const NumberSetting& setting : numbers()) {
        CHECK(shown.insert(name_of(setting.section, setting.key)).second);
    }
    for (const lm::WholeSetting& setting : lm::new_map_whole_numbers()) {
        CHECK(shown.insert(name_of(setting.section, setting.key)).second);
        CHECK(lm::whole_range(setting).hi > 1);
    }
    for (const lm::EdgeSetting& setting : lm::new_map_edges()) {
        CHECK(shown.insert(name_of("boundary", setting.key)).second);
    }
    CHECK(shown == helped);
    CHECK(shown.size() == 24);
}

TEST_CASE("a whole number is typed with digits only", "[session][new_map]") {
    constexpr auto most =
        static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max());
    const auto typed = [](std::string_view text) { return lm::typed_whole(text, 0, most); };
    CHECK(typed("0") == 0);
    CHECK(typed("9223372036854775807") == most);
    CHECK_FALSE(typed("9223372036854775808"));
    CHECK_FALSE(typed("18446744073709551617"));
    CHECK_FALSE(typed("-1"));
    CHECK_FALSE(typed("1.5"));
    CHECK_FALSE(typed(""));
    CHECK_FALSE(lm::typed_whole("1", 2, 16384));
}

TEST_CASE("only the six tables of a new map are taken over", "[session][new_map]") {
    lm::Config base = defaults();
    base.erosion.k = 2e-5;
    base.time.dt_yr = 500.0;
    lm::Config from = defaults();
    from.map.nx = 64;
    from.terrain.seed = 7;
    from.boundary.west = lm::EdgeKind::closed;
    from.climate.rain_m_per_yr = 2.0;
    from.uplift.rate_m_per_yr = 0.002;
    from.geology.dip_deg = 10.0;
    lm::Config expected = from;
    from.erosion.k = 3e-5;
    expected.erosion.k = 2e-5;
    expected.time.dt_yr = 500.0;
    CHECK(lm::with_new_map(base, from) == expected);
}

TEST_CASE("closed edges refuse no number", "[session][new_map]") {
    lm::Config config = defaults();
    config.boundary = {};
    REQUIRE(lm::config_problem(config));
    CHECK_FALSE(lm::new_map_refusal(number("width_m"), config));
    config.map.width_m = 0.0;
    CHECK(lm::new_map_refusal(number("width_m"), config) == "must be greater than 0");
}

TEST_CASE("the map keeps its shape with other cells", "[session][new_map]") {
    const auto cells = [](int nx, int ny, int longer) {
        const lm::MapConfig map =
            lm::with_cells({.width_m = 1000.0, .nx = nx, .ny = ny}, longer);
        return std::pair(map.nx, map.ny);
    };
    CHECK(cells(512, 512, 1024) == std::pair(1024, 1024));
    CHECK(cells(1000, 300, 256) == std::pair(256, 77));  // 76.8
    CHECK(cells(300, 1000, 256) == std::pair(77, 256));
    CHECK(cells(16384, 2, 256) == std::pair(256, 2));
}

TEST_CASE("a slider without 0 has its smallest value at the left end", "[session][new_map]") {
    const lm::SliderRange width = *number("width_m").slider;
    CHECK(lm::slider_value(width, 0.0) == 1.0);
    CHECK(lm::slider_value(width, 50.0) == 32.0);  // the root of 1000, to 2 digits
    CHECK(lm::slider_value(width, 100.0) == 1000.0);
    CHECK(lm::slider_place(width, 1.0) == 0.0);
    CHECK_THAT(lm::slider_place(width, 10.0), WithinAbs(100.0 / 3.0, 1e-9));
    // A linear one has steps of a hundredth of its range.
    const lm::SliderRange relief = *number("relief_m").slider;
    CHECK(lm::slider_value(relief, 30.3) == 1500.0);
}
