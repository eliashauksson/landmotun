#include "io/config.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <limits>
#include <span>
#include <stdexcept>
#include <string>
#include <utility>
#include <variant>

#include "core/version.hpp"
#include "io/toml_write.hpp"

namespace lm {

namespace {

// --- Schema: which tables and keys exist ------------------------------------

constexpr std::array<std::string_view, 3> map_keys = {"width_m", "nx", "ny"};
constexpr std::array<std::string_view, 6> terrain_keys = {
    "seed", "base_wavelength_m", "relief_m", "octaves", "lacunarity", "gain"};
constexpr std::array<std::string_view, 4> boundary_keys = {"west", "east", "south", "north"};
constexpr std::array<std::string_view, 1> climate_keys = {"rain_m_per_yr"};
constexpr std::array<std::string_view, 1> time_keys = {"dt_yr"};
constexpr std::array<std::string_view, 3> uplift_keys = {"rate_m_per_yr", "fade_inland_m", "fade_offshore_m"};
constexpr std::array<std::string_view, 8> erosion_keys = {
    "k",          "m",          "n",               "g",
    "k_sediment", "g_sediment", "channel_area_m2", "gravel_scale_m"};
constexpr std::array<std::string_view, 3> valley_floor_keys = {
    "soft_rate_per_yr", "hard_rate_per_yr", "belt_depths"};
constexpr std::array<std::string_view, 1> hillslope_keys = {"diffusivity_m2_per_yr"};
constexpr std::array<std::string_view, 5> delta_keys = {
    "topset_slope", "foreset_slope", "roughness", "kept_share", "lake_topset_slope"};
constexpr std::array<std::string_view, 3> landslide_keys = {"sediment_slope", "soft_rock_slope",
                                                           "hard_rock_slope"};
constexpr std::array<std::string_view, 7> geology_keys = {
    "layer_thickness_m", "hard_fraction",    "hard_k_factor",    "dip_deg",
    "dip_direction_deg", "fold_amplitude_m", "fold_wavelength_m"};

struct TableSchema {
    std::string_view name;
    std::span<const std::string_view> keys;
};

constexpr std::array<TableSchema, 12> schema = {{
    {"map", map_keys},
    {"terrain", terrain_keys},
    {"boundary", boundary_keys},
    {"climate", climate_keys},
    {"time", time_keys},
    {"uplift", uplift_keys},
    {"erosion", erosion_keys},
    {"valley_floors", valley_floor_keys},
    {"hillslope", hillslope_keys},
    {"delta", delta_keys},
    {"landslides", landslide_keys},
    {"geology", geology_keys},
}};

const TableSchema* find_schema(std::string_view name) {
    for (const TableSchema& t : schema) {
        if (t.name == name) {
            return &t;
        }
    }
    return nullptr;
}

void check_no_unknown(const toml::Document& doc, std::string_view source) {
    // Root keys come before every table, so this is file order.
    if (!doc.root.entries.empty()) {
        const toml::Entry& e = doc.root.entries.front();
        throw ConfigError(source, e.value.line,
                          "unknown key '" + e.key + "' before the first [table]");
    }
    for (const toml::Table& table : doc.tables) {
        const TableSchema* known = find_schema(table.name);
        if (known == nullptr) {
            throw ConfigError(source, table.line, "unknown table [" + table.name + "]");
        }
        for (const toml::Entry& e : table.entries) {
            if (std::find(known->keys.begin(), known->keys.end(), e.key) == known->keys.end()) {
                throw ConfigError(source, e.value.line,
                                  "unknown key '" + e.key + "' in [" + table.name + "]");
            }
        }
    }
}

void check_nothing_missing(const toml::Document& doc, std::string_view source) {
    for (const TableSchema& expected : schema) {
        const toml::Table* table = doc.find(expected.name);
        if (table == nullptr) {
            throw ConfigError(source, 0, "missing table [" + std::string(expected.name) + "]");
        }
        for (const std::string_view key : expected.keys) {
            if (table->find(key) == nullptr) {
                throw ConfigError(source, table->line,
                                  "missing key '" + std::string(key) + "' in [" + table->name +
                                      "]");
            }
        }
    }
}

// --- Types and ranges -------------------------------------------------------

const char* type_name(const toml::Value& v) {
    if (std::holds_alternative<bool>(v.data)) {
        return "a bool";
    }
    if (std::holds_alternative<std::int64_t>(v.data)) {
        return "an integer";
    }
    if (std::holds_alternative<double>(v.data)) {
        return "a float";
    }
    return "a string";
}

// Typed access to one table. Call only after check_nothing_missing.
class TableReader {
public:
    TableReader(const toml::Document& doc, std::string_view name, std::string_view source)
        : table_(*doc.find(name)), source_(source) {}

    // A float, or an integer that converts to double exactly. The parser only
    // produces finite floats.
    double number(std::string_view key) const {
        const toml::Value& v = value(key);
        if (const double* d = std::get_if<double>(&v.data)) {
            return *d;
        }
        if (const std::int64_t* i = std::get_if<std::int64_t>(&v.data)) {
            constexpr std::int64_t limit = std::int64_t{1} << 53;
            if (*i < -limit || *i > limit) {
                fail(key, "is too large an integer to convert exactly; write it as a float");
            }
            return static_cast<double>(*i);
        }
        fail(key, std::string("must be a number, got ") + type_name(v));
    }

    // An integer in [lo, hi].
    std::int64_t integer(std::string_view key, std::int64_t lo, std::int64_t hi) const {
        const toml::Value& v = value(key);
        const std::int64_t* i = std::get_if<std::int64_t>(&v.data);
        if (i == nullptr) {
            fail(key, std::string("must be an integer, got ") + type_name(v));
        }
        if (*i < lo || *i > hi) {
            const std::string range =
                hi == std::numeric_limits<std::int64_t>::max()
                    ? "at least " + std::to_string(lo)
                    : "between " + std::to_string(lo) + " and " + std::to_string(hi);
            fail(key, "must be " + range + ", got " + std::to_string(*i));
        }
        return *i;
    }

    int small_integer(std::string_view key, int lo, int hi) const {
        return static_cast<int>(integer(key, lo, hi));
    }

    double positive(std::string_view key) const {
        const double v = number(key);
        require(v > 0.0, key, "greater than 0", v);
        return v;
    }

    double non_negative(std::string_view key) const {
        const double v = number(key);
        require(v >= 0.0, key, "at least 0", v);
        return v;
    }

    double between(std::string_view key, double lo, double hi) const {
        const double v = number(key);
        require(v >= lo && v <= hi, key,
                ("at least " + toml_float(lo) + " and at most " + toml_float(hi)).c_str(), v);
        return v;
    }

    double greater_than_one(std::string_view key) const {
        const double v = number(key);
        require(v > 1.0, key, "greater than 1", v);
        return v;
    }

    double positive_up_to_one(std::string_view key) const {
        const double v = number(key);
        require(v > 0.0 && v <= 1.0, key, "greater than 0 and at most 1", v);
        return v;
    }

    double positive_up_to(std::string_view key, double hi) const {
        const double v = number(key);
        require(v > 0.0 && v <= hi, key,
                ("greater than 0 and at most " + toml_float(hi)).c_str(), v);
        return v;
    }

    EdgeKind edge_kind(std::string_view key) const {
        const toml::Value& v = value(key);
        const std::string* text = std::get_if<std::string>(&v.data);
        if (text == nullptr) {
            fail(key, std::string("must be a string, got ") + type_name(v));
        }
        for (const EdgeKind kind : {EdgeKind::outlet, EdgeKind::closed}) {
            if (*text == edge_kind_name(kind)) {
                return kind;
            }
        }
        fail(key, "must be \"outlet\" or \"closed\", got " + toml_string(*text));
    }

    // Reports a problem at the key's line.
    [[noreturn]] void fail(std::string_view key, const std::string& problem) const {
        throw ConfigError(source_, value(key).line,
                          "[" + table_.name + "] " + std::string(key) + " " + problem);
    }

    // Reports a problem with the table as a whole, at its header line.
    [[noreturn]] void fail_table(const std::string& problem) const {
        throw ConfigError(source_, table_.line, "[" + table_.name + "] " + problem);
    }

private:
    const toml::Value& value(std::string_view key) const {
        const toml::Value* v = table_.find(key);
        assert(v != nullptr);  // the key must be listed in the schema
        if (v == nullptr) {
            throw ConfigError(source_, table_.line, "missing key '" + std::string(key) + "'");
        }
        return *v;
    }

    void require(bool ok, std::string_view key, const char* range, double got) const {
        if (!ok) {
            fail(key, std::string("must be ") + range + ", got " + toml_float(got));
        }
    }

    const toml::Table& table_;
    std::string_view source_;
};

}  // namespace

std::string format_config(const Config& config, std::string_view header_comment) {
    const MapConfig& map = config.map;
    const TerrainConfig& terrain = config.terrain;
    if (terrain.seed >
        static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())) {
        throw std::invalid_argument("format_config: seed is too large for a TOML integer");
    }

    std::string out;
    std::string_view rest = header_comment;
    while (!rest.empty()) {
        const std::size_t end = rest.find('\n');
        out += "# " + std::string(rest.substr(0, end)) + "\n";
        rest = end == std::string_view::npos ? std::string_view{} : rest.substr(end + 1);
    }
    // Not finite only for values parse_config rejects, such as nx = 0.
    if (std::isfinite(map.dx_m())) {
        out += "# cell size dx = " + toml_float(map.dx_m()) + " m\n";
    }

    // A new key must be added here, to the schema above, to parse_config and to
    // the help table (io/settings_help.cpp).
    out += "\n[map]\n";
    out += "width_m = " + toml_float(map.width_m) + "\n";
    out += "nx = " + std::to_string(map.nx) + "\n";
    out += "ny = " + std::to_string(map.ny) + "\n";
    out += "\n[terrain]\n";
    out += "seed = " + std::to_string(terrain.seed) + "\n";
    out += "base_wavelength_m = " + toml_float(terrain.base_wavelength_m) + "\n";
    out += "relief_m = " + toml_float(terrain.relief_m) + "\n";
    out += "octaves = " + std::to_string(terrain.octaves) + "\n";
    out += "lacunarity = " + toml_float(terrain.lacunarity) + "\n";
    out += "gain = " + toml_float(terrain.gain) + "\n";
    out += "\n[boundary]\n";
    const auto edge = [&out](const char* key, EdgeKind kind) {
        out += std::string(key) + " = " + toml_string(edge_kind_name(kind)) + "\n";
    };
    edge("west", config.boundary.west);
    edge("east", config.boundary.east);
    edge("south", config.boundary.south);
    edge("north", config.boundary.north);
    out += "\n[climate]\n";
    out += "rain_m_per_yr = " + toml_float(config.climate.rain_m_per_yr) + "\n";
    out += "\n[time]\n";
    out += "dt_yr = " + toml_float(config.time.dt_yr) + "\n";
    out += "\n[uplift]\n";
    out += "rate_m_per_yr = " + toml_float(config.uplift.rate_m_per_yr) + "\n";
    out += "fade_inland_m = " + toml_float(config.uplift.fade_inland_m) + "\n";
    out += "fade_offshore_m = " + toml_float(config.uplift.fade_offshore_m) + "\n";
    out += "\n[erosion]\n";
    out += "k = " + toml_float(config.erosion.k) + "\n";
    out += "m = " + toml_float(config.erosion.m) + "\n";
    out += "n = " + toml_float(config.erosion.n) + "\n";
    out += "g = " + toml_float(config.erosion.g) + "\n";
    out += "k_sediment = " + toml_float(config.erosion.k_sediment) + "\n";
    out += "g_sediment = " + toml_float(config.erosion.g_sediment) + "\n";
    out += "channel_area_m2 = " + toml_float(config.erosion.channel_area_m2) + "\n";
    out += "gravel_scale_m = " + toml_float(config.erosion.gravel_scale_m) + "\n";
    out += "\n[valley_floors]\n";
    out += "soft_rate_per_yr = " + toml_float(config.floors.soft_rate_per_yr) + "\n";
    out += "hard_rate_per_yr = " + toml_float(config.floors.hard_rate_per_yr) + "\n";
    out += "belt_depths = " + toml_float(config.floors.belt_depths) + "\n";
    out += "\n[hillslope]\n";
    out += "diffusivity_m2_per_yr = " + toml_float(config.hillslope.diffusivity_m2_per_yr) + "\n";
    out += "\n[delta]\n";
    out += "topset_slope = " + toml_float(config.delta.topset_slope) + "\n";
    out += "foreset_slope = " + toml_float(config.delta.foreset_slope) + "\n";
    out += "roughness = " + toml_float(config.delta.roughness) + "\n";
    out += "kept_share = " + toml_float(config.delta.kept_share) + "\n";
    out += "lake_topset_slope = " + toml_float(config.delta.lake_topset_slope) + "\n";
    out += "\n[landslides]\n";
    out += "sediment_slope = " + toml_float(config.landslides.sediment_slope) + "\n";
    out += "soft_rock_slope = " + toml_float(config.landslides.soft_rock_slope) + "\n";
    out += "hard_rock_slope = " + toml_float(config.landslides.hard_rock_slope) + "\n";
    out += "\n[geology]\n";
    const GeologyConfig& geology = config.geology;
    out += "layer_thickness_m = " + toml_float(geology.layer_thickness_m) + "\n";
    out += "hard_fraction = " + toml_float(geology.hard_fraction) + "\n";
    out += "hard_k_factor = " + toml_float(geology.hard_k_factor) + "\n";
    out += "dip_deg = " + toml_float(geology.dip_deg) + "\n";
    out += "dip_direction_deg = " + toml_float(geology.dip_direction_deg) + "\n";
    out += "fold_amplitude_m = " + toml_float(geology.fold_amplitude_m) + "\n";
    out += "fold_wavelength_m = " + toml_float(geology.fold_wavelength_m) + "\n";
    return out;
}

std::string resolved_config_header() {
    return "Resolved config, written by " + version_string();
}

void check_config(const Config& config) {
    constexpr std::string_view source = "settings";
    // What format_config cannot write at all, checked here to name the key.
    const std::array<std::pair<const char*, double>, 37> numbers = {{
        {"[map] width_m", config.map.width_m},
        {"[terrain] base_wavelength_m", config.terrain.base_wavelength_m},
        {"[terrain] relief_m", config.terrain.relief_m},
        {"[terrain] lacunarity", config.terrain.lacunarity},
        {"[terrain] gain", config.terrain.gain},
        {"[climate] rain_m_per_yr", config.climate.rain_m_per_yr},
        {"[time] dt_yr", config.time.dt_yr},
        {"[uplift] rate_m_per_yr", config.uplift.rate_m_per_yr},
        {"[uplift] fade_inland_m", config.uplift.fade_inland_m},
        {"[uplift] fade_offshore_m", config.uplift.fade_offshore_m},
        {"[erosion] k", config.erosion.k},
        {"[erosion] m", config.erosion.m},
        {"[erosion] n", config.erosion.n},
        {"[erosion] g", config.erosion.g},
        {"[erosion] k_sediment", config.erosion.k_sediment},
        {"[erosion] g_sediment", config.erosion.g_sediment},
        {"[erosion] channel_area_m2", config.erosion.channel_area_m2},
        {"[erosion] gravel_scale_m", config.erosion.gravel_scale_m},
        {"[valley_floors] soft_rate_per_yr", config.floors.soft_rate_per_yr},
        {"[valley_floors] hard_rate_per_yr", config.floors.hard_rate_per_yr},
        {"[valley_floors] belt_depths", config.floors.belt_depths},
        {"[hillslope] diffusivity_m2_per_yr", config.hillslope.diffusivity_m2_per_yr},
        {"[delta] topset_slope", config.delta.topset_slope},
        {"[delta] foreset_slope", config.delta.foreset_slope},
        {"[delta] roughness", config.delta.roughness},
        {"[delta] kept_share", config.delta.kept_share},
        {"[delta] lake_topset_slope", config.delta.lake_topset_slope},
        {"[landslides] sediment_slope", config.landslides.sediment_slope},
        {"[landslides] soft_rock_slope", config.landslides.soft_rock_slope},
        {"[landslides] hard_rock_slope", config.landslides.hard_rock_slope},
        {"[geology] layer_thickness_m", config.geology.layer_thickness_m},
        {"[geology] hard_fraction", config.geology.hard_fraction},
        {"[geology] hard_k_factor", config.geology.hard_k_factor},
        {"[geology] dip_deg", config.geology.dip_deg},
        {"[geology] dip_direction_deg", config.geology.dip_direction_deg},
        {"[geology] fold_amplitude_m", config.geology.fold_amplitude_m},
        {"[geology] fold_wavelength_m", config.geology.fold_wavelength_m},
    }};
    for (const auto& [key, value] : numbers) {
        if (!std::isfinite(value)) {
            throw ConfigError(source, 0, std::string(key) + " must be finite");
        }
    }
    constexpr auto max_seed =
        static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max());
    if (config.terrain.seed > max_seed) {
        throw ConfigError(source, 0,
                          "[terrain] seed must be at most " + std::to_string(max_seed));
    }
    try {
        parse_config(format_config(config, ""), source);
    } catch (const ConfigError& error) {
        // Its line number is in text the user never saw.
        throw ConfigError(source, 0, error.message());
    }
}

std::optional<std::string> config_problem(const Config& config) {
    try {
        check_config(config);
    } catch (const ConfigError& error) {
        return error.message();
    }
    return std::nullopt;
}

namespace {

// text with lines, which begin with key, put right after the header of their
// section, if text has that section and not the key. format_config writes a
// header on a line of its own. For records older than a key.
std::string with_keys(const std::string& text, std::string_view header, std::string_view lines) {
    const std::string_view key = lines.substr(0, lines.find(' '));
    const std::size_t at = text.find(header);
    if (at == std::string::npos || text.find(key) != std::string::npos) {
        return text;
    }
    std::string out = text;
    out.insert(at + header.size(), lines);
    return out;
}

}  // namespace

Config parse_stored_config(const std::string& text, std::string_view source,
                           const Config& fallback) {
    // Before S31 there were no fade keys, and the world had no uplift map: no fade.
    const std::string faded =
        with_keys(text, "\n[uplift]\n", "fade_inland_m = 0.0\nfade_offshore_m = 0.0\n");
    // Before S33 sediment was eroded as bedrock. Zeros hold the places, so that
    // the rest of the record is read.
    const std::string layered =
        with_keys(faded, "\n[erosion]\n", "k_sediment = 0.0\ng_sediment = 0.0\n");
    const bool one_material = layered != faded;
    // Before AF1 creep, slides and the river law acted on every dry cell.
    const std::string together = with_keys(layered, "\n[erosion]\n", "channel_area_m2 = 0.0\n");
    // Before S55 rivers cut rock only once all sediment was gone.
    const std::string bare = with_keys(together, "\n[erosion]\n", "gravel_scale_m = 0.0\n");
    // Before S32 there were no deltas: any valid values, so that the rest is read.
    const bool has_delta = bare.find("\n[delta]\n") != std::string::npos;
    const std::string sloped =
        has_delta ? bare : bare + "\n[delta]\ntopset_slope = 1.0\nforeset_slope = 1.0\n";
    // Before S41b the fans were smooth.
    const std::string smooth = with_keys(sloped, "\n[delta]\n", "roughness = 0.0\n");
    // Before AF3 the sea kept all that its fans could hold.
    const std::string kept = with_keys(smooth, "\n[delta]\n", "kept_share = 1.0\n");
    // Before S54 lakes filled level.
    std::string record = with_keys(kept, "\n[delta]\n", "lake_topset_slope = 0.0\n");
    // Before S35 there were no landslides.
    if (record.find("\n[landslides]\n") == std::string::npos) {
        record += "\n[landslides]\nsediment_slope = 0.0\nsoft_rock_slope = 0.0\n"
                  "hard_rock_slope = 0.0\n";
    }
    // Before S56 valleys had no floors.
    const bool has_floors = record.find("\n[valley_floors]\n") != std::string::npos;
    if (!has_floors) {
        // Any valid belt, as for [delta].
        record += "\n[valley_floors]\nsoft_rate_per_yr = 0.0\nhard_rate_per_yr = 0.0\n"
                  "belt_depths = 1.0\n";
    }
    // Before S34 the rock was uniform.
    const bool has_geology = record.find("\n[geology]\n") != std::string::npos;
    if (!has_geology) {
        // Any valid values, as for [delta].
        record +=
            "\n[geology]\nlayer_thickness_m = 100.0\nhard_fraction = 0.0\n"
            "hard_k_factor = 1.0\ndip_deg = 0.0\ndip_direction_deg = 0.0\n"
            "fold_amplitude_m = 0.0\nfold_wavelength_m = 10000.0\n";
    }
    Config config = parse_config(record, source);
    if (!has_delta) {
        config.delta = fallback.delta;
    }
    if (!has_floors) {
        config.floors.belt_depths = fallback.floors.belt_depths;  // with the rates at 0
    }
    if (!has_geology) {
        // Uniform, but with the rest kept: raising hard_fraction then gives layers.
        config.geology = fallback.geology;
        config.geology.hard_fraction = 0.0;
    }
    if (one_material) {
        config.erosion.k_sediment = config.erosion.k;
        config.erosion.g_sediment = config.erosion.g;
    }
    return config;
}

SnapshotSettings settings_from_snapshot(const Snapshot& snapshot, const Config& fallback) {
    std::string problem;
    try {
        const Config stored =
            parse_stored_config(snapshot.config_text, "snapshot config", fallback);
        if (stored.map.nx == snapshot.nx && stored.map.ny == snapshot.ny &&
            stored.map.dx_m() == snapshot.dx_m) {
            return {stored, ""};
        }
        problem = "its grid differs from the snapshot's";
    } catch (const ConfigError& error) {
        problem = error.what();
    }
    Config config = fallback;
    config.map = {snapshot.nx * snapshot.dx_m, snapshot.nx, snapshot.ny};
    return {config,
            "stored config not used (" + problem +
                        "); terrain, boundary, climate, time, uplift, erosion, valley floor, "
                        "hillslope, delta, landslide and geology settings are unchanged"};
}

Config parse_config(std::string_view text, std::string_view source) {
    const toml::Document doc = toml::parse(text, source);
    check_no_unknown(doc, source);
    check_nothing_missing(doc, source);

    Config config;

    const TableReader map(doc, "map", source);
    config.map.width_m = map.positive("width_m");
    config.map.nx = map.small_integer("nx", 2, 16384);
    config.map.ny = map.small_integer("ny", 2, 16384);

    const TableReader terrain(doc, "terrain", source);
    config.terrain.seed = static_cast<std::uint64_t>(
        terrain.integer("seed", 0, std::numeric_limits<std::int64_t>::max()));
    config.terrain.base_wavelength_m = terrain.positive("base_wavelength_m");
    config.terrain.relief_m = terrain.non_negative("relief_m");
    config.terrain.octaves = terrain.small_integer("octaves", 1, 32);
    config.terrain.lacunarity = terrain.greater_than_one("lacunarity");
    config.terrain.gain = terrain.positive_up_to_one("gain");

    const TableReader boundary(doc, "boundary", source);
    config.boundary.west = boundary.edge_kind("west");
    config.boundary.east = boundary.edge_kind("east");
    config.boundary.south = boundary.edge_kind("south");
    config.boundary.north = boundary.edge_kind("north");
    if (config.boundary == BoundaryConfig{}) {  // all four closed
        boundary.fail_table(
            "at least one edge must be \"outlet\": a fully closed map needs evaporation, "
            "which is planned for M6");
    }

    const TableReader climate(doc, "climate", source);
    config.climate.rain_m_per_yr = climate.non_negative("rain_m_per_yr");

    const TableReader time(doc, "time", source);
    config.time.dt_yr = time.positive("dt_yr");

    const TableReader uplift(doc, "uplift", source);
    config.uplift.rate_m_per_yr = uplift.non_negative("rate_m_per_yr");
    config.uplift.fade_inland_m = uplift.non_negative("fade_inland_m");
    config.uplift.fade_offshore_m = uplift.non_negative("fade_offshore_m");

    const TableReader erosion(doc, "erosion", source);
    config.erosion.k = erosion.non_negative("k");
    config.erosion.m = erosion.between("m", 0.0, 2.0);
    config.erosion.n = erosion.between("n", 0.5, 4.0);
    config.erosion.g = erosion.between("g", 0.0, max_deposition_g);
    config.erosion.k_sediment = erosion.non_negative("k_sediment");
    config.erosion.g_sediment = erosion.between("g_sediment", 0.0, max_deposition_g);
    config.erosion.channel_area_m2 = erosion.non_negative("channel_area_m2");
    config.erosion.gravel_scale_m = erosion.between("gravel_scale_m", 0.0, max_gravel_scale_m);
    if (config.erosion.keeps_gravel() && config.erosion.k_sediment == 0.0) {
        erosion.fail("gravel_scale_m",
                     "needs k_sediment above 0: rivers would never take the gravel away");
    }

    const TableReader floors(doc, "valley_floors", source);
    config.floors.soft_rate_per_yr =
        floors.between("soft_rate_per_yr", 0.0, max_floor_rate_per_yr);
    config.floors.hard_rate_per_yr =
        floors.between("hard_rate_per_yr", 0.0, max_floor_rate_per_yr);
    config.floors.belt_depths = floors.positive_up_to("belt_depths", max_belt_depths);
    if ((config.floors.soft_rate_per_yr > 0.0) != (config.floors.hard_rate_per_yr > 0.0)) {
        floors.fail("hard_rate_per_yr",
                    "and soft_rate_per_yr must both be 0 (no floors) or both be above 0");
    }

    const TableReader hillslope(doc, "hillslope", source);
    config.hillslope.diffusivity_m2_per_yr = hillslope.non_negative("diffusivity_m2_per_yr");

    const TableReader delta(doc, "delta", source);
    config.delta.topset_slope = delta.between("topset_slope", min_delta_slope, max_topset_slope);
    config.delta.foreset_slope =
        delta.between("foreset_slope", min_delta_slope, max_foreset_slope);
    config.delta.roughness = delta.between("roughness", 0.0, max_delta_roughness);
    config.delta.kept_share = delta.between("kept_share", 0.0, 1.0);
    config.delta.lake_topset_slope = delta.between("lake_topset_slope", 0.0, max_topset_slope);

    const TableReader landslides(doc, "landslides", source);
    config.landslides.sediment_slope =
        landslides.between("sediment_slope", 0.0, max_landslide_slope);
    config.landslides.soft_rock_slope =
        landslides.between("soft_rock_slope", 0.0, max_landslide_slope);
    config.landslides.hard_rock_slope =
        landslides.between("hard_rock_slope", 0.0, max_landslide_slope);

    const TableReader geology(doc, "geology", source);
    config.geology.layer_thickness_m = geology.positive("layer_thickness_m");
    config.geology.hard_fraction = geology.between("hard_fraction", 0.0, 1.0);
    config.geology.hard_k_factor = geology.positive_up_to_one("hard_k_factor");
    config.geology.dip_deg = geology.between("dip_deg", 0.0, max_dip_deg);
    config.geology.dip_direction_deg = geology.between("dip_direction_deg", 0.0, 360.0);
    config.geology.fold_amplitude_m = geology.non_negative("fold_amplitude_m");
    config.geology.fold_wavelength_m = geology.positive("fold_wavelength_m");

    return config;
}

Config load_config(const std::filesystem::path& path) {
    const std::string source = path.string();
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        throw ConfigError(source, 0, "cannot open file");
    }
    // istream::read turns stream-buffer failures (e.g. path is a directory)
    // into badbit.
    std::string text;
    std::array<char, 4096> chunk{};
    while (in) {
        in.read(chunk.data(), static_cast<std::streamsize>(chunk.size()));
        text.append(chunk.data(), static_cast<std::size_t>(in.gcount()));
    }
    if (in.bad()) {
        throw ConfigError(source, 0, "error reading file");
    }
    return parse_config(text, source);
}

}  // namespace lm
