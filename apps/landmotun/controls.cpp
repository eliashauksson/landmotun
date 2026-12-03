#include "controls.hpp"

#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <exception>
#include <filesystem>
#include <new>
#include <stdexcept>
#include <utility>
#include <vector>

#include <imgui.h>
#include <imgui_stdlib.h>

#include "core/units.hpp"
#include "io/config.hpp"
#include "io/png.hpp"
#include "io/preview.hpp"
#include "io/screenshot.hpp"
#include "io/snapshot.hpp"
#include "io/toml_write.hpp"
#include "render/gl_context.hpp"
#include "sim/flow.hpp"
#include "sim/hillshade.hpp"

namespace {

namespace fs = std::filesystem;

constexpr ImVec4 error_colour{1.0f, 0.45f, 0.40f, 1.0f};

// Widths in font sizes, so they follow the display scale. They are fixed
// because the window sizes itself to its contents.
constexpr float input_width = 11.0f;
constexpr float path_width = 24.0f;
constexpr float text_width = 30.0f;

constexpr double min_exaggeration = 1.0;
constexpr double max_exaggeration = 20.0;

// Uploads next and only then makes it the state's map, so a throw leaves both
// as they were.
void show_map(ControlsState& state, lm::MapRenderer& renderer, MapData&& next) {
    renderer.upload(next.elevation, next.fill, next.drainage.area_m2, next.receiver);
    state.map = std::move(next);
}

std::string boundary_text(const lm::BoundaryConfig& boundary) {
    return std::string("west ") + lm::edge_kind_name(boundary.west) + ", east " +
           lm::edge_kind_name(boundary.east) + ", south " +
           lm::edge_kind_name(boundary.south) + ", north " +
           lm::edge_kind_name(boundary.north);
}

// Runs a button's action. A failure goes to the panel and to stderr.
template <typename Action>
void run_action(ControlsState& state, const char* name, Action action) {
    try {
        state.status = action();
        state.status_is_error = false;
    } catch (const std::bad_alloc&) {
        state.status = std::string(name) + " failed: not enough memory";
        state.status_is_error = true;
    } catch (const std::exception& error) {
        state.status = std::string(name) + " failed: " + error.what();
        state.status_is_error = true;
    }
    if (state.status_is_error) {
        std::fprintf(stderr, "landmotun: %s\n", state.status.c_str());
    }
}

std::string generate(ControlsState& state, lm::MapRenderer& renderer) {
    const auto start = std::chrono::steady_clock::now();
    show_map(state, renderer, generate_map(state.settings));
    const std::chrono::duration<double> elapsed = std::chrono::steady_clock::now() - start;
    state.generate_seconds = elapsed.count();
    return "generated";
}

std::string save(const ControlsState& state) {
    const fs::path path = state.snapshot_path;
    if (!path.parent_path().empty()) {
        fs::create_directories(path.parent_path());
    }
    // As `lmcli route --save`: the water goes along as records, for scripts.
    lm::Snapshot snapshot = lm::to_snapshot(state.map.world, state.map.config_text);
    lm::add_drainage_fields(snapshot, state.map.drainage);
    lm::add_lake_depth_field(snapshot, state.map.fill);
    lm::write_snapshot(path, snapshot);
    return "saved " + path.string();
}

std::string load(ControlsState& state, lm::MapRenderer& renderer) {
    const fs::path path = state.snapshot_path;
    MapData next;
    lm::SnapshotSettings settings;
    bool forcing_from_panel = false;
    {
        // Freed before the upload: it holds a second copy of the fields.
        lm::Snapshot snapshot = lm::read_snapshot(path);
        // Snapshots allow grids that configs, and so this app, do not.
        if (snapshot.nx < 2 || snapshot.ny < 2 || snapshot.nx > 16384 || snapshot.ny > 16384) {
            throw std::runtime_error(
                path.string() + ": grid " + std::to_string(snapshot.nx) + " x " +
                std::to_string(snapshot.ny) + " is outside the app's 2..16384 cells per side");
        }
        settings = lm::settings_from_snapshot(snapshot, state.settings);
        // Only possible with the panel's edges, used when the stored config is
        // not: parse_config accepts no config with all four closed.
        if (settings.config.boundary == lm::BoundaryConfig{}) {
            throw std::runtime_error(path.string() + ": " + settings.note +
                                     ". Set at least one edge in the panel to outlet, then "
                                     "load again");
        }
        // The fallback is for a version 1 file, which holds no forcing.
        lm::LoadedWorld loaded =
            lm::world_from_snapshot(snapshot, lm::forcing_from_config(state.settings));
        next.world = std::move(loaded.world);
        forcing_from_panel = loaded.forcing_from_fallback;
        next.config_text = std::move(snapshot.config_text);
    }
    next.elevation = next.world.elevation();
    // Any water fields in the snapshot are not read: the water follows from the
    // ground, the edges and the rain. The rain is the world's, which the stored
    // config's need not be once commands have changed it.
    hydrology_map(next, settings.config.boundary, next.world.forcing.rain_m_per_yr);
    show_map(state, renderer, std::move(next));
    state.settings = settings.config;
    state.generate_seconds.reset();
    const lm::Forcing& forcing = state.map.world.forcing;
    std::string message = "loaded " + path.string() +
                          "\nboundary: " + boundary_text(state.map.boundary) +
                          "\nuplift " + lm::toml_float(forcing.uplift_m_per_yr) + " m/yr, rain " +
                          lm::toml_float(forcing.rain_m_per_yr) + " m/yr" +
                          (forcing_from_panel ? " (from the panel: the snapshot has no forcing)"
                                              : " (from the snapshot)");
    if (!settings.note.empty()) {
        message += "\n" + settings.note;
    }
    return message;
}

std::string export_files(const ControlsState& state) {
    const lm::Field2D<double>& z = state.map.elevation;
    // The same files as `lmcli generate`. The height map is the ground
    // surface, which is the bedrock while there is no sediment.
    lm::write_exports(state.export_dir, z, lm::hillshade(z), state.map.config_text);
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
    exaggeration = std::round(exaggeration * 10.0) / 10.0;
    if (ImGui::Button("True scale (1x)")) {
        exaggeration = 1.0;
    }
    ImGui::SameLine();
}

// The drainage overlay's name in the combo.
const char* overlay_name(lm::DrainageOverlay overlay) {
    switch (overlay) {
        case lm::DrainageOverlay::off: return "off";
        case lm::DrainageOverlay::rivers: return "rivers";
        case lm::DrainageOverlay::log_area: return "log drainage area";
    }
    return "?";
}

// The smallest area that counts as a river, on a logarithmic slider from one
// cell to the map's largest area, with the discharge that area has.
void river_threshold_row(lm::MapRenderer& renderer, const MapData& map) {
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
    ImGui::Text("rivers carry at least %.3g m3/s",
                renderer.river_threshold_m2() * (map.rain_m_per_yr / lm::seconds_per_year));
}

// Whether the 2D view paints sea and lakes, and a summary of the lakes. The 3D
// view always draws them.
void water_rows(lm::MapRenderer& renderer, const MapData& map) {
    ImGui::BeginDisabled(!renderer.has_water_overlay());
    bool show = renderer.show_water();
    if (ImGui::Checkbox("Show sea and lakes", &show)) {
        renderer.set_show_water(show);
    }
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

// The drainage overlay and its settings, for both views. The 3D view draws only
// the rivers.
void drainage_rows(lm::MapRenderer& renderer, const MapData& map, ViewMode mode) {
    ImGui::BeginDisabled(!renderer.has_drainage_overlay());
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * input_width);
    if (ImGui::BeginCombo("overlay", overlay_name(renderer.overlay()))) {
        for (const lm::DrainageOverlay choice :
             {lm::DrainageOverlay::off, lm::DrainageOverlay::rivers,
              lm::DrainageOverlay::log_area}) {
            if (ImGui::Selectable(overlay_name(choice), choice == renderer.overlay())) {
                renderer.set_overlay(choice);
            }
        }
        ImGui::EndCombo();
    }
    if (renderer.overlay() == lm::DrainageOverlay::rivers) {
        river_threshold_row(renderer, map);
    } else if (renderer.overlay() == lm::DrainageOverlay::log_area) {
        if (mode == ViewMode::terrain_3d) {
            ImGui::TextDisabled("log drainage area is drawn in 2D only");
        } else {
            ImGui::Text("colour: %.3g km2 (purple) to %.3g km2 (yellow)",
                        renderer.extent().dx * renderer.extent().dx / 1e6,
                        renderer.max_drainage_area_m2() / 1e6);
        }
    }
    ImGui::EndDisabled();
    if (!renderer.has_drainage_overlay()) {
        ImGui::TextDisabled("no drainage overlay: the GPU could not hold it");
    }
}

void info_section(lm::MapRenderer& renderer, const MapData& map, ViewState& views,
                  lm::ViewportPx viewport, bool& screenshot_requested) {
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
        views.camera = fit_camera(map.fill.filled, renderer, viewport, views.exaggeration);
        views.camera_fitted = true;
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

// Always seven lines, so the panel does not jump as the mouse moves.
void probe_section(const lm::MapExtent& extent, const MapData& map, ViewMode mode,
                   std::optional<lm::WorldPoint> pointer) {
    ImGui::SeparatorText("Probe");
    std::optional<lm::CellIndex> cell;
    if (pointer) {
        cell = lm::cell_at(extent, *pointer);
    }
    if (!cell) {
        ImGui::TextDisabled(mode == ViewMode::map_2d ? "cell: pointer is not over the map"
                                                     : "cell: the probe works in 2D only");
        for (const char* label : {"x, y:", "elevation:", "lake depth:", "area:",
                                  "discharge:", "flow:"}) {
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

    const bool sea = map.fill.sea.at(i, j) != 0;
    const double depth = map.fill.lake_depth.at(i, j);
    if (sea) {
        ImGui::Text("lake depth: sea");
    } else if (depth > 0.0) {
        probe_value("lake depth", depth, "m", depth, "");
    } else {
        ImGui::Text("lake depth: none");
    }
    const double area = map.drainage.area_m2.at(i, j);
    // The exact number is in m^2, as snapshots hold it.
    probe_value("area", area / 1e6, "km2", area, " m2");
    const double discharge = map.drainage.discharge_m3_s.at(i, j);
    probe_value("discharge", discharge, "m3/s", discharge, "");

    const lm::FlowDirection flow = lm::flow_direction(map.receiver, i, j);
    if (flow == lm::FlowDirection::none) {
        // Only base-level cells are their own receivers.
        ImGui::Text("flow: ends here (%s)", sea ? "sea" : "outlet");
    } else {
        ImGui::Text("flow: %s", lm::flow_direction_name(flow));
    }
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
}

void settings_section(lm::Config& settings) {
    lm::MapConfig& map = settings.map;
    lm::TerrainConfig& terrain = settings.terrain;
    ImGui::PushItemWidth(ImGui::GetFontSize() * input_width);

    ImGui::SeparatorText("Map settings");
    // %.10g: the default %.6f would show rounded values.
    ImGui::InputDouble("width_m", &map.width_m, 0.0, 0.0, "%.10g");
    ImGui::InputInt("nx", &map.nx);
    ImGui::InputInt("ny", &map.ny);
    if (map.nx > 0 && map.ny > 0) {
        const double dx = map.dx_m();
        ImGui::Text("dx %.6g m, map %.6g x %.6g km", dx, map.nx * dx / 1000.0,
                    map.ny * dx / 1000.0);
    } else {
        ImGui::TextDisabled("dx -");
    }

    ImGui::SeparatorText("Terrain settings");
    ImGui::InputScalar("seed", ImGuiDataType_U64, &terrain.seed);
    ImGui::InputDouble("base_wavelength_m", &terrain.base_wavelength_m, 0.0, 0.0, "%.10g");
    ImGui::InputDouble("relief_m", &terrain.relief_m, 0.0, 0.0, "%.10g");
    ImGui::InputInt("octaves", &terrain.octaves);
    ImGui::InputDouble("lacunarity", &terrain.lacunarity, 0.0, 0.0, "%.10g");
    ImGui::InputDouble("gain", &terrain.gain, 0.0, 0.0, "%.10g");

    ImGui::SeparatorText("Boundary settings");
    lm::BoundaryConfig& boundary = settings.boundary;
    edge_combo("west", boundary.west);
    edge_combo("east", boundary.east);
    edge_combo("south", boundary.south);
    edge_combo("north", boundary.north);

    ImGui::SeparatorText("Climate settings");
    ImGui::InputDouble("rain_m_per_yr", &settings.climate.rain_m_per_yr, 0.0, 0.0, "%.10g");

    // The app does not step through time yet. A generated world takes the rate
    // as its uplift forcing, which Save keeps and `lmcli run --from` uses;
    // dt_yr only goes into the map's config text.
    ImGui::SeparatorText("Time and uplift settings");
    ImGui::InputDouble("dt_yr", &settings.time.dt_yr, 0.0, 0.0, "%.10g");
    ImGui::InputDouble("rate_m_per_yr", &settings.uplift.rate_m_per_yr, 0.0, 0.0, "%.10g");

    // Erosion, too, is only used by `lmcli run` so far (S25 adds stepping to the
    // app). It goes into the map's config text; k is in m^(1 - 2m) per year, for any n.
    ImGui::SeparatorText("Erosion settings");
    ImGui::InputDouble("k", &settings.erosion.k, 0.0, 0.0, "%.10g");
    ImGui::InputDouble("m", &settings.erosion.m, 0.0, 0.0, "%.10g");
    ImGui::InputDouble("n", &settings.erosion.n, 0.0, 0.0, "%.10g");

    ImGui::PopItemWidth();
}

void generate_row(ControlsState& state, lm::MapRenderer& renderer) {
    std::string problem;
    try {
        lm::check_config(state.settings);
    } catch (const lm::ConfigError& error) {
        problem = error.message();
    }
    ImGui::BeginDisabled(!problem.empty());
    if (ImGui::Button("Generate")) {
        run_action(state, "Generate", [&] { return generate(state, renderer); });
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

void files_section(ControlsState& state, lm::MapRenderer& renderer) {
    ImGui::SeparatorText("Files");
    ImGui::PushItemWidth(ImGui::GetFontSize() * path_width);
    ImGui::InputText("snapshot", &state.snapshot_path);
    if (ImGui::Button("Save")) {
        run_action(state, "Save", [&] { return save(state); });
    }
    ImGui::SameLine();
    if (ImGui::Button("Load")) {
        run_action(state, "Load", [&] { return load(state, renderer); });
    }
    ImGui::InputText("export folder", &state.export_dir);
    if (ImGui::Button("Export")) {
        run_action(state, "Export", [&] { return export_files(state); });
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

}  // namespace

double height_at(const lm::Field2D<double>& heights, const lm::MapExtent& extent,
                 lm::WorldPoint point) {
    const lm::CellIndex cell = lm::anchor_cell(extent, point);
    return heights.at(cell.i, cell.j);
}

lm::OrbitCamera fit_camera(const lm::Field2D<double>& surface, const lm::MapRenderer& renderer,
                           lm::ViewportPx viewport, double exaggeration) {
    const lm::MapExtent& extent = renderer.extent();
    return lm::fit_orbit(
        extent,
        lm::shown_heights({renderer.min_elevation_m(), renderer.max_elevation_m()}, exaggeration),
        lm::shown_height(height_at(surface, extent, lm::map_centre(extent)), exaggeration),
        static_cast<double>(viewport.width) / static_cast<double>(viewport.height));
}

void hydrology_map(MapData& map, const lm::BoundaryConfig& boundary, double rain_m_per_yr) {
    map.boundary = boundary;
    map.rain_m_per_yr = rain_m_per_yr;
    map.fill = lm::fill_depressions(map.elevation, boundary);
    map.lakes = lm::summarise_lakes(map.fill);
    lm::FlowRouting routing = lm::route_flow(map.elevation, map.fill);
    map.drainage = lm::accumulate_drainage(routing, map.fill, rain_m_per_yr);
    map.receiver = std::move(routing.receiver);
}

MapData generate_map(const lm::Config& config) {
    MapData map;
    map.world = lm::generate_world(config);
    map.elevation = map.world.elevation();
    map.config_text = lm::format_config(config, lm::resolved_config_header());
    hydrology_map(map, config.boundary, map.world.forcing.rain_m_per_yr);
    return map;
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
        info_section(renderer, state.map, views, viewport, state.screenshot_requested);
        probe_section(renderer.extent(), state.map, views.mode, pointer);
        settings_section(state.settings);
        generate_row(state, renderer);
        files_section(state, renderer);
        ImGui::PopTextWrapPos();
    }
    ImGui::End();
}
