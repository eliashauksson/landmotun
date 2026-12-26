// Reading the config text of a snapshot, which may be older than the keys of today
// (io/config.hpp).

#include <cstddef>
#include <string>
#include <string_view>

#include "io/config.hpp"

namespace lm {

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
    // Before S61 no ground sank. Any valid values for the three others, as for [delta].
    const std::string unsunk = with_keys(
        faded, "\n[uplift]\n",
        "sinking_share = 0.0\nsmoothing_m = 0.0\nfull_rise_height_m = 1.0\n"
        "full_sinking_depth_m = 1.0\n");
    const bool without_sinking = unsunk != faded;
    // Before S33 sediment was eroded as bedrock. Zeros hold the places, so that
    // the rest of the record is read.
    const std::string layered =
        with_keys(unsunk, "\n[erosion]\n", "k_sediment = 0.0\ng_sediment = 0.0\n");
    const bool one_material = layered != unsunk;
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
    // Before S62 the sea stood still.
    const bool has_sea = record.find("\n[sea]\n") != std::string::npos;
    if (!has_sea) {
        // Any valid lengths, as for [delta].
        record += "\n[sea]\nfall_m = 0.0\nfall_yr = 1.0\nrise_yr = 1.0\nhigh_yr = 0.0\n";
    }
    Config config = parse_config(record, source);
    if (without_sinking) {  // with the share at 0
        config.uplift.smoothing_m = fallback.uplift.smoothing_m;
        config.uplift.full_rise_height_m = fallback.uplift.full_rise_height_m;
        config.uplift.full_sinking_depth_m = fallback.uplift.full_sinking_depth_m;
    }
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
    if (!has_sea) {
        config.sea = fallback.sea;
        config.sea.fall_m = 0.0;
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
        problem = "its grid differs from the world's";
    } catch (const ConfigError& error) {
        problem = error.what();
    }
    Config config = fallback;
    config.map = {snapshot.nx * snapshot.dx_m, snapshot.nx, snapshot.ny};
    return {config,
            "The settings saved with this world were not used (" + problem +
                "). The app keeps its own, except for the size of the map"};
}

}  // namespace lm
