#include "controls.hpp"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <exception>
#include <filesystem>
#include <functional>
#include <stdexcept>
#include <utility>
#include <vector>

#include <imgui.h>
#include <imgui_stdlib.h>

#include "core/units.hpp"
#include "help.hpp"
#include "io/config.hpp"
#include "io/png.hpp"
#include "io/preview.hpp"
#include "io/screenshot.hpp"
#include "io/snapshot.hpp"
#include "io/toml_write.hpp"
#include "render/gl_context.hpp"
#include "session/failure.hpp"
#include "sim/drainage.hpp"
#include "sim/flow.hpp"
#include "sim/geology.hpp"
#include "sim/hillshade.hpp"
#include "sim/uplift.hpp"

namespace {

namespace fs = std::filesystem;

// In font sizes, like input_width.
constexpr float path_width = 24.0f;
constexpr float text_width = 30.0f;

constexpr double min_exaggeration = 1.0;
constexpr double max_exaggeration = 20.0;

std::string save(const ControlsState& state) {
    const fs::path path = state.snapshot_path;
    if (!path.parent_path().empty()) {
        fs::create_directories(path.parent_path());
    }
    // As `lmcli route --save`: the water goes along as records, for scripts.
    lm::Snapshot snapshot = lm::to_snapshot(state.map.world, state.map.config_text);
    lm::add_drainage_fields(snapshot, state.map.water->drainage);
    lm::add_lake_depth_field(snapshot, state.map.water->fill);
    lm::write_snapshot(path, snapshot);
    // While a run plays, the map is the last picture of it.
    return "saved " + path.string() + " (at " +
           lm::toml_float(state.map.world.time_s / lm::seconds_per_year) + " yr)";
}

std::string export_files(const ControlsState& state) {
    const lm::Field2D<double>& z = state.map.elevation;
    // The same files as `lmcli generate`, plus sediment.pgm if there is sediment.
    lm::write_exports(state.export_dir, z, state.map.world.sediment, lm::hillshade(z),
                      state.map.config_text);
    return "exported to " + state.export_dir;
}

std::string screenshot(const ControlsState& state, const ViewState& views,
                       lm::ViewportPx viewport) {
    const std::time_t now = std::time(nullptr);
    std::tm local{};
    if (localtime_r(&now, &local) == nullptr) {
        throw std::runtime_error("the local time is not available");
    }
    const std::vector<std::uint8_t> pixels =
        lm::flip_rows(lm::read_framebuffer_rgb(viewport.width, viewport.height), viewport.width,
                      viewport.height, 3);
    const fs::path folder = state.screenshot_dir;
    fs::create_directories(folder);
    const fs::path path = lm::unused_path(
        folder, lm::screenshot_file_name(local, views.mode == ViewMode::terrain_3d,
                                         views.exaggeration));
    lm::write_png8(path, viewport.width, viewport.height, 3, pixels);
    return "screenshot " + path.string();
}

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

// An overlay's name in the combo.
const char* overlay_name(lm::Overlay overlay) {
    switch (overlay) {
        case lm::Overlay::off: return "off";
        case lm::Overlay::rivers: return "rivers";
        case lm::Overlay::log_area: return "log drainage area";
        case lm::Overlay::uplift: return "uplift factor";
        case lm::Overlay::sediment: return "sediment";
        case lm::Overlay::hardness: return "rock hardness";
    }
    return "?";
}

// The smallest area that counts as a river, on a logarithmic slider from one
// cell to the map's largest area, with the discharge that area has.
void river_threshold_row(lm::MapRenderer& renderer, const lm::MapData& map) {
    const double cell_km2 = renderer.extent().dx * renderer.extent().dx / 1e6;
    const double largest_km2 = renderer.max_drainage_area_m2() / 1e6;
    double threshold_km2 = renderer.river_threshold_m2() / 1e6;
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * input_width);
    // %.6g: ImGui rounds to the shown digits, and with fewer a logarithmic
    // slider cannot reach areas below 0.001 km2.
    if (ImGui::SliderScalar("river threshold", ImGuiDataType_Double, &threshold_km2, &cell_km2,
                            &largest_km2, "%.6g km2",
                            ImGuiSliderFlags_Logarithmic | ImGuiSliderFlags_AlwaysClamp) &&
        threshold_km2 > 0.0) {
        renderer.set_river_threshold_m2(threshold_km2 * 1e6);
    }
    help_marker("view", "river threshold");
    ImGui::Text("rivers carry at least %.3g m3/s",
                renderer.river_threshold_m2() * (map.world.forcing.rain_m_per_yr / lm::seconds_per_year));
}

// Whether the 2D view paints sea and lakes, and a summary of the lakes. The 3D
// view always draws them.
void water_rows(lm::MapRenderer& renderer, const lm::MapData& map) {
    ImGui::BeginDisabled(!renderer.has_water_overlay());
    bool show = renderer.show_water();
    if (ImGui::Checkbox("Show sea and lakes", &show)) {
        renderer.set_show_water(show);
    }
    help_marker("view", "Show sea and lakes");
    ImGui::EndDisabled();
    if (!renderer.has_water_overlay()) {
        ImGui::TextDisabled("no water overlay: the GPU could not hold it");
    }
    if (map.lakes.cells == 0) {
        ImGui::Text("no lakes");
    } else {
        ImGui::Text("lakes: %zu cells, %.4g km2, up to %.1f m deep", map.lakes.cells,
                    map.lakes.area_m2 / 1e6, map.lakes.max_depth_m);
    }
}

// Whether an overlay can be chosen: the drainage ones need the area texture, the
// uplift map, the sediment and the hardness their own.
bool overlay_available(const lm::MapRenderer& renderer, lm::Overlay overlay) {
    switch (overlay) {
        case lm::Overlay::off: return true;
        case lm::Overlay::rivers:
        case lm::Overlay::log_area: return renderer.has_drainage_overlay();
        case lm::Overlay::uplift: return renderer.has_uplift_overlay();
        case lm::Overlay::sediment: return renderer.has_sediment_overlay();
        case lm::Overlay::hardness: return renderer.has_hardness_overlay();
    }
    return false;
}

// The overlay and its settings, for both views. The 3D view draws only the
// rivers.
void drainage_rows(lm::MapRenderer& renderer, const lm::MapData& map, ViewMode mode) {
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * input_width);
    if (ImGui::BeginCombo("overlay", overlay_name(renderer.overlay()))) {
        for (const lm::Overlay choice :
             {lm::Overlay::off, lm::Overlay::rivers, lm::Overlay::log_area, lm::Overlay::uplift,
              lm::Overlay::sediment, lm::Overlay::hardness}) {
            ImGui::BeginDisabled(!overlay_available(renderer, choice));
            if (ImGui::Selectable(overlay_name(choice), choice == renderer.overlay())) {
                renderer.set_overlay(choice);
            }
            ImGui::EndDisabled();
        }
        ImGui::EndCombo();
    }
    help_marker("view", "overlay");
    if (renderer.overlay() == lm::Overlay::rivers) {
        river_threshold_row(renderer, map);
    } else if (renderer.overlay() == lm::Overlay::log_area) {
        if (mode == ViewMode::terrain_3d) {
            ImGui::TextDisabled("log drainage area is drawn in 2D only");
        } else {
            ImGui::Text("colour: %.3g km2 (purple) to %.3g km2 (yellow)",
                        renderer.extent().dx * renderer.extent().dx / 1e6,
                        renderer.max_drainage_area_m2() / 1e6);
        }
    } else if (renderer.overlay() == lm::Overlay::uplift) {
        if (mode == ViewMode::terrain_3d) {
            ImGui::TextDisabled("the uplift factor is drawn in 2D only");
        } else {
            ImGui::Text("colour: 0 (purple) to 1 (yellow) of the uplift rate");
        }
    } else if (renderer.overlay() == lm::Overlay::sediment) {
        if (mode == ViewMode::terrain_3d) {
            ImGui::TextDisabled("in 3D, sediment shows as a sand tint");
        } else {
            ImGui::Text("colour: %.3g m or less (purple) to %.3g m or more (yellow)",
                        lm::sediment_scale_low_m, lm::sediment_scale_high_m);
        }
    } else if (renderer.overlay() == lm::Overlay::hardness) {
        if (mode == ViewMode::terrain_3d) {
            ImGui::TextDisabled("the rock's hardness is drawn in 2D only");
        } else {
            ImGui::Text("colour: hard rock (yellow), other rock (purple)");
        }
    }
    if (!renderer.has_drainage_overlay()) {
        ImGui::TextDisabled("no drainage overlay: the GPU could not hold it");
    }
    if (!renderer.has_uplift_overlay()) {
        ImGui::TextDisabled("no uplift map: this world has none, or the GPU could not hold it");
    }
    if (!renderer.has_sediment_overlay()) {
        ImGui::TextDisabled("no sediment overlay or tint: the GPU could not hold it");
    }
    if (!renderer.has_hardness_overlay()) {
        ImGui::TextDisabled("no rock hardness: the rock is uniform, or the GPU could not hold it");
    }
}

void info_section(lm::MapRenderer& renderer, const lm::MapData& map, ViewState& views,
                  lm::ViewportPx viewport, bool& screenshot_requested, bool& help_open) {
    const lm::MapExtent& extent = renderer.extent();
    const float fps = ImGui::GetIO().Framerate;  // averaged over recent frames
    ImGui::Text("%.1f fps (%.2f ms per frame, vsync)", static_cast<double>(fps),
                fps > 0.0f ? 1000.0 / static_cast<double>(fps) : 0.0);
    ImGui::Text("%d x %d cells, dx %.6g m", extent.nx, extent.ny, extent.dx);
    ImGui::Text("elevation %.1f to %.1f m", renderer.min_elevation_m(),
                renderer.max_elevation_m());

    if (ImGui::RadioButton("2D", views.mode == ViewMode::map_2d)) {
        views.mode = ViewMode::map_2d;
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(!views.has_depth);
    if (ImGui::RadioButton("3D", views.mode == ViewMode::terrain_3d)) {
        views.mode = ViewMode::terrain_3d;
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::TextDisabled("(V)");
    if (!views.has_depth) {
        ImGui::TextDisabled("no 3D: the window has no depth buffer");
    }
    if (ImGui::Button("Screenshot (F12)")) {
        screenshot_requested = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("Help (F1)")) {
        help_open = !help_open;
    }

    if (views.mode == ViewMode::map_2d) {
        ImGui::Text("%.4g m per pixel", views.flat.metres_per_pixel);
        if (ImGui::Button("Fit (Home)")) {
            views.flat = lm::fit_view(extent, viewport);
        }
        water_rows(renderer, map);
        drainage_rows(renderer, map, views.mode);
        return;
    }
    // A camera not yet fitted (just switched to 3D) is fitted before drawing.
    const lm::OrbitCamera& camera = views.camera;
    ImGui::Text("azimuth %.0f, elevation %.0f deg, distance %.4g km", camera.azimuth_deg,
                camera.elevation_deg, camera.distance_m / 1000.0);
    const int stride = lm::mesh_stride(extent.nx, extent.ny);
    ImGui::Text("mesh %d x %d vertices (stride %d)", lm::mesh_vertices(extent.nx, stride),
                lm::mesh_vertices(extent.ny, stride), stride);
    exaggeration_row(views.exaggeration);
    drainage_rows(renderer, map, views.mode);
    if (ImGui::Button("Fit (Home)")) {
        fit_camera(views, map.water->fill.filled, renderer, viewport);
    }
    ImGui::TextDisabled("drag: orbit, right-drag: pan, wheel: zoom");
}

// A probe line: a value to read, then every digit needed to give back the same
// double, written as Python prints it, to compare with a script.
void probe_value(const char* label, double shown, const char* unit, double exact,
                 const char* exact_unit) {
    ImGui::Text("%s %.6g %s  (%s%s)", label, shown, unit, lm::python_float(exact).c_str(),
                exact_unit);
}

// The rock at the bedrock's surface under cell k, one probe line.
void rock_line(const lm::World& world, std::size_t k) {
    if (world.geology.uniform()) {
        ImGui::Text("rock: uniform");
        return;
    }
    const double factor = lm::rock_k_factor_at(world.bedrock, world.geology, k);
    ImGui::Text("rock: %s, %.3g of k", lm::is_hard_rock(factor) ? "hard" : "soft", factor);
}

// Always nine lines, so the panel does not jump as the mouse moves.
void probe_section(const lm::MapExtent& extent, const lm::MapData& map, ViewMode mode,
                   std::optional<lm::WorldPoint> pointer) {
    ImGui::SeparatorText("Probe");
    std::optional<lm::CellIndex> cell;
    if (pointer) {
        cell = lm::cell_at(extent, *pointer);
    }
    if (!cell) {
        ImGui::TextDisabled(mode == ViewMode::map_2d ? "cell: pointer is not over the map"
                                                     : "cell: the probe works in 2D only");
        for (const char* label : {"x, y:", "elevation:", "bedrock + sediment:", "lake depth:",
                                  "area:", "discharge:", "flow:", "uplift:", "rock:"}) {
            ImGui::TextDisabled("%s", label);
        }
        return;
    }
    const int i = cell->i;
    const int j = cell->j;
    // The double fields, never the float32 textures.
    const double z = map.elevation.at(i, j);
    ImGui::Text("cell (%d, %d)", i, j);
    ImGui::Text("x %.3f km, y %.3f km", pointer->x / 1000.0, pointer->y / 1000.0);
    ImGui::Text("elevation %.2f m  (%s)", z, lm::python_float(z).c_str());
    ImGui::Text("bedrock %.2f m + sediment %.4g m", map.world.bedrock.at(i, j),
                map.world.sediment.at(i, j));

    const bool sea = map.water->fill.sea.at(i, j) != 0;
    const double depth = map.water->fill.lake_depth.at(i, j);
    if (sea) {
        ImGui::Text("lake depth: sea");
    } else if (depth > 0.0) {
        probe_value("lake depth", depth, "m", depth, "");
    } else {
        ImGui::Text("lake depth: none");
    }
    const double area = map.water->drainage.area_m2.at(i, j);
    // The exact number is in m^2, as snapshots hold it.
    probe_value("area", area / 1e6, "km2", area, " m2");
    const double discharge = map.water->drainage.discharge_m3_s.at(i, j);
    probe_value("discharge", discharge, "m3/s", discharge, "");

    const lm::FlowDirection flow = lm::flow_direction(map.water->routing.receiver, i, j);
    if (flow == lm::FlowDirection::none) {
        // Only base-level cells are their own receivers.
        ImGui::Text("flow: ends here (%s)", sea ? "sea" : "outlet");
    } else {
        ImGui::Text("flow: %s", lm::flow_direction_name(flow));
    }

    // The world's rate as this cell rises at it: CellRise given one year.
    const lm::CellRise rate(map.world.forcing.uplift_m_per_yr, map.world.uplift_factor,
                            map.water->fill);
    const std::size_t k = map.elevation.index(i, j);
    if (map.world.uplift_factor.empty()) {
        ImGui::Text("uplift: %.6g m/yr (no map)", rate(k));
    } else {
        ImGui::Text("uplift: %.3g of the rate, %.6g m/yr", map.world.uplift_factor.at(i, j),
                    rate(k));
    }
    rock_line(map.world, k);
}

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

// run_locked: the settings a run reads when it starts cannot be edited.
void settings_section(lm::Config& settings, bool run_locked) {
    lm::MapConfig& map = settings.map;
    lm::TerrainConfig& terrain = settings.terrain;
    ImGui::PushItemWidth(ImGui::GetFontSize() * input_width);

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

    ImGui::SeparatorText("Terrain settings");
    ImGui::InputScalar("seed", ImGuiDataType_U64, &terrain.seed);
    help_marker("terrain", "seed");
    number_row("terrain", "base_wavelength_m", terrain.base_wavelength_m);
    number_row("terrain", "relief_m", terrain.relief_m);
    count_row("terrain", "octaves", terrain.octaves);
    number_row("terrain", "lacunarity", terrain.lacunarity);
    number_row("terrain", "gain", terrain.gain);

    ImGui::SeparatorText("Boundary settings");
    lm::BoundaryConfig& boundary = settings.boundary;
    edge_combo("west", boundary.west);
    edge_combo("east", boundary.east);
    edge_combo("south", boundary.south);
    edge_combo("north", boundary.north);

    ImGui::SeparatorText("Climate settings");
    number_row("climate", "rain_m_per_yr", settings.climate.rain_m_per_yr);

    // Play and Step read dt_yr, [erosion], [hillslope], [delta] and
    // [landslides]. A generated world takes the uplift rate and the rain as its
    // forcing; for a world already there, the
    // Run section's Apply buttons queue them. k is in m^(1 - 2m) per year, for
    // any n.
    ImGui::SeparatorText("Time and uplift settings");
    ImGui::BeginDisabled(run_locked);
    number_row("time", "dt_yr", settings.time.dt_yr);
    ImGui::EndDisabled();
    number_row("uplift", "rate_m_per_yr", settings.uplift.rate_m_per_yr);
    number_row("uplift", "fade_inland_m", settings.uplift.fade_inland_m);
    number_row("uplift", "fade_offshore_m", settings.uplift.fade_offshore_m);

    ImGui::SeparatorText("Erosion settings");
    ImGui::BeginDisabled(run_locked);
    number_row("erosion", "k", settings.erosion.k);
    number_row("erosion", "m", settings.erosion.m);
    number_row("erosion", "n", settings.erosion.n);
    number_row("erosion", "g", settings.erosion.g);
    number_row("erosion", "k_sediment", settings.erosion.k_sediment);
    number_row("erosion", "g_sediment", settings.erosion.g_sediment);
    ImGui::EndDisabled();

    ImGui::SeparatorText("Hillslope settings");
    ImGui::BeginDisabled(run_locked);
    number_row("hillslope", "diffusivity_m2_per_yr", settings.hillslope.diffusivity_m2_per_yr);
    ImGui::EndDisabled();

    ImGui::SeparatorText("Delta settings");
    ImGui::BeginDisabled(run_locked);
    number_row("delta", "topset_slope", settings.delta.topset_slope);
    number_row("delta", "foreset_slope", settings.delta.foreset_slope);
    ImGui::EndDisabled();

    ImGui::SeparatorText("Landslide settings");
    ImGui::BeginDisabled(run_locked);
    number_row("landslides", "sediment_slope", settings.landslides.sediment_slope);
    number_row("landslides", "soft_rock_slope", settings.landslides.soft_rock_slope);
    number_row("landslides", "hard_rock_slope", settings.landslides.hard_rock_slope);
    ImGui::EndDisabled();

    geology_rows(settings.geology);

    ImGui::PopItemWidth();
}

void generate_row(ControlsState& state) {
    std::string problem;
    try {
        lm::check_config(state.settings);
    } catch (const lm::ConfigError& error) {
        problem = error.message();
    }
    ImGui::BeginDisabled(!problem.empty() || state.run.status.busy);
    if (ImGui::Button("Generate")) {
        generate_action(state);
    }
    ImGui::EndDisabled();
    if (state.generate_seconds) {
        ImGui::SameLine();
        ImGui::Text("generated in %.3f s", *state.generate_seconds);
    }
    if (!problem.empty()) {
        ImGui::TextColored(error_colour, "%s", problem.c_str());
    }
}

void files_section(ControlsState& state) {
    ImGui::SeparatorText("Files");
    ImGui::PushItemWidth(ImGui::GetFontSize() * path_width);
    ImGui::InputText("snapshot", &state.snapshot_path);
    // Not while a new map is made: Save could overwrite the file being loaded.
    ImGui::BeginDisabled(state.run.status.busy);
    if (ImGui::Button("Save")) {
        save_action(state);
    }
    ImGui::SameLine();
    if (ImGui::Button("Load")) {
        load_action(state);
    }
    ImGui::EndDisabled();
    ImGui::InputText("export folder", &state.export_dir);
    if (ImGui::Button("Export")) {
        export_action(state);
    }
    ImGui::PopItemWidth();

    if (!state.status.empty()) {
        ImGui::Separator();
        if (state.status_is_error) {
            ImGui::PushStyleColor(ImGuiCol_Text, error_colour);
        }
        ImGui::TextUnformatted(state.status.c_str());
        if (state.status_is_error) {
            ImGui::PopStyleColor();
        }
    }
}

// The value of heights under a point, or under the nearest cell for a point
// outside the map. From the double field.
double height_at(const lm::Field2D<double>& heights, const lm::MapExtent& extent,
                 lm::WorldPoint point) {
    const lm::CellIndex cell = lm::anchor_cell(extent, point);
    return heights.at(cell.i, cell.j);
}

}  // namespace

void seat_target(ViewState& views, const lm::Field2D<double>& surface,
                 const lm::MapExtent& extent) {
    views.target_level_m =
        height_at(surface, extent, {views.camera.target.x, views.camera.target.y});
}

void fit_camera(ViewState& views, const lm::Field2D<double>& surface,
                const lm::MapRenderer& renderer, lm::ViewportPx viewport) {
    const lm::MapExtent& extent = renderer.extent();
    // The ground at the map centre, where fit_orbit puts the target.
    const double level = height_at(surface, extent, lm::map_centre(extent));
    views.camera = lm::fit_orbit(
        extent,
        lm::shown_heights({renderer.min_elevation_m(), renderer.max_elevation_m()},
                          views.exaggeration),
        lm::shown_height(level, views.exaggeration),
        static_cast<double>(viewport.width) / static_cast<double>(viewport.height));
    views.camera_fitted = true;
    views.target_level_m = level;
}

void update_camera(ViewState& views, const lm::Field2D<double>& surface,
                   const lm::MapRenderer& renderer, lm::ViewportPx viewport) {
    if (views.mode != ViewMode::terrain_3d) {
        return;
    }
    if (!views.camera_fitted) {
        fit_camera(views, surface, renderer, viewport);
    }
    views.camera.target.z = lm::shown_height(views.target_level_m, views.exaggeration);
}

void upload_map(lm::MapRenderer& renderer, const lm::MapData& map) {
    renderer.upload(map.elevation, map.water->fill, map.water->drainage.area_m2,
                    map.water->routing.receiver, map.world.uplift_factor, map.world.sediment,
                    lm::rock_k_factor(map.world.bedrock, map.world.geology));
}

void show_map(ControlsState& state, lm::MapRenderer& renderer, lm::MapData&& next) {
    upload_map(renderer, next);
    // An uplift, sediment or hardness overlay the new map lacks goes off: a world
    // without an uplift map or rock layers, or no room on the GPU. A drainage
    // overlay stays chosen; draw() shows a missing one as off.
    const lm::Overlay overlay = renderer.overlay();
    const bool drainage = overlay == lm::Overlay::rivers || overlay == lm::Overlay::log_area;
    if (!drainage && !overlay_available(renderer, overlay)) {
        renderer.set_overlay(lm::Overlay::off);
    }
    state.map = std::move(next);
}

void report_error(ControlsState& state, std::string message) {
    std::fprintf(stderr, "landmotun: %s\n", message.c_str());
    state.status = std::move(message);
    state.status_is_error = true;
}

void run_action(ControlsState& state, const char* name,
                const std::function<std::string()>& action) {
    std::string outcome;
    if (const auto failure = lm::failure_of(name, [&] { outcome = action(); })) {
        report_error(state, *failure);
        return;
    }
    state.status = std::move(outcome);
    state.status_is_error = false;
}

void generate_action(ControlsState& state) {
    run_action(state, "Generate", [&] {
        state.sim.generate(state.settings);
        return std::string("generating...");
    });
}

void save_action(ControlsState& state) {
    run_action(state, "Save", [&] { return save(state); });
}

void load_action(ControlsState& state) {
    run_action(state, "Load", [&] {
        state.sim.load(state.snapshot_path, state.settings);
        return "loading " + state.snapshot_path + "...";
    });
}

void export_action(ControlsState& state) {
    run_action(state, "Export", [&] { return export_files(state); });
}

void save_screenshot(ControlsState& state, const ViewState& views, lm::ViewportPx viewport) {
    state.screenshot_requested = false;
    run_action(state, "Screenshot", [&] { return screenshot(state, views, viewport); });
}

void controls_panel(ControlsState& state, lm::MapRenderer& renderer, ViewState& views,
                    lm::ViewportPx viewport, std::optional<lm::WorldPoint> pointer) {
    const ImGuiViewport* main_viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(
        ImVec2(main_viewport->WorkPos.x + 10.0f, main_viewport->WorkPos.y + 10.0f),
        ImGuiCond_FirstUseEver);
    // Never taller than the application window; it scrolls instead.
    ImGui::SetNextWindowSizeConstraints(
        ImVec2(0.0f, 0.0f), ImVec2(main_viewport->WorkSize.x, main_viewport->WorkSize.y - 20.0f));
    if (ImGui::Begin("Map", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        // Errors and paths can be long, and would widen the window.
        ImGui::PushTextWrapPos(ImGui::GetFontSize() * text_width);
        info_section(renderer, state.map, views, viewport, state.screenshot_requested,
                     state.help.open);
        run_section(state);
        probe_section(renderer.extent(), state.map, views.mode, pointer);
        // Not while a new map is made: Load replaces them when it is done.
        ImGui::BeginDisabled(state.run.status.busy);
        settings_section(state.settings, state.run.status.playing);
        ImGui::EndDisabled();
        generate_row(state);
        files_section(state);
        ImGui::PopTextWrapPos();
    }
    ImGui::End();
    help_window(state.help);
}
