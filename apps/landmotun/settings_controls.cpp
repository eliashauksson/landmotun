#include "settings_controls.hpp"

#include <cmath>
#include <initializer_list>

#include <imgui.h>

#include "help.hpp"

namespace {

void edge_combo(const char* label, lm::EdgeKind& kind) {
    if (ImGui::BeginCombo(label, lm::edge_kind_name(kind))) {
        for (const lm::EdgeKind choice : {lm::EdgeKind::outlet, lm::EdgeKind::closed}) {
            if (ImGui::Selectable(lm::edge_kind_name(choice), choice == kind)) {
                kind = choice;
            }
        }
        ImGui::EndCombo();
    }
    help_marker("boundary", label);
}

// A number of the config table section, labelled with its key.
void number_row(const char* section, const char* key, double& value) {
    // %.10g: the default %.6f would show rounded values.
    ImGui::InputDouble(key, &value, 0.0, 0.0, "%.10g");
    help_marker(section, key);
}

void count_row(const char* section, const char* key, int& value) {
    ImGui::InputInt(key, &value);
    help_marker(section, key);
}

void map_rows(lm::MapConfig& map) {
    ImGui::SeparatorText("Map settings");
    number_row("map", "width_m", map.width_m);
    count_row("map", "nx", map.nx);
    count_row("map", "ny", map.ny);
    if (map.nx > 0 && map.ny > 0) {
        const double dx = map.dx_m();
        ImGui::Text("dx %.6g m, map %.6g x %.6g km", dx, map.nx * dx / 1000.0,
                    map.ny * dx / 1000.0);
    } else {
        ImGui::TextDisabled("dx -");
    }
}

void terrain_rows(lm::TerrainConfig& terrain) {
    ImGui::SeparatorText("Terrain settings");
    ImGui::InputScalar("seed", ImGuiDataType_U64, &terrain.seed);
    help_marker("terrain", "seed");
    number_row("terrain", "base_wavelength_m", terrain.base_wavelength_m);
    number_row("terrain", "relief_m", terrain.relief_m);
    count_row("terrain", "octaves", terrain.octaves);
    number_row("terrain", "lacunarity", terrain.lacunarity);
    number_row("terrain", "gain", terrain.gain);
}

void boundary_rows(lm::BoundaryConfig& boundary) {
    ImGui::SeparatorText("Boundary settings");
    edge_combo("west", boundary.west);
    edge_combo("east", boundary.east);
    edge_combo("south", boundary.south);
    edge_combo("north", boundary.north);
}

// Play and Step read dt_yr, [erosion], [valley_floors], [hillslope], [delta] and
// [landslides]. A
// generated world takes the uplift rate and the rain as its forcing; for a world
// already there, the Run section's Apply buttons queue them. k is in
// m^(1 - 2m) per year, for any n.
void time_and_uplift_rows(lm::Config& settings, bool run_locked) {
    ImGui::SeparatorText("Time and uplift settings");
    ImGui::BeginDisabled(run_locked);
    number_row("time", "dt_yr", settings.time.dt_yr);
    ImGui::EndDisabled();
    number_row("uplift", "rate_m_per_yr", settings.uplift.rate_m_per_yr);
    number_row("uplift", "fade_inland_m", settings.uplift.fade_inland_m);
    number_row("uplift", "fade_offshore_m", settings.uplift.fade_offshore_m);
}

// The tables a run reads when it starts.
void process_rows(lm::Config& settings, bool run_locked) {
    ImGui::SeparatorText("Erosion settings");
    ImGui::BeginDisabled(run_locked);
    number_row("erosion", "k", settings.erosion.k);
    number_row("erosion", "m", settings.erosion.m);
    number_row("erosion", "n", settings.erosion.n);
    number_row("erosion", "g", settings.erosion.g);
    number_row("erosion", "k_sediment", settings.erosion.k_sediment);
    number_row("erosion", "g_sediment", settings.erosion.g_sediment);
    number_row("erosion", "channel_area_m2", settings.erosion.channel_area_m2);
    number_row("erosion", "gravel_scale_m", settings.erosion.gravel_scale_m);
    ImGui::EndDisabled();

    ImGui::SeparatorText("Valley floor settings");
    ImGui::BeginDisabled(run_locked);
    number_row("valley_floors", "soft_rate_per_yr", settings.floors.soft_rate_per_yr);
    number_row("valley_floors", "hard_rate_per_yr", settings.floors.hard_rate_per_yr);
    number_row("valley_floors", "belt_depths", settings.floors.belt_depths);
    ImGui::EndDisabled();

    ImGui::SeparatorText("Hillslope settings");
    ImGui::BeginDisabled(run_locked);
    number_row("hillslope", "diffusivity_m2_per_yr", settings.hillslope.diffusivity_m2_per_yr);
    ImGui::EndDisabled();

    ImGui::SeparatorText("Delta settings");
    ImGui::BeginDisabled(run_locked);
    number_row("delta", "topset_slope", settings.delta.topset_slope);
    number_row("delta", "foreset_slope", settings.delta.foreset_slope);
    number_row("delta", "roughness", settings.delta.roughness);
    number_row("delta", "kept_share", settings.delta.kept_share);
    number_row("delta", "lake_topset_slope", settings.delta.lake_topset_slope);
    ImGui::EndDisabled();

    ImGui::SeparatorText("Landslide settings");
    ImGui::BeginDisabled(run_locked);
    number_row("landslides", "sediment_slope", settings.landslides.sediment_slope);
    number_row("landslides", "soft_rock_slope", settings.landslides.soft_rock_slope);
    number_row("landslides", "hard_rock_slope", settings.landslides.hard_rock_slope);
    ImGui::EndDisabled();
}

// Read by Generate only, so never locked.
void geology_rows(lm::GeologyConfig& geology) {
    ImGui::SeparatorText("Geology settings");
    number_row("geology", "layer_thickness_m", geology.layer_thickness_m);
    number_row("geology", "hard_fraction", geology.hard_fraction);
    number_row("geology", "hard_k_factor", geology.hard_k_factor);
    number_row("geology", "dip_deg", geology.dip_deg);
    number_row("geology", "dip_direction_deg", geology.dip_direction_deg);
    number_row("geology", "fold_amplitude_m", geology.fold_amplitude_m);
    number_row("geology", "fold_wavelength_m", geology.fold_wavelength_m);
}

constexpr double min_exaggeration = 1.0;
constexpr double max_exaggeration = 20.0;

// AlwaysClamp also limits a value typed in (Ctrl+click on the slider). ImGui
// rounds a dragged value to the shown decimal but not a typed one, so that is
// done here: a value shown as 1.0 is exactly 1.
void exaggeration_row(double& exaggeration) {
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * input_width);
    ImGui::SliderScalar("vertical exaggeration", ImGuiDataType_Double, &exaggeration,
                        &min_exaggeration, &max_exaggeration, "%.1fx",
                        ImGuiSliderFlags_Logarithmic | ImGuiSliderFlags_AlwaysClamp);
    help_marker("view", "vertical exaggeration");
    exaggeration = std::round(exaggeration * 10.0) / 10.0;
    if (ImGui::Button("True scale (1x)")) {
        exaggeration = 1.0;
    }
}

void look_row(lm::Look& look) {
    for (const lm::Look value : {lm::Look::accurate, lm::Look::scenic}) {
        if (ImGui::RadioButton(lm::look_name(value), look == value)) {
            look = value;
        }
        ImGui::SameLine();
    }
    ImGui::TextUnformatted("look");
    help_marker("view", "look");
}

}  // namespace

void settings_section(lm::Config& settings, bool run_locked) {
    ImGui::PushItemWidth(ImGui::GetFontSize() * input_width);
    map_rows(settings.map);
    terrain_rows(settings.terrain);
    boundary_rows(settings.boundary);
    ImGui::SeparatorText("Climate settings");
    number_row("climate", "rain_m_per_yr", settings.climate.rain_m_per_yr);
    time_and_uplift_rows(settings, run_locked);
    process_rows(settings, run_locked);
    geology_rows(settings.geology);
    ImGui::PopItemWidth();
}

void scale_rows(double& exaggeration, lm::Look& look) {
    exaggeration_row(exaggeration);
    look_row(look);
}
