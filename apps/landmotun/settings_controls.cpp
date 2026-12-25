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

// A generated world takes the uplift rate and the rain as its forcing; that of the world on
// screen is changed in the panel behind the bar's button (forcing_panel.hpp).
void uplift_rows(lm::UpliftConfig& uplift) {
    ImGui::SeparatorText("Uplift of a new map");
    number_row("uplift", "rate_m_per_yr", uplift.rate_m_per_yr);
    number_row("uplift", "fade_inland_m", uplift.fade_inland_m);
    number_row("uplift", "fade_offshore_m", uplift.fade_offshore_m);
}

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

void settings_section(lm::Config& settings) {
    ImGui::PushItemWidth(ImGui::GetFontSize() * input_width);
    map_rows(settings.map);
    terrain_rows(settings.terrain);
    boundary_rows(settings.boundary);
    ImGui::SeparatorText("Climate settings");
    number_row("climate", "rain_m_per_yr", settings.climate.rain_m_per_yr);
    uplift_rows(settings.uplift);
    geology_rows(settings.geology);
    ImGui::PopItemWidth();
}

void scale_rows(double& exaggeration, lm::Look& look) {
    exaggeration_row(exaggeration);
    look_row(look);
}
