#include <cmath>
#include <cstdint>
#include <limits>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <variant>

#include <catch2/catch_test_macros.hpp>

#include "io/config.hpp"
#include "io/settings_help.hpp"
#include "sim/diffusion.hpp"
#include "sim/erosion.hpp"
#include "io/toml_write.hpp"

namespace {

// configs/default.toml as format_config writes it: every key, one per line.
std::string default_text() {
    return lm::format_config(lm::load_config(LM_SOURCE_DIR "/configs/default.toml"), "");
}

bool is_config_entry(const lm::SettingHelp& entry) {
    return !std::holds_alternative<std::monostate>(entry.allowed);
}

// text with the value of [section] key replaced.
std::string with_value(std::string text, const lm::SettingHelp& entry, const std::string& value) {
    const std::size_t table = text.find("\n[" + std::string(entry.section) + "]\n");
    REQUIRE(table != std::string::npos);
    const std::string start = "\n" + std::string(entry.key) + " = ";
    const std::size_t line = text.find(start, table);
    REQUIRE(line != std::string::npos);
    const std::size_t from = line + start.size();
    return text.replace(from, text.find('\n', from) - from, value);
}

// The same, and what else has to change with it: a rate of the valley floors alone at 0 is
// refused, so both change; k_sediment at 0 is refused with gravel on, so that is switched off.
std::string probed(const std::string& text, const lm::SettingHelp& entry,
                   const std::string& value) {
    if (entry.section == "erosion" && entry.key == "k_sediment") {
        return with_value(with_value(text, entry, value),
                          *lm::find_setting_help("erosion", "gravel_scale_m"), "0.0");
    }
    if (entry.section != "valley_floors" || !entry.key.ends_with("rate_per_yr")) {
        return with_value(text, entry, value);
    }
    std::string changed = text;
    for (const char* rate : {"soft_rate_per_yr", "hard_rate_per_yr"}) {
        changed = with_value(changed, *lm::find_setting_help(entry.section, rate), value);
    }
    return changed;
}

// Checks what parse_config does with one value of an entry's key.
struct Probe {
    const std::string& text;
    const lm::SettingHelp& entry;

    void accepts(const std::string& value) const {
        INFO("[" << entry.section << "] " << entry.key << " = " << value);
        CHECK_NOTHROW(lm::parse_config(probed(text, entry, value), "test"));
    }

    void rejects(const std::string& value) const {
        INFO("[" << entry.section << "] " << entry.key << " = " << value);
        CHECK_THROWS_AS(lm::parse_config(probed(text, entry, value), "test"), lm::ConfigError);
    }

    void operator()(std::monostate) const {}

    void operator()(const lm::RealRange& range) const {
        constexpr double infinity = std::numeric_limits<double>::infinity();
        if (range.above_lo) {
            rejects(lm::toml_float(range.lo));
            // Just above, without going down to subnormal numbers.
            accepts(lm::toml_float(range.lo + 1e-9));
        } else {
            accepts(lm::toml_float(range.lo));
            rejects(lm::toml_float(range.lo == 0.0 ? -1e-9
                                                   : std::nextafter(range.lo, -infinity)));
        }
        if (range.hi) {
            accepts(lm::toml_float(*range.hi));
            rejects(lm::toml_float(std::nextafter(*range.hi, infinity)));
        } else {
            accepts(lm::toml_float(1e30));
        }
    }

    void operator()(const lm::IntegerRange& range) const {
        rejects(std::to_string(range.lo) + ".5");
        accepts(std::to_string(range.lo));
        rejects(std::to_string(range.lo - 1));
        accepts(std::to_string(range.hi));
        if (range.hi < std::numeric_limits<std::int64_t>::max()) {
            rejects(std::to_string(range.hi + 1));
        }
    }

    void operator()(lm::EdgeChoice) const {
        for (const lm::EdgeKind kind : {lm::EdgeKind::outlet, lm::EdgeKind::closed}) {
            accepts(lm::toml_string(lm::edge_kind_name(kind)));
        }
        rejects("\"open\"");
    }
};

}  // namespace

TEST_CASE("settings help covers every config key") {
    const lm::toml::Document doc = lm::toml::parse(default_text(), "test");
    std::size_t keys = 0;
    for (const lm::toml::Table& table : doc.tables) {
        for (const lm::toml::Entry& e : table.entries) {
            INFO("[" << table.name << "] " << e.key);
            const lm::SettingHelp* help = lm::find_setting_help(table.name, e.key);
            REQUIRE(help != nullptr);
            CHECK(is_config_entry(*help));
            ++keys;
        }
    }
    // And no entry for a key that no longer exists.
    std::size_t config_entries = 0;
    for (const lm::SettingHelp& entry : lm::settings_help()) {
        INFO(entry.section << " " << entry.key);
        const bool own_control = entry.section == "view" || entry.section == "run";
        CHECK(is_config_entry(entry) != own_control);
        config_entries += is_config_entry(entry) ? 1 : 0;
    }
    CHECK(config_entries == keys);
}

TEST_CASE("settings help has one complete entry per setting") {
    std::set<std::pair<std::string_view, std::string_view>> seen;
    for (const lm::SettingHelp& entry : lm::settings_help()) {
        INFO(entry.section << " " << entry.key);
        CHECK(seen.emplace(entry.section, entry.key).second);
        CHECK_FALSE(entry.text.empty());
    }
    CHECK(lm::find_setting_help("erosion", "k") != nullptr);
    CHECK(lm::find_setting_help("map", "k") == nullptr);
    CHECK(lm::find_setting_help("run", "pace") != nullptr);
    CHECK(lm::find_setting_help("run", "step size") != nullptr);
    CHECK(lm::find_setting_help("run", "processes") != nullptr);
    CHECK(lm::find_setting_help("run", "help") != nullptr);
    REQUIRE(lm::find_setting_help("run", "forcing") != nullptr);
    CHECK(lm::find_setting_help("run", "forcing")->name == "uplift and rain");
    CHECK(lm::find_setting_help("uplift", "rate_m_per_yr")->name == "uplift");
    CHECK(lm::find_setting_help("climate", "rain_m_per_yr")->name == "rain");
}

TEST_CASE("the help says that process values count while playing") {
    int next_step = 0;
    for (const lm::SettingHelp& entry : lm::settings_help()) {
        INFO(entry.section << " " << entry.key);
        for (const char* gone : {"locked while playing", "Apply uplift", "Apply rain"}) {
            CHECK(entry.text.find(gone) == std::string_view::npos);
            CHECK(entry.key != gone);
        }
        next_step += entry.text.ends_with("Counts from the next step.") ? 1 : 0;
    }
    CHECK(next_step == 20);
}

TEST_CASE("settings help ranges match parse_config") {
    const std::string text = default_text();
    for (const lm::SettingHelp& entry : lm::settings_help()) {
        std::visit(Probe{text, entry}, entry.allowed);
    }
}

TEST_CASE("settings help describes allowed values") {
    const auto of = [](std::string_view section, std::string_view key) {
        const lm::SettingHelp* help = lm::find_setting_help(section, key);
        REQUIRE(help != nullptr);
        return lm::describe(help->allowed);
    };
    CHECK(of("map", "width_m") == "greater than 0");
    CHECK(of("climate", "rain_m_per_yr") == "at least 0");
    CHECK(of("terrain", "gain") == "greater than 0, at most 1");
    CHECK(of("erosion", "n") == "0.5 to 4");
    CHECK(of("map", "nx") == "a whole number, 2 to 16384");
    CHECK(of("terrain", "seed") == "a whole number, 0 to 9223372036854775807");
    CHECK(of("boundary", "west") == "outlet or closed");
    CHECK(of("run", "forcing").empty());
}

TEST_CASE("the deposition help states the pass limit") {
    const lm::SettingHelp* help = lm::find_setting_help("erosion", "g");
    REQUIRE(help != nullptr);
    const std::string limit = std::to_string(lm::max_deposition_passes) + " passes";
    CHECK(std::string(help->text).find(limit) != std::string::npos);
}

TEST_CASE("the hillslope help states the substep limit") {
    const lm::SettingHelp* help = lm::find_setting_help("hillslope", "diffusivity_m2_per_yr");
    REQUIRE(help != nullptr);
    CHECK(help->text.find("more than " + std::to_string(lm::max_diffusion_substeps)) !=
          std::string_view::npos);
}
