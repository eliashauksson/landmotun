#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <limits>
#include <set>
#include <span>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "io/config.hpp"
#include "io/settings_help.hpp"
#include "session/new_map_settings.hpp"
#include "session/process_settings.hpp"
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

bool is_listed_key(std::string_view keys) {
    return std::ranges::find(lm::key_help(), keys, &lm::KeyHelp::keys) != lm::key_help().end();
}

std::string both_texts(const lm::SettingHelp& entry) {
    return std::string(entry.text) + (entry.more.empty() ? "" : " ") + std::string(entry.more);
}

using Names = std::vector<std::string>;

// Those entries of a topic that these numbers have, as "section.key" in the help's order.
Names helped_numbers(lm::HelpTopic topic, const Names& numbers) {
    Names names;
    for (const lm::SettingHelp& entry : lm::settings_help()) {
        const std::string name = std::string(entry.section) + "." + std::string(entry.key);
        if (entry.topic == topic && std::ranges::find(numbers, name) != numbers.end()) {
            names.push_back(name);
        }
    }
    return names;
}

void add_names(Names& names, std::span<const lm::NumberSetting> settings) {
    for (const lm::NumberSetting& setting : settings) {
        names.push_back(std::string(setting.section) + "." + std::string(setting.key));
    }
}

std::vector<std::string> lines_of(std::istream& in) {
    std::vector<std::string> lines;
    for (std::string line; std::getline(in, line);) {
        lines.push_back(line);
    }
    return lines;
}

// The rows of README's table of keys as "keys|does", without the backticks.
std::vector<std::string> readme_keys() {
    std::ifstream file(LM_SOURCE_DIR "/README.md");
    const std::vector<std::string> lines = lines_of(file);
    auto line = std::ranges::find(lines, "| Input | Action |");
    REQUIRE(lines.end() - line > 2);
    std::vector<std::string> rows;
    for (line += 2; line != lines.end() && line->starts_with("| "); ++line) {
        std::string row = *line;
        std::erase(row, '`');
        const std::size_t middle = row.find(" | ");
        REQUIRE(middle != std::string::npos);
        REQUIRE(row.ends_with(" |"));
        rows.push_back(row.substr(2, middle - 2) + "|" +
                       row.substr(middle + 3, row.size() - middle - 5));
    }
    return rows;
}

}  // namespace

TEST_CASE("the help's entries stand in the order it shows them") {
    std::vector<lm::HelpTopic> topics;
    for (const lm::SettingHelp& entry : lm::settings_help()) {
        if (topics.empty() || topics.back() != entry.topic) {
            topics.push_back(entry.topic);
        }
    }
    using enum lm::HelpTopic;
    CHECK(topics == std::vector<lm::HelpTopic>{running, looking, processes, new_map, worlds});

    Names process_numbers;
    add_names(process_numbers, lm::process_settings());
    CHECK(process_numbers.size() == 20);
    CHECK(helped_numbers(processes, process_numbers) == process_numbers);

    Names map_numbers;
    add_names(map_numbers, lm::new_map_main_numbers());
    add_names(map_numbers, lm::new_map_more_numbers());
    CHECK(map_numbers.size() == 20);
    CHECK(helped_numbers(new_map, map_numbers) == map_numbers);
}

TEST_CASE("README's table of keys is the app's") {
    std::vector<std::string> listed;
    for (const lm::KeyHelp& key : lm::key_help()) {
        listed.push_back(std::string(key.keys) + "|" + std::string(key.does));
    }
    CHECK(readme_keys() == listed);
}

TEST_CASE("the keys for --help stand on one line each") {
    std::istringstream text(lm::key_help_text());
    const std::vector<std::string> lines = lines_of(text);
    CHECK(lines.size() == lm::key_help().size());
    for (const std::string& line : lines) {
        INFO(line);
        CHECK(line.size() <= 80);
    }
    std::set<std::size_t> columns;
    for (const lm::KeyHelp& key : lm::key_help()) {
        INFO(key.keys);
        const std::string start = "  " + std::string(key.keys) + "  ";
        const std::string end(key.does);
        std::size_t found = 0;
        for (const std::string& line : lines) {
            if (line.starts_with(start) && line.ends_with(end) &&
                line.find_first_not_of(' ', start.size()) == line.size() - end.size()) {
                ++found;
                columns.insert(line.size() - end.size());
            }
        }
        CHECK(found == 1);
    }
    CHECK(columns.size() == 1);
}

TEST_CASE("the help names nothing that is gone") {
    std::vector<std::string> texts;
    for (const lm::SettingHelp& entry : lm::settings_help()) {
        texts.push_back(both_texts(entry));
        texts.emplace_back(entry.key);
        texts.emplace_back(entry.name);
    }
    for (const lm::KeyHelp& key : lm::key_help()) {
        texts.emplace_back(key.keys);
        texts.emplace_back(key.does);
    }
    for (const std::string& text : texts) {
        for (const char* gone :
             {"locked", "Apply", "Generate", "(?)", "overlay", "panel's section"}) {
            INFO(gone << " in: " << text);
            CHECK(text.find(gone) == std::string::npos);
        }
    }
}

TEST_CASE("a problem names the settings as the screen does") {
    CHECK(lm::with_names("[erosion] gravel_scale_m needs k_sediment above 0: rivers would never "
                         "take the gravel away") ==
          "gravel shield needs cut sediment above 0: rivers would never take the gravel away");
    CHECK(lm::with_names("[erosion] k must be finite") == "cut rock must be finite");
    CHECK(lm::with_names("no key here, 5 m") == "no key here, 5 m");
    // After a section, "m" is still the unit and not the key.
    CHECK(lm::with_names("[erosion] gravel_scale_m is 5 m") == "gravel shield is 5 m");
}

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
    std::set<std::pair<lm::HelpTopic, std::string_view>> names;
    for (const lm::SettingHelp& entry : lm::settings_help()) {
        INFO(entry.section << " " << entry.key);
        CHECK(seen.emplace(entry.section, entry.key).second);
        CHECK_FALSE(entry.text.empty());
        CHECK(entry.text.size() <= 150);  // three lines at the mouse
        CHECK(names.emplace(entry.topic, lm::shown_name(entry)).second);
        CHECK((!is_config_entry(entry) || !entry.name.empty()));
        CHECK((entry.shortcut.empty() || is_listed_key(entry.shortcut)));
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
    for (const lm::NumberSetting& setting : lm::process_settings()) {
        INFO(setting.section << " " << setting.key);
        const lm::SettingHelp* help = lm::find_setting_help(setting.section, setting.key);
        REQUIRE(help != nullptr);
        CHECK(both_texts(*help).ends_with("Counts from the next step."));
    }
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
    CHECK(both_texts(*help).find(limit) != std::string::npos);
}

TEST_CASE("the hillslope help states the substep limit") {
    const lm::SettingHelp* help = lm::find_setting_help("hillslope", "diffusivity_m2_per_yr");
    REQUIRE(help != nullptr);
    CHECK(both_texts(*help).find("more than " + std::to_string(lm::max_diffusion_substeps)) !=
          std::string::npos);
}
