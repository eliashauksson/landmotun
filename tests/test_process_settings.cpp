#include <algorithm>
#include <cmath>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "io/config.hpp"
#include "io/settings_help.hpp"
#include "session/process_settings.hpp"

using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;
using lm::NumberSetting;
using lm::SliderRange;

namespace {

lm::Config defaults() { return lm::load_config(LM_SOURCE_DIR "/configs/default.toml"); }

const NumberSetting& setting(std::string_view section, std::string_view key) {
    const auto found = std::ranges::find_if(lm::process_settings(), [&](const auto& entry) {
        return entry.section == section && entry.key == key;
    });
    REQUIRE(found != lm::process_settings().end());
    return *found;
}

// The keys, as "section key", whose lines differ between the two configs as written.
std::set<std::string> changed_keys(const lm::Config& a, const lm::Config& b) {
    std::istringstream lines_a(lm::format_config(a, ""));
    std::istringstream lines_b(lm::format_config(b, ""));
    std::set<std::string> keys;
    std::string section;
    std::string line_a;
    std::string line_b;
    while (std::getline(lines_a, line_a) && std::getline(lines_b, line_b)) {
        if (line_a.starts_with('[')) {
            section = line_a.substr(1, line_a.size() - 2);
        }
        if (line_a != line_b) {
            keys.insert(section + " " + line_a.substr(0, line_a.find(' ')));
        }
    }
    return keys;
}

std::string name_of(const NumberSetting& setting) {
    return std::string(setting.section) + " " + std::string(setting.key);
}

// One and a half times the default, which every range allows.
double another_value(const NumberSetting& setting, const lm::Config& usual) {
    return 1.5 * lm::shown_value(setting, usual);
}

using Rates = std::pair<double, double>;  // soft, hard

Rates rates_after(Rates before, std::string_view key, double shown) {
    lm::Config config = defaults();
    config.floors.soft_rate_per_yr = before.first;
    config.floors.hard_rate_per_yr = before.second;
    lm::set_shown_value(setting("valley_floors", key), config, shown, defaults());
    CHECK_NOTHROW(lm::check_config(config));
    return {config.floors.soft_rate_per_yr, config.floors.hard_rate_per_yr};
}

}  // namespace

TEST_CASE("each process setting changes the config value of its key", "[session][processes]") {
    const lm::Config usual = defaults();
    for (const NumberSetting& entry : lm::process_settings()) {
        INFO(name_of(entry));
        lm::Config config = usual;
        lm::set_shown_value(entry, config, another_value(entry, usual), usual);
        CHECK_NOTHROW(lm::check_config(config));
        CHECK(changed_keys(usual, config) == std::set<std::string>{name_of(entry)});
        CHECK_THAT(lm::shown_value(entry, config), WithinRel(another_value(entry, usual), 1e-14));
    }
    // From no floors one rate brings the other with it.
    lm::Config none = usual;
    none.floors.soft_rate_per_yr = none.floors.hard_rate_per_yr = 0.0;
    lm::Config config = none;
    lm::set_shown_value(setting("valley_floors", "soft_rate_per_yr"), config, 2e-10, usual);
    CHECK(changed_keys(none, config) == std::set<std::string>{"valley_floors soft_rate_per_yr",
                                                              "valley_floors hard_rate_per_yr"});
}

TEST_CASE("the process settings are those of the help table", "[session][processes]") {
    const std::set<std::string_view> sections{"erosion", "valley_floors", "hillslope",
                                              "landslides", "delta"};
    std::set<std::string> helped;
    for (const lm::SettingHelp& entry : lm::settings_help()) {
        if (sections.contains(entry.section)) {
            helped.insert(std::string(entry.section) + " " + std::string(entry.key));
            INFO(entry.section << " " << entry.key);
            CHECK_FALSE(entry.name.empty());
        }
    }
    std::set<std::string> shown;
    std::vector<std::string_view> groups;
    for (const NumberSetting& entry : lm::process_settings()) {
        INFO(name_of(entry));
        CHECK(shown.insert(name_of(entry)).second);
        const bool first = groups.empty() || groups.back() != entry.group;
        CHECK(entry.slider.has_value() == first);
        if (first) {
            groups.push_back(entry.group);
        }
    }
    CHECK(shown == helped);
    CHECK(shown.size() == 20);
    CHECK(groups == std::vector<std::string_view>{"Rivers", "Valley floors", "Hillsides",
                                                  "Landslides", "Deltas"});
}

TEST_CASE("the two valley floor rates are both 0 or both above 0", "[session][processes]") {
    const Rates usual{3e-10, 1.2e-10};
    CHECK(rates_after(usual, "soft_rate_per_yr", 0.0) == Rates{0.0, 0.0});
    CHECK(rates_after({0.0, 0.0}, "soft_rate_per_yr", 2e-10) == Rates{2e-10, 1.2e-10});
    CHECK(rates_after(usual, "hard_rate_per_yr", 0.0) == Rates{0.0, 0.0});
    CHECK(rates_after({0.0, 0.0}, "hard_rate_per_yr", 2e-10) == Rates{3e-10, 2e-10});
    CHECK(rates_after(usual, "soft_rate_per_yr", 2e-10) == Rates{2e-10, 1.2e-10});
}

TEST_CASE("only the five process tables are taken over", "[session][processes]") {
    lm::Config base = defaults();
    base.geology.hard_fraction = 2.0;
    base.time.dt_yr = 500.0;
    lm::Config from = defaults();
    from.erosion.k = 2e-5;
    from.floors.belt_depths = 400.0;
    from.hillslope.diffusivity_m2_per_yr = 0.1;
    from.landslides.hard_rock_slope = 2.0;
    from.delta.roughness = 1.0;
    lm::Config expected = from;
    expected.geology.hard_fraction = 2.0;
    expected.time.dt_yr = 500.0;
    CHECK(lm::with_processes(base, from) == expected);
}

TEST_CASE("a logarithmic slider has a place for 0", "[session][processes]") {
    const SliderRange k{1e-6, 1e-4, true};
    CHECK(lm::slider_place(k, 0.0) == 0.0);
    CHECK_THAT(lm::slider_place(k, 1e-6), WithinAbs(3.0, 1e-9));
    CHECK_THAT(lm::slider_place(k, 1e-5), WithinAbs(51.5, 1e-9));
    CHECK_THAT(lm::slider_place(k, 1e-4), WithinAbs(100.0, 1e-9));
    CHECK(lm::slider_place(k, 1e-3) == 100.0);
    CHECK(lm::slider_place(k, 1e-7) == 3.0);

    CHECK(lm::slider_value(k, 0.0) == 0.0);
    CHECK(lm::slider_value(k, 1.0) == 0.0);
    CHECK(lm::slider_value(k, 2.0) == 1e-6);
    CHECK(lm::slider_value(k, 3.0) == 1e-6);
    CHECK(lm::slider_value(k, 51.5) == 1e-5);
    CHECK(lm::slider_value(k, 100.0) == 1e-4);
    // Two digits, and the very number that a config file's 1.5e-5 is.
    CHECK(lm::slider_value(k, lm::slider_place(k, 1.52e-5)) == 1.5e-5);

    const SliderRange share{0.0, 100.0, false};
    CHECK_THAT(lm::slider_place(share, 35.0), WithinAbs(35.0, 1e-12));
    CHECK(lm::slider_value(share, 35.0) == 35.0);
    CHECK(lm::slider_value(share, 35.4) == 35.0);
    CHECK(lm::slider_place(share, 150.0) == 100.0);
    CHECK(lm::slider_place(share, -1.0) == 0.0);
}

TEST_CASE("shown units go back to the config's value exactly", "[session][processes]") {
    const lm::Config usual = defaults();
    lm::Config config = usual;
    config.delta.kept_share = 0.35;
    config.erosion.channel_area_m2 = 50000.0;
    const NumberSetting& share = setting("delta", "kept_share");
    const NumberSetting& area = setting("erosion", "channel_area_m2");
    CHECK(lm::shown_value(share, config) == 35.0);
    CHECK(lm::shown_value(area, config) == 0.05);
    config.delta.kept_share = config.erosion.channel_area_m2 = 0.0;
    lm::set_shown_value(share, config, 35.0, usual);
    lm::set_shown_value(area, config, 0.05, usual);
    CHECK(config.delta.kept_share == 0.35);
    CHECK(config.erosion.channel_area_m2 == 50000.0);
}

TEST_CASE("a setting is changed when it is not the default", "[session][processes]") {
    const lm::Config usual = defaults();
    const auto changed = [&usual](const lm::Config& config) {
        std::set<std::string> names;
        for (const NumberSetting& entry : lm::process_settings()) {
            if (lm::is_changed(entry, config, usual)) {
                names.insert(name_of(entry));
            }
        }
        return names;
    };
    CHECK(changed(usual).empty());
    for (const NumberSetting& entry : lm::process_settings()) {
        INFO(name_of(entry));
        lm::Config config = usual;
        lm::set_shown_value(entry, config, another_value(entry, usual), usual);
        CHECK(changed(config) == std::set<std::string>{name_of(entry)});
        lm::set_to_default(entry, config, usual);
        CHECK(changed(config).empty());
        CHECK(config == usual);
    }
    // Both rates are at 0, and one default brings back the other.
    lm::Config config = usual;
    lm::set_shown_value(setting("valley_floors", "soft_rate_per_yr"), config, 0.0, usual);
    CHECK(changed(config).size() == 2);
    lm::set_to_default(setting("valley_floors", "soft_rate_per_yr"), config, usual);
    CHECK(config == usual);
}

TEST_CASE("a refused value says why in the unit on screen", "[session][processes]") {
    const lm::Config usual = defaults();
    const auto refused = [&usual](std::string_view section, std::string_view key, double shown) {
        lm::Config config = usual;
        lm::set_shown_value(setting(section, key), config, shown, usual);
        return lm::refusal(setting(section, key), config);
    };
    CHECK(refused("delta", "kept_share", 150.0) == "must be 0 to 100");
    CHECK(refused("erosion", "channel_area_m2", -1.0) == "must be at least 0");
    CHECK(refused("valley_floors", "belt_depths", 0.0) == "must be greater than 0, at most 5000");
    CHECK(refused("erosion", "k_sediment", 0.0) ==
          "[erosion] gravel_scale_m needs k_sediment above 0: rivers would never take the "
          "gravel away");
    CHECK(refused("erosion", "k", std::nan("")) == "must be at least 0");
    CHECK(refused("erosion", "k", HUGE_VAL) == "[erosion] k must be finite");
    CHECK_FALSE(refused("delta", "kept_share", 100.0));
    for (const NumberSetting& entry : lm::process_settings()) {
        INFO(name_of(entry));
        CHECK_FALSE(lm::refusal(entry, usual));
    }
}

TEST_CASE("what stands after a shown value", "[session][process_settings]") {
    const auto text = [](const char* section, const char* key, double shown) {
        return lm::unit_text(setting(section, key), shown);
    };
    CHECK(text("erosion", "k", 1e-5) == "/yr");
    CHECK(text("erosion", "n", 1.0) == "");
    CHECK(text("delta", "kept_share", 0.0) == "%");
    CHECK(text("landslides", "sediment_slope", 0.6) == "31\u00b0");  // atan 0.6 = 30.96
    CHECK(text("landslides", "sediment_slope", 0.0) == "off");
    CHECK(text("landslides", "soft_rock_slope", 0.0) == "0\u00b0");
}
