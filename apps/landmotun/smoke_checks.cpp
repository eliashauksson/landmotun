#include "smoke.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <system_error>
#include <utility>

#include "core/config.hpp"
#include "core/units.hpp"
#include "run_controls.hpp"
#include "sim/geology.hpp"

// The checks of the smoke run (smoke.hpp), in the order of Smoke::entries.

namespace {

namespace fs = std::filesystem;

// Pixels of each step of a drag.
constexpr float drag_px = 30.0f;
constexpr float edge_drag_px = 60.0f;
// One wheel step. Dear ImGui clears io.MouseWheel when the frame ends, so the
// checks use what was pushed.
constexpr float wheel_notch = 1.0f;
// More notches than any zoom range has: 1.1 to this power is above 10^8.
constexpr float wheel_to_limit = 200.0f;

bool same(const lm::View2D& a, const lm::View2D& b) {
    return a.centre_x == b.centre_x && a.centre_y == b.centre_y &&
           a.metres_per_pixel == b.metres_per_pixel;
}

bool same(const lm::OrbitCamera& a, const lm::OrbitCamera& b) {
    return a.target == b.target && a.azimuth_deg == b.azimuth_deg &&
           a.elevation_deg == b.elevation_deg && a.distance_m == b.distance_m;
}

// Where the target is on the map. Its height is left out: it follows the ground
// the target was last seated on, which is what the edge check looks at on its own.
bool same_ground_position(const lm::vec3& a, const lm::vec3& b) {
    return a.x == b.x && a.y == b.y;
}

bool is_file(const fs::path& path) {
    std::error_code error;
    return fs::is_regular_file(path, error) && fs::file_size(path, error) > 0;
}

std::size_t count_files(const fs::path& folder, const char* extension) {
    std::error_code error;
    std::size_t count = 0;
    for (fs::directory_iterator it(folder, error), end; !error && it != end; it.increment(error)) {
        count += it->path().extension() == extension ? 1u : 0u;
    }
    return count;
}

}  // namespace

// ---- the checks: files and the run -----------------------------------------

Smoke::Verdict Smoke::check_generate() {
    ControlsState& state = controls();
    if (phase_ == 0) {
        // 128 cells over the default width: dx 400 m. West, north and south
        // closed, so that a cell at the west edge is not a fixed outlet cell.
        lm::Config& settings = state.settings;
        settings.map.nx = 128;
        settings.map.ny = 128;
        settings.terrain.seed += 1;
        // Rock layers whatever the config says, for the hardness overlay's check.
        settings.geology.hard_fraction = 0.4;
        settings.geology.hard_k_factor = 0.2;
        settings.boundary = {lm::EdgeKind::closed, lm::EdgeKind::outlet, lm::EdgeKind::closed,
                             lm::EdgeKind::closed};
        generate_action(state);
        phase_ = 1;
    }
    if (state.map.elevation.nx() != 128 || !state.generate_seconds) {
        return wait("the new map");
    }
    return pass("128 x 128 cells in " + num(*state.generate_seconds) + " s");
}

Smoke::Verdict Smoke::check_play() {
    ControlsState& state = controls();
    if (phase_ == 0) {
        start_run(state);
        phase_ = 1;
    }
    if (!state.run.status.playing || shown_steps() < 3) {
        return wait("3 steps shown while playing (" + std::to_string(shown_steps()) + " so far)");
    }
    return pass(std::to_string(shown_steps()) + " steps shown");
}

Smoke::Verdict Smoke::check_pause() {
    if (phase_ == 0) {
        controls().sim.pause();
        phase_ = 1;
    }
    if (!settled()) {
        return wait("the run to stop");
    }
    baseline_steps_ = shown_steps();
    return pass("stopped at step " + std::to_string(baseline_steps_));
}

Smoke::Verdict Smoke::check_step() {
    ControlsState& state = controls();
    if (phase_ == 0) {
        time_before_s_ = state.map.world.time_s;
        step_action(state);
        phase_ = 1;
    }
    if (!settled() || shown_steps() != baseline_steps_ + 1) {
        return wait("one more step");
    }
    if (!(state.map.world.time_s > time_before_s_)) {
        return fail("the step did not advance the time");
    }
    ++baseline_steps_;
    return pass("step " + std::to_string(baseline_steps_) + ", " +
                num(state.map.world.time_s / lm::seconds_per_year) + " yr");
}

Smoke::Verdict Smoke::check_save() {
    ControlsState& state = controls();
    save_action(state);
    if (state.status_is_error) {
        return fail(state.status);
    }
    saved_world_ = state.map.world;
    const fs::path path(state.snapshot_path);
    if (!is_file(path)) {
        return fail("no file at " + path.string());
    }
    return pass(path.filename().string() + " at " +
                num(saved_world_.time_s / lm::seconds_per_year) + " yr");
}

Smoke::Verdict Smoke::check_load() {
    ControlsState& state = controls();
    if (phase_ == 0) {
        step_action(state);  // so that Load has something to undo
        phase_ = 1;
    }
    if (phase_ == 1) {
        if (!settled() || shown_steps() != baseline_steps_ + 1) {
            return wait("one more step");
        }
        const std::optional<std::string> part = lm::world_difference(saved_world_, state.map.world);
        if (!part) {
            return fail("the extra step left the world as saved, so Load proves nothing");
        }
        load_action(state);
        phase_ = 2;
    }
    if (state.run.status.busy || lm::world_difference(saved_world_, state.map.world)) {
        return wait("the saved world back, bit for bit");
    }
    return pass("equal to what was saved, at " + num(state.map.world.time_s / lm::seconds_per_year) +
                " yr");
}

Smoke::Verdict Smoke::check_export() {
    ControlsState& state = controls();
    export_action(state);
    if (state.status_is_error) {
        return fail(state.status);
    }
    const fs::path folder(state.export_dir);
    // The stepped world holds sediment, so its files are there too.
    for (const char* name : {"ground.pgm", "ground.toml", "hillshade.png", "colour.png",
                             "config.toml", "sediment.pgm", "sediment.toml"}) {
        if (!is_file(folder / name)) {
            return fail("no file " + (folder / name).string());
        }
    }
    return pass("7 files in " + folder.string());
}

bool Smoke::drawn_for_one_frame(lm::Overlay overlay) {
    lm::MapRenderer& map = f_->map;
    if (phase_ == 0) {
        previous_overlay_ = map.overlay();
        map.set_overlay(overlay);  // colours the map again, then drawn by this frame
        phase_ = 1;
        return false;
    }
    map.set_overlay(previous_overlay_);
    return true;
}

Smoke::Verdict Smoke::check_uplift_overlay() {
    const lm::World& world = controls().map.world;
    if (world.uplift_factor.empty()) {
        return fail("the generated world has no uplift map");
    }
    if (!f_->map.has_uplift_overlay()) {
        return fail("the renderer holds no uplift map");
    }
    if (!drawn_for_one_frame(lm::Overlay::uplift)) {
        return wait("a frame with the uplift overlay");
    }
    const auto [low, high] = std::minmax_element(world.uplift_factor.values().begin(),
                                                 world.uplift_factor.values().end());
    return pass("map from " + num(*low) + " to " + num(*high) + ", drawn for one frame");
}

Smoke::Verdict Smoke::check_sediment_overlay() {
    if (!f_->map.has_sediment_overlay()) {
        return fail("the renderer holds no sediment");
    }
    if (!drawn_for_one_frame(lm::Overlay::sediment)) {
        return wait("a frame with the sediment overlay");
    }
    const auto values = controls().map.world.sediment.values();
    const double most = *std::max_element(values.begin(), values.end());
    return pass("up to " + num(most) + " m of sediment, drawn for one frame");
}

Smoke::Verdict Smoke::check_hardness_overlay() {
    const lm::World& world = controls().map.world;
    const lm::Field2D<double> factor = lm::rock_k_factor(world.bedrock, world.geology);
    if (factor.empty()) {
        return fail("the generated world has uniform rock");
    }
    if (!f_->map.has_hardness_overlay()) {
        return fail("the renderer holds no rock hardness");
    }
    if (!drawn_for_one_frame(lm::Overlay::hardness)) {
        return wait("a frame with the rock hardness overlay");
    }
    const auto values = factor.values();
    const auto hard = std::count_if(values.begin(), values.end(), lm::is_hard_rock);
    return pass(std::to_string(hard) + " of " + std::to_string(values.size()) +
                " cells on hard rock, drawn for one frame");
}

// ---- the checks: keys ------------------------------------------------------

Smoke::Verdict Smoke::check_help_key() {
    if (phase_ == 0) {
        press(SDLK_F1, SDL_SCANCODE_F1, [this]() -> std::optional<std::string> {
            return controls().help.open ? std::nullopt
                                        : std::optional<std::string>("F1 did not open the help");
        });
        press(SDLK_F1, SDL_SCANCODE_F1, [this]() -> std::optional<std::string> {
            return controls().help.open ? std::optional<std::string>("a second F1 did not close it")
                                        : std::nullopt;
        });
        phase_ = 1;
        return wait("the key events");
    }
    return pass("opened, then closed");
}

Smoke::Verdict Smoke::check_screenshot_key() {
    if (phase_ == 0) {
        press(SDLK_F12, SDL_SCANCODE_F12, [this]() -> std::optional<std::string> {
            const std::string& status = controls().status;
            if (status.rfind("screenshot ", 0) != 0) {
                return "F12 left the status \"" + status + "\"";
            }
            const std::size_t files = count_files(controls().screenshot_dir, ".png");
            return files == 1 ? std::nullopt
                              : std::optional<std::string>(std::to_string(files) +
                                                           " PNG files in the screenshot folder");
        });
        phase_ = 1;
        return wait("the key events");
    }
    return pass(controls().status);
}

// ---- the checks: the 2D view -----------------------------------------------

Smoke::Verdict Smoke::check_wheel_2d() {
    if (phase_ == 0) {
        start_flat_ = shadow_flat_ = views().flat;
        queue(move_to(map_point()));
        queue(wheel_step(wheel_notch, [this]() -> std::optional<std::string> {
            const ImGuiIO& io = ImGui::GetIO();
            const FrameSize& size = f_->size;
            lm::zoom_about(shadow_flat_, f_->map.extent(), size.viewport,
                           static_cast<double>(io.MousePos.x) * size.pixels_per_unit_x,
                           static_cast<double>(size.viewport.height) -
                               static_cast<double>(io.MousePos.y) * size.pixels_per_unit_y,
                           std::pow(1.1, static_cast<double>(wheel_notch)));
            if (same(shadow_flat_, start_flat_)) {
                return "the wheel step could not change the view; the script is void";
            }
            return same(views().flat, shadow_flat_)
                       ? std::nullopt
                       : std::optional<std::string>("the view is not what zoom_about gives");
        }));
        phase_ = 1;
        return wait("the events");
    }
    return pass(num(start_flat_.metres_per_pixel) + " to " + num(views().flat.metres_per_pixel) +
                " m per pixel");
}

Smoke::Verdict Smoke::check_closest_2d() {
    if (phase_ == 0) {
        start_flat_ = views().flat;
        queue(move_to(map_point()));
        queue(wheel_step(wheel_to_limit, [this]() -> std::optional<std::string> {
            const double closest =
                lm::scale_limits(f_->map.extent(), f_->size.viewport).min_metres_per_pixel;
            if (!(closest < start_flat_.metres_per_pixel)) {
                return "the view was at its closest already; the script is void";
            }
            return views().flat.metres_per_pixel == closest
                       ? std::nullopt
                       : std::optional<std::string>(
                             "the view is at " + num(views().flat.metres_per_pixel) +
                             " m per pixel, not at the closest, " + num(closest));
        }));
        phase_ = 1;
        return wait("the events");
    }
    return pass(num(views().flat.metres_per_pixel) + " m per pixel, " +
                num(f_->map.extent().dx / views().flat.metres_per_pixel) + " pixels per cell");
}

Smoke::Verdict Smoke::check_drag_2d() {
    if (phase_ == 0) {
        start_flat_ = shadow_flat_ = views().flat;
        queue(move_to(map_point()));
        queue(button_step(SDL_BUTTON_LEFT, true));
        queue(move_by(drag_px, 10.0f, pan_flat_by_seen_motion()));
        queue(move_by(drag_px, 10.0f, pan_flat_by_seen_motion()));
        queue(move_by(-10.0f, 20.0f, pan_flat_by_seen_motion()));
        queue(button_step(SDL_BUTTON_LEFT, false, [this]() -> std::optional<std::string> {
            if (same(shadow_flat_, start_flat_)) {
                return "the drag could not change the view; the script is void";
            }
            return same(views().flat, shadow_flat_)
                       ? std::nullopt
                       : std::optional<std::string>("the view is not what pan_by_pixels gives");
        }));
        phase_ = 1;
        return wait("the events");
    }
    return pass("centre moved " + num(views().flat.centre_x - start_flat_.centre_x) + ", " +
                num(views().flat.centre_y - start_flat_.centre_y) + " m");
}

Smoke::Verdict Smoke::check_home_2d() {
    if (phase_ == 0) {
        if (same(views().flat, lm::fit_view(f_->map.extent(), f_->size.viewport))) {
            return fail("the view is already fitted; the script is void");
        }
        press(SDLK_HOME, SDL_SCANCODE_HOME, [this]() -> std::optional<std::string> {
            return same(views().flat, lm::fit_view(f_->map.extent(), f_->size.viewport))
                       ? std::nullopt
                       : std::optional<std::string>("Home did not fit the view");
        });
        phase_ = 1;
        return wait("the key events");
    }
    return pass("fitted");
}

// ---- the checks: the 3D view -----------------------------------------------

Smoke::Verdict Smoke::check_key_v_to_3d() {
    if (phase_ == 0) {
        press(SDLK_V, SDL_SCANCODE_V, [this]() -> std::optional<std::string> {
            return views().mode == ViewMode::terrain_3d
                       ? std::nullopt
                       : std::optional<std::string>("V did not switch to 3D");
        });
        phase_ = 1;
    }
    if (!script_.empty() || !views().camera_fitted) {
        return wait("the 3D camera to be fitted");
    }
    return pass("camera at " + num(views().camera.distance_m / 1000.0) + " km");
}

Smoke::Verdict Smoke::check_drag_3d() {
    if (phase_ == 0) {
        start_camera_ = shadow_camera_ = views().camera;
        queue(move_to(map_point()));
        queue(button_step(SDL_BUTTON_LEFT, true));
        queue(move_by(drag_px, 10.0f, orbit_by_seen_motion()));
        queue(move_by(drag_px, -10.0f, orbit_by_seen_motion()));
        queue(move_by(-10.0f, 20.0f, orbit_by_seen_motion()));
        queue(button_step(SDL_BUTTON_LEFT, false, [this]() -> std::optional<std::string> {
            if (same(shadow_camera_, start_camera_)) {
                return "the drag could not change the camera; the script is void";
            }
            return same(views().camera, shadow_camera_)
                       ? std::nullopt
                       : std::optional<std::string>("the camera is not what orbit_by_pixels gives");
        }));
        phase_ = 1;
        return wait("the events");
    }
    return pass("azimuth " + num(start_camera_.azimuth_deg) + " to " +
                num(views().camera.azimuth_deg) + ", elevation " +
                num(start_camera_.elevation_deg) + " to " + num(views().camera.elevation_deg));
}

Smoke::Verdict Smoke::check_wheel_3d() {
    if (phase_ == 0) {
        start_camera_ = views().camera;
        queue(move_to(map_point()));
        queue(wheel_step(wheel_notch, [this]() -> std::optional<std::string> {
            return views().camera.distance_m < start_camera_.distance_m
                       ? std::nullopt
                       : std::optional<std::string>("the wheel did not bring the camera closer");
        }));
        phase_ = 1;
        return wait("the events");
    }
    return pass(num(start_camera_.distance_m / 1000.0) + " to " +
                num(views().camera.distance_m / 1000.0) + " km");
}

Smoke::Verdict Smoke::check_closest_3d() {
    if (phase_ == 0) {
        start_camera_ = views().camera;
        queue(move_to(map_point()));
        queue(wheel_step(wheel_to_limit, [this]() -> std::optional<std::string> {
            const FrameSize& size = f_->size;
            const double closest =
                lm::orbit_limits(f_->map.extent(),
                                 lm::shown_heights(
                                     {f_->map.min_elevation_m(), f_->map.max_elevation_m()},
                                     views().exaggeration),
                                 static_cast<double>(size.viewport.width) / size.viewport.height)
                    .min_distance_m;
            if (!(closest < start_camera_.distance_m)) {
                return "the camera was at its closest already; the script is void";
            }
            return views().camera.distance_m == closest
                       ? std::nullopt
                       : std::optional<std::string>("the camera is at " +
                                                    num(views().camera.distance_m) +
                                                    " m, not at the closest, " + num(closest));
        }));
        phase_ = 1;
        return wait("the events");
    }
    return pass(num(views().camera.distance_m) + " m from the target, " +
                num(views().camera.distance_m / f_->map.extent().dx) + " cells");
}

Smoke::Verdict Smoke::check_right_drag_3d() {
    if (phase_ == 0) {
        start_camera_ = views().camera;
        queue(move_to(map_point()));
        queue(button_step(SDL_BUTTON_RIGHT, true));
        for (int k = 0; k < 3; ++k) {
            queue(move_by(drag_px, 0.0f));
        }
        queue(button_step(SDL_BUTTON_RIGHT, false, [this]() -> std::optional<std::string> {
            const lm::vec3& target = views().camera.target;
            if (target.x == start_camera_.target.x && target.y == start_camera_.target.y) {
                return "the right-drag did not move the target";
            }
            const double expected = filled_at(target_cell());
            return views().target_level_m == expected
                       ? std::nullopt
                       : std::optional<std::string>("the target's height is " +
                                                    num(views().target_level_m) +
                                                    ", not the ground's " + num(expected));
        }));
        phase_ = 1;
        return wait("the events");
    }
    return pass("target moved to cell (" + std::to_string(target_cell().i) + ", " +
                std::to_string(target_cell().j) + "), at " + num(views().target_level_m) + " m");
}

Smoke::Verdict Smoke::check_home_3d() {
    if (phase_ == 0) {
        press(SDLK_HOME, SDL_SCANCODE_HOME, [this]() -> std::optional<std::string> {
            ViewState expected = views();
            fit_camera(expected, controls().map.water->fill.filled, f_->map,
                           f_->size.viewport);
            return same(views().camera, expected.camera) &&
                           views().target_level_m == expected.target_level_m
                       ? std::nullopt
                       : std::optional<std::string>("Home did not fit the camera");
        });
        phase_ = 1;
        return wait("the key events");
    }
    return pass("fitted");
}

// Right-dragging against the map's edge while a run plays must leave the target
// where it is, with the height it had: the S25 fix, which no unit test covers.
// The target is dragged west, to a cell of the closed west edge, which uplift
// keeps raising, and held there with the pointer still moving.
Smoke::Verdict Smoke::check_edge_drag_during_run() {
    const lm::vec3 target = views().camera.target;
    switch (phase_) {
        case 0:
            start_run(controls());
            queue(move_to(map_point()));
            queue(button_step(SDL_BUTTON_RIGHT, true));
            edge_previous_ = target;
            edge_sign_ = 1.0f;
            edge_moves_ = 0;
            edge_still_frames_ = 0;
            edge_moved_ = false;
            phase_ = 1;
            return wait("the events");
        case 1:
            return edge_approach(target);
        case 2:
            return edge_push_on(target);
        default:
            if (!script_.empty() || !settled()) {
                return wait("the run to stop");
            }
            return pass("cell (" + std::to_string(edge_cell_.i) + ", " +
                        std::to_string(edge_cell_.j) + ") rose from " + num(edge_height_) + " to " +
                        num(filled_at(edge_cell_)) + " m, the target stayed at " +
                        num(edge_level_) + " m");
    }
}

// Moves the target west until it stops, then takes down what the run's pictures
// will be compared with.
Smoke::Verdict Smoke::edge_approach(const lm::vec3& target) {
    if (edge_moves_ > 0) {
        const bool still = same_ground_position(target, edge_previous_);
        // The first move that moves the target shows which way the pointer must go.
        if (!edge_moved_ && !still && target.x > edge_previous_.x) {
            edge_sign_ = -1.0f;
        }
        edge_moved_ = edge_moved_ || !still;
        edge_still_frames_ = still ? edge_still_frames_ + 1 : 0;
    }
    edge_previous_ = target;
    if (edge_moves_ == 0 || !edge_moved_ || edge_still_frames_ < 3) {
        queue(move_by(edge_sign_ * edge_drag_px, 0.0f));
        ++edge_moves_;
        return wait("the target to reach the map's edge");
    }
    edge_cell_ = target_cell();
    if (edge_cell_.i != 0) {
        return fail("the drag ended at cell (" + std::to_string(edge_cell_.i) + ", " +
                    std::to_string(edge_cell_.j) + "), not at the west edge");
    }
    edge_clamped_ = target;
    edge_level_ = views().target_level_m;
    edge_height_ = filled_at(edge_cell_);
    edge_last_steps_ = shown_steps();
    edge_pictures_ = 0;
    phase_ = 2;
    return edge_push_on(target);
}

// Pushes on against the edge until three pictures have come, and checks that the
// target and its height stayed, though the ground under it rose.
Smoke::Verdict Smoke::edge_push_on(const lm::vec3& target) {
    if (!same_ground_position(target, edge_clamped_)) {
        return fail("the target moved while pushed against the edge");
    }
    if (views().target_level_m != edge_level_) {
        return fail("the target's height followed the run, from " + num(edge_level_) + " to " +
                    num(views().target_level_m) + " m");
    }
    if (shown_steps() != edge_last_steps_) {
        edge_last_steps_ = shown_steps();
        ++edge_pictures_;
    }
    if (edge_pictures_ < 3) {
        queue(move_by(edge_sign_ * edge_drag_px, 0.0f));
        return wait("3 pictures while pushing on the edge");
    }
    if (filled_at(edge_cell_) == edge_height_) {
        const bool sea = controls().map.water->fill.sea.at(edge_cell_.i, edge_cell_.j) != 0;
        return fail("the ground under the target did not change over 3 pictures (cell (" +
                    std::to_string(edge_cell_.i) + ", " + std::to_string(edge_cell_.j) +
                    (sea ? ", sea" : "") + ")); the script is void");
    }
    queue(button_step(SDL_BUTTON_RIGHT, false));
    controls().sim.pause();
    phase_ = 3;
    return wait("the run to stop");
}

Smoke::Verdict Smoke::check_key_v_to_2d() {
    if (phase_ == 0) {
        press(SDLK_V, SDL_SCANCODE_V, [this]() -> std::optional<std::string> {
            return views().mode == ViewMode::map_2d
                       ? std::nullopt
                       : std::optional<std::string>("V did not switch back to 2D");
        });
        phase_ = 1;
        return wait("the key events");
    }
    return pass("back in 2D");
}
