#include "controls.hpp"

#include <algorithm>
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

#include "core/terrain_lod.hpp"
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

// What the 3D view draws the ground from: always two lines.
void ground_lines(const ViewState& views, const lm::MapRenderer& renderer, bool playing,
                  lm::ViewportPx viewport) {
    const lm::MapExtent& extent = renderer.extent();
    lm::LodView lod = lm::lod_view(views.camera, extent,
                                   lm::drawn_heights(renderer, views.exaggeration), viewport);
    const int of_cells = lm::finest_level(lod, extent);
    if (lod.top_level == 0) {
        ImGui::Text("ground: every cell");
    } else if (of_cells == 0) {
        // Beyond it, vertices slide to the next level's, every second cell.
        ImGui::Text("ground: every cell within %.4g km",
                    lm::slide_start * lod.range0_m / 1000.0);
    } else {
        ImGui::Text("ground: every %d cells at its finest", 1 << of_cells);
    }
    if (!views.detail) {
        ImGui::Text("cells only: detail is off");
        return;
    }
    if (playing) {
        ImGui::Text("cells only while the run plays");
        return;
    }
    // The finest level that this view asks for, and the finest it has.
    lod.floor_level = lm::detail_finest_level(extent.dx);
    const int wanted = lm::finest_level(lod, extent);
    if (wanted >= 0) {
        ImGui::Text(lod.floor_level == 0 ? "cells only: they are as fine as detail gets"
                                         : "cells only at this distance");
        return;
    }
    if (views.drawn.no_room_for_tiles) {
        ImGui::Text("cells only: the GPU could not hold detail");
        return;
    }
    const int shown = std::max(wanted, views.drawn.floor_level);
    const bool coming = views.drawn.tiles_made > 0;
    if (shown >= 0) {
        ImGui::Text(coming ? "cells only, detail coming" : "cells only: no room for detail here");
        return;
    }
    const double spacing_m = std::ldexp(extent.dx, shown);
    const int decimals = spacing_m < 1.0 ? 2 : spacing_m < 10.0 ? 1 : 0;
    const char* more = shown == wanted ? ", made up between the cells"
                       : coming        ? ", finer coming"
                                       : ": no room for finer in this view";
    ImGui::Text("detail to %.*f m%s", decimals, spacing_m, more);
}

void info_section(lm::MapRenderer& renderer, const ControlsState& state, ViewState& views,
                  lm::ViewportPx viewport, bool& screenshot_requested, bool& help_open) {
    const lm::MapData& map = state.map;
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
    if (ImGui::RadioButton("3D", views.mode == ViewMode::terrain_3d)) {
        views.mode = ViewMode::terrain_3d;
    }
    ImGui::SameLine();
    ImGui::TextDisabled("(V)");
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
    ground_lines(views, renderer, state.run.status.playing, viewport);
    if (bool detail = views.detail; ImGui::Checkbox("Detail between cells", &detail)) {
        switch_detail(views, state, detail);
    }
    help_marker("view", "detail");
    exaggeration_row(views.exaggeration);
    drainage_rows(renderer, map, views.mode);
    if (ImGui::Button("Fit (Home)")) {
        fit_camera(views, map, shows_detail(views, state), renderer, viewport);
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
    path_field("snapshot", state.snapshot_path, state.snapshot_field);
    // Not while a new map is made: Save could overwrite the file being loaded.
    ImGui::BeginDisabled(state.run.status.busy);
    if (ImGui::Button("Save")) {
        save_action(state);
    }
    ImGui::SameLine();
    if (ImGui::Button("Load")) {
        load_action(state);
    }
    ImGui::SameLine();
    if (ImGui::Button("Browse...")) {
        browse_action(state);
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

// Where seat_target puts a target.
double seat_level(const lm::MapData& map, bool detail, lm::WorldPoint point) {
    return level_at(map, detail ? lm::detail_finest_level(map.elevation.dx()) : 0, point);
}

}  // namespace

bool shows_detail(const ViewState& views, const ControlsState& state) {
    return views.detail && !state.run.status.playing;
}

lm::DetailSource detail_of(const lm::MapData& map) {
    return lm::detail_source(map.world, map.elevation, map.water->fill);
}

double level_at(const lm::MapData& map, int floor_level, lm::WorldPoint point) {
    const lm::Field2D<double>& z = map.elevation;
    const double u = std::clamp((point.x - z.origin_x()) / z.dx() - 0.5, 0.0, z.nx() - 1.0);
    const double v = std::clamp((point.y - z.origin_y()) / z.dx() - 0.5, 0.0, z.ny() - 1.0);
    const lm::DetailSource source = detail_of(map);
    return (floor_level < 0 ? lm::detail_point(source, floor_level, u, v)
                            : lm::cells_point(source, u, v))
        .level_m;
}

void switch_detail(ViewState& views, const ControlsState& state, bool on) {
    views.detail = on;
    seat_target(views, state.map, shows_detail(views, state));
}

void seat_target(ViewState& views, const lm::MapData& map, bool detail) {
    views.target_level_m =
        seat_level(map, detail, {views.camera.target.x, views.camera.target.y});
}

void fit_camera(ViewState& views, const lm::MapData& map, bool detail,
                const lm::MapRenderer& renderer, lm::ViewportPx viewport) {
    const lm::MapExtent& extent = renderer.extent();
    // The ground at the map centre, where fit_orbit puts the target.
    const double level = seat_level(map, detail, lm::map_centre(extent));
    views.camera = lm::fit_orbit(
        extent, lm::drawn_heights(renderer, views.exaggeration),
        views.exaggeration * level,
        static_cast<double>(viewport.width) / static_cast<double>(viewport.height));
    views.camera_fitted = true;
    views.target_level_m = level;
}

lm::OrbitLimits camera_limits(const ViewState& views, const lm::MapRenderer& renderer,
                              lm::ViewportPx viewport) {
    return lm::orbit_limits(
        renderer.extent(), lm::drawn_heights(renderer, views.exaggeration),
        static_cast<double>(viewport.width) / static_cast<double>(viewport.height));
}

void update_camera(ViewState& views, const lm::MapData& map, bool detail,
                   const lm::MapRenderer& renderer, lm::ViewportPx viewport) {
    if (views.mode != ViewMode::terrain_3d) {
        return;
    }
    if (!views.camera_fitted) {
        fit_camera(views, map, detail, renderer, viewport);
    }
    lm::OrbitCamera& camera = views.camera;
    camera.target.z = views.exaggeration * views.target_level_m;
    const lm::vec3 eye = lm::eye_position(camera);
    const double ground = level_at(map, detail ? views.drawn.floor_level : 0, {eye.x, eye.y});
    camera.target.z += lm::eye_lift(camera, views.exaggeration * ground);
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

void browse_action(ControlsState& state) {
    open_snapshot_dialog(state.picked, state.snapshot_path);
}

void take_picked_file(ControlsState& state) {
    std::optional<std::string> error;
    std::optional<std::string> path;
    {
        const std::lock_guard<std::mutex> lock(state.picked->mutex);
        error = std::exchange(state.picked->error, std::nullopt);
        if (!state.run.status.busy) {
            path = std::exchange(state.picked->path, std::nullopt);
        }
    }
    if (error) {
        report_error(state, "Browse failed: " + *error);
    }
    if (path) {
        replace_path(state.snapshot_path, std::move(*path), state.snapshot_field);
        load_action(state);
    }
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
        info_section(renderer, state, views, viewport, state.screenshot_requested,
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
