#include "smoke.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string>

#include "core/flight.hpp"
#include "core/timer.hpp"
#include "message_box.hpp"
#include "run_controls.hpp"

// The smoke run's checks of flying: how a flight starts, is steered, crashes and ends, and what is
// on screen meanwhile. How the plane flies belongs to test_flight.

namespace {

constexpr double start_azimuth_deg = 40.0;
constexpr double steered_rad = 4.0 * lm::radians_per_degree;  // what a held key has to reach
// Below this in radians, and radians a second, a turn has ended.
constexpr double settled_rad = 1e-4;
// How near the climb has to be to the one that is kept, for so many frames: the nose stops when
// the key is let go, and the path comes up to it a little later.
constexpr double kept_rad = 0.1 * lm::radians_per_degree;
constexpr int kept_frames = 10;
// How far the picture may be off the wings: it follows the nose eye_time_s late, which at heights
// 2x and the 55 to 74 degrees of bank that check_fly_tilt reaches is up to 2.5 degrees.
constexpr double most_off_wings_deg = 3.0;
// By how much bank and climb may change without a key.
constexpr double steady_rad = 0.2 * lm::radians_per_degree;
constexpr double beyond_edge_s = 1.0;
constexpr ImVec2 smallest_size{800.0f, 800.0f};  // at the display's scale 1

constexpr const char* controls_over_land[] = {"top",       "view",        "colours", "legend",
                                              "bar/play",  "notice/look", "card",    "pin",
                                              "processes", "numbers"};

struct SteeringKey {
    const char* name;
    SDL_Keycode key;
    SDL_Scancode scancode;
    double (*value)(const lm::Flight&);
    double change;  // to wait for
};
double slip_rad(const lm::Flight& plane) { return plane.slip_rad; }
double motor(const lm::Flight& plane) { return plane.motor; }
constexpr std::array steering_keys{
    SteeringKey{"D", SDLK_D, SDL_SCANCODE_D, lm::bank_rad, steered_rad},
    SteeringKey{"A", SDLK_A, SDL_SCANCODE_A, lm::bank_rad, -steered_rad},
    SteeringKey{"W", SDLK_W, SDL_SCANCODE_W, lm::climb_rad, -steered_rad},
    SteeringKey{"S", SDLK_S, SDL_SCANCODE_S, lm::climb_rad, steered_rad},
    SteeringKey{"E", SDLK_E, SDL_SCANCODE_E, slip_rad, steered_rad},
    SteeringKey{"Q", SDLK_Q, SDL_SCANCODE_Q, slip_rad, -steered_rad},
    SteeringKey{"up arrow", SDLK_UP, SDL_SCANCODE_UP, motor, 0.1},
    SteeringKey{"down arrow", SDLK_DOWN, SDL_SCANCODE_DOWN, motor, -0.1}};
// D, A, W and S have a check, and the others, from E on, a second one: a computer without a
// graphics card needs more than check_timeout_s for all of them.
constexpr std::size_t first_other_key = 4;

bool nearly(double value, double expected) { return std::abs(value - expected) <= 1e-6; }

bool stick_in_middle(const lm::Flight& plane) {
    return plane.stick_pitch == 0.0 && plane.stick_roll == 0.0 && plane.stick_yaw == 0.0;
}

double heading_deg_of(const lm::Flight& plane) {
    return lm::heading_rad(plane) / lm::radians_per_degree;
}

}  // namespace

void Smoke::show_all_of_map(ViewMode mode) {
    controls().pin.reset();
    switch_view(views(), mode, controls().map, f_->map, f_->size.viewport);
    whole_map(views(), controls().map, f_->map, f_->size.viewport);
}

std::optional<double> Smoke::ground_under(const lm::vec3& at) const {
    return ground_shown(views(), controls().map, f_->map, {at.x, at.y});
}

std::optional<std::string> Smoke::wrong_ground() const {
    const lm::MapData& map = controls().map;
    const lm::MapExtent land = lm::shown_extent(f_->map.extent());
    const int finest = lm::detail_finest_level(land.dx);
    ViewState with_room = views();
    with_room.detail = true;
    with_room.drawn.no_room_on_gpu = false;
    ViewState without_room = with_room;
    without_room.drawn.no_room_on_gpu = true;
    double most_apart_m = 0.0;
    constexpr int places = 200;
    for (int k = 1; k < places; ++k) {
        const double share = static_cast<double>(k) / places;
        const lm::WorldPoint place{land.origin_x + share * land.nx * land.dx,
                                   land.origin_y + 0.5 * land.ny * land.dx};
        const double fine_m = level_at(map, finest, place);
        const double cells_m = level_at(map, 0, place);
        most_apart_m = std::max(most_apart_m, std::abs(fine_m - cells_m));
        if (ground_shown(with_room, map, f_->map, place) != fine_m) {
            return "the ground under the plane is not the finest";
        }
        if (ground_shown(without_room, map, f_->map, place) != cells_m) {
            return "without room on the GPU the ground is not that of the cells";
        }
    }
    return most_apart_m > 1.0 ? std::nullopt
                              : std::optional<std::string>(
                                    "the finest ground is that of the cells; the script is void");
}

std::optional<std::string> Smoke::not_at_start(double heading_deg) const {
    const lm::Flight& plane = views().flight.plane;
    const std::optional<double> ground = ground_under(plane.at);
    if (!ground) {
        return "the plane is not over the land";
    }
    const bool jet = views().flight.chosen == &lm::jet_plane;
    const double over_ground_m = jet ? 1500.0 : 450.0;
    if (!nearly(plane.at.z - *ground, over_ground_m)) {
        return "the plane is " + num(plane.at.z - *ground) + " m above the ground, not " +
               num(over_ground_m);
    }
    if (plane.kind != views().flight.chosen || plane.speed_m_s != (jet ? 250.0 : 61.0) ||
        lm::climb_rad(plane) != 0.0 || lm::bank_rad(plane) != 0.0 ||
        plane.kept_climb_rad != 0.0 || plane.roll_rad_s != 0.0 || plane.nose_rad_s != 0.0 ||
        plane.slip_rad != 0.0 || !nearly(lm::load_g(plane), 1.0) ||
        plane.motor != (jet ? 0.5 : 0.75)) {
        return "the plane is not level at cruising speed";
    }
    if (!stick_in_middle(plane)) {
        return "the stick is not in the middle";
    }
    const lm::CameraBasis nose = lm::drawn_attitude(plane, 1.0);  // without slip
    if (lm::length(plane.eye_way - nose.forward) > 1e-9 ||
        lm::length(plane.eye_up - nose.up) > 1e-9) {
        return "the eye does not look along the nose, with its up the plane's";
    }
    if (!nearly(heading_deg_of(plane), heading_deg)) {
        return "the plane heads " + num(heading_deg_of(plane)) + ", not " + num(heading_deg);
    }
    return std::nullopt;
}

std::optional<Smoke::Verdict> Smoke::after_take_off() {
    if (phase_ == 0) {
        show_all_of_map(ViewMode::terrain_3d);
        click_control("view/fly");
        click(land_point(), false);
        return go_on(1, "the clicks");
    }
    if (phase_ == 1 && !in_flight(views())) {
        return wait("the start");
    }
    return std::nullopt;
}

void Smoke::end_flight(Seen seen) {
    press(SDLK_ESCAPE, SDL_SCANCODE_ESCAPE, [this, seen]() -> std::optional<std::string> {
        if (views().flight.phase != FlightPhase::off || views().mode != ViewMode::terrain_3d) {
            return "Esc did not end the flight in 3D";
        }
        return seen ? seen() : std::nullopt;
    });
}

// Gives up by Fly, by Esc and by H, and Esc leaves an open panel then.
Smoke::Verdict Smoke::check_fly_given_up() {
    ControlsState& state = controls();
    if (phase_ != 0) {
        state.pin.reset();
        state.open_panel = Panel::none;
        return pass("by Fly, Esc and H; then a click pinned the card");
    }
    const auto phase_is = [this](FlightPhase phase, const char* otherwise) {
        return expect([this, phase] { return views().flight.phase == phase; }, otherwise);
    };
    close_message(state);
    show_all_of_map(ViewMode::terrain_3d);
    click_control("view/fly", phase_is(FlightPhase::choosing, "Fly did not ask for a start"));
    click_control("view/fly", phase_is(FlightPhase::off, "a second Fly did not give up"));
    press(SDLK_F, SDL_SCANCODE_F, expect([this, &state] {
              state.open_panel = Panel::processes;
              return views().flight.phase == FlightPhase::choosing;
          }, "F did not ask for a start"));
    press(SDLK_ESCAPE, SDL_SCANCODE_ESCAPE, expect([this, &state] {
              return views().flight.phase == FlightPhase::off &&
                     state.open_panel == Panel::processes;
          }, "Esc did not give up the start alone"));
    press(SDLK_ESCAPE, SDL_SCANCODE_ESCAPE);  // the panel
    press(SDLK_F, SDL_SCANCODE_F);
    press(SDLK_H, SDL_SCANCODE_H, phase_is(FlightPhase::off, "H did not give up the start"));
    press(SDLK_F, SDL_SCANCODE_F, phase_is(FlightPhase::off, "F asked for a start while hidden"));
    press(SDLK_H, SDL_SCANCODE_H);
    click(land_point(), false, pinned_at_pointer("3D after a start given up"));
    return go_on(1, "the events");
}

Smoke::Verdict Smoke::check_fly_sky() {
    if (phase_ != 0) {
        return pass("it goes on waiting for a click on the land");
    }
    show_all_of_map(ViewMode::terrain_3d);
    click_control("view/fly");
    const ImVec2 size = window_size();
    click({0.5f * size.x, 0.1f * size.y}, false, [this]() -> std::optional<std::string> {
        if (spot_under_pointer()) {
            return "there is ground beside the map; the script is void";
        }
        return views().flight.phase == FlightPhase::choosing && !controls().pin
                   ? std::nullopt
                   : std::optional<std::string>("a click on the sky did something");
    });
    queue_frame(expect([this] { return views().flight.phase == FlightPhase::choosing; },
                       "a frame after a click on the sky no start is asked for"));
    press(SDLK_ESCAPE, SDL_SCANCODE_ESCAPE);
    return go_on(1, "the events");
}

std::optional<std::string> Smoke::not_waiting_there() {
    if (views().flight.phase != FlightPhase::waiting || controls().run.status.playing ||
        controls().pin) {
        return "the click did not pause the run for a start, or pinned the card";
    }
    if (!controls().run.held) {
        return "the run can be played again while the start waits";
    }
    const lm::ViewportPx viewport = f_->size.viewport;
    const lm::WorldPoint& at = views().flight.start;
    const auto drawn_at = lm::pixel_of(
        views().camera, viewport,
        {at.x, at.y, drawn_height(views(), controls().map, f_->map, viewport, at)});
    const auto mouse = mouse_pixel(f_->size);
    // More of the run to wait for than one step, which may be done by now.
    for (int i = 0; i < 5; ++i) {
        controls().sim.step(lm::run_settings(controls().run.started_with.value()));
    }
    return drawn_at && mouse &&
                   std::hypot(drawn_at->x - mouse->x, drawn_at->y - mouse->y) < 2.0
               ? std::nullopt
               : std::optional<std::string>("the start is not the clicked spot");
}

std::optional<std::string> Smoke::not_over_land_ahead() const {
    const lm::Flight& plane = views().flight.plane;
    const lm::OrbitCamera& camera = views().camera;
    const lm::WorldPoint ahead = lm::place_ahead(plane, lm::shown_extent(f_->map.extent()));
    const lm::OrbitLimits limits = camera_limits(views(), f_->map, f_->size.viewport);
    if (camera.target.x != ahead.x || camera.target.y != ahead.y ||
        !nearly(camera.azimuth_deg, heading_deg_of(plane)) ||
        camera.elevation_deg != 25.0 ||
        camera.distance_m != std::clamp(2500.0, limits.min_distance_m, limits.max_distance_m) ||
        views().target_level_m != ground_at_target()) {
        return "after the flight the view does not show the land ahead";
    }
    return std::nullopt;
}

Smoke::Verdict Smoke::check_fly_start() {
    ControlsState& state = controls();
    const FlightView& flight = views().flight;
    const lm::SimStatus& run = state.run.status;
    switch (phase_) {
        case 0:
            show_all_of_map(ViewMode::terrain_3d);
            views().camera.azimuth_deg = start_azimuth_deg;
            count_from_now();
            start_run(state);
            return go_on(1, "the run");
        case 1:
            if (!run.playing || shown_steps() == baseline_steps_) {
                return wait("a step shown while playing");
            }
            click_control("view/fly");
            click(land_point(), false, [this] { return not_waiting_there(); });
            return go_on(2, "the clicks");
        case 2: {
            if (!in_flight(views())) {
                return wait("the step in progress and the start");
            }
            if (!settled()) {
                return fail("the flight began before the run's last picture");
            }
            if (flight.plane.at.x != flight.start.x || flight.plane.at.y != flight.start.y) {
                return fail("the plane is not above the clicked spot");
            }
            if (const auto problem = not_at_start(start_azimuth_deg)) {
                return fail(*problem);
            }
            if (const auto problem = wrong_ground()) {
                return fail(*problem);
            }
            baseline_steps_ = shown_steps();
            press(SDLK_SPACE, SDL_SCANCODE_SPACE, expect([&run] { return !run.playing; },
                                                         "Space plays in flight"));
            type('.', {});
            queue_frames(20);
            return go_on(3, "Space and the full stop");
        }
        case 3:
            if (run.playing || !run.idle || run.steps != baseline_steps_) {
                return fail("the run went on in flight");
            }
            end_flight([this, &run] {
                return run.playing ? std::optional<std::string>("the run plays after the flight")
                                   : not_over_land_ahead();
            });
            return go_on(4, "Esc");
        default:
            return pass("450 m above " + num(flight.start.x) + ", " + num(flight.start.y) +
                        ", with the run paused at step " + std::to_string(baseline_steps_));
    }
}

// As after a step whose picture could not be made: the steps shown stay behind.
Smoke::Verdict Smoke::check_fly_after_failed_picture() {
    if (phase_ == 0) {
        --controls().run.last.value().steps;
    }
    if (const std::optional<Verdict> waiting = after_take_off()) {
        return *waiting;
    }
    if (phase_ == 1) {
        ++controls().run.last.value().steps;
        end_flight();
        return go_on(2, "Esc");
    }
    return pass("it does not wait for a picture that never comes");
}

std::optional<std::string> Smoke::flight_changed() const {
    const lm::Flight& plane = views().flight.plane;
    const lm::Flight& kept = kept_flight_;
    if (std::abs(lm::bank_rad(plane) - lm::bank_rad(kept)) > steady_rad ||
        std::abs(lm::climb_rad(plane) - lm::climb_rad(kept)) > steady_rad ||
        plane.motor != kept.motor) {
        return "without a key the plane does not fly on as it did";
    }
    if (views().camera != start_camera_ || controls().pin) {
        return "the mouse moved the 3D view or pinned the card in flight";
    }
    if (SDL_GetWindowRelativeMouseMode(f_->window)) {
        return "the window has taken the mouse";
    }
    return std::nullopt;
}

void Smoke::use_mouse_in_flight() {
    const Seen nothing_done = [this]() -> std::optional<std::string> {
        if (lm::heading_rad(views().flight.plane) != lm::heading_rad(kept_flight_)) {
            return "the mouse turned the plane";
        }
        if (ImGui::GetMouseCursor() != ImGuiMouseCursor_None) {
            return "the pointer is not hidden in flight";
        }
        return flight_changed();
    };
    click(map_point(), false, nothing_done);
    queue(move_by(120.0f, -80.0f, nothing_done));
    queue(wheel_step(3.0f, nothing_done));
    queue_frame(nothing_done);
}

Smoke::Verdict Smoke::check_fly_steering() {
    return steer_with(0, first_other_key, "D, A, W and S; then it flew on so");
}

Smoke::Verdict Smoke::check_fly_rudder_and_motor() {
    return steer_with(first_other_key, steering_keys.size(),
                      "E, Q and the arrows; then it flew on so, and the mouse did nothing");
}

// Each key is held until it has done something and let go; then the plane has to fly on so.
Smoke::Verdict Smoke::steer_with(std::size_t first, std::size_t end, const char* done) {
    lm::Flight& plane = views().flight.plane;
    if (phase_ == 0) {
        flight_key_ = first;
    }
    if (const std::optional<Verdict> waiting = after_take_off()) {
        return *waiting;
    }
    switch (phase_) {
        case 1:
            // Level, where the flight began.
            if (flight_key_ == first) {
                spot_ = plane.at;
                start_camera_ = views().camera;
            }
            plane = kept_flight_ = lm::start_flight(spot_, 0.0);
            if (flight_key_ == end) {
                if (end == steering_keys.size()) {
                    use_mouse_in_flight();
                }
                end_flight();
                return go_on(5, "Esc");
            }
            queue(key_step(steering_keys[flight_key_].key, steering_keys[flight_key_].scancode,
                           true, SDL_KMOD_NONE));
            return go_on(2, steering_keys[flight_key_].name);
        case 2: {
            const SteeringKey& key = steering_keys[flight_key_];
            const double change = key.value(plane) - key.value(kept_flight_);
            if (std::abs(change) < std::abs(key.change)) {
                return wait(std::string(key.name) + " to do something");
            }
            if (change * key.change < 0.0) {
                return fail(std::string(key.name) + " does the opposite");
            }
            queue(key_step(key.key, key.scancode, false, SDL_KMOD_NONE));
            still_frames_ = 0;
            return go_on(3, "the key let go");
        }
        case 3:
            if (!stick_in_middle(plane)) {
                return wait("the stick to be back in the middle");
            }
            if (std::abs(plane.roll_rad_s) > settled_rad ||
                std::abs(plane.slip_rad) > settled_rad) {
                return wait("the plane to stop turning about itself");
            }
            if (steering_keys[flight_key_].value == lm::climb_rad) {
                const double off = std::abs(lm::climb_rad(plane) - plane.kept_climb_rad);
                still_frames_ = off < kept_rad ? still_frames_ + 1 : 0;
                if (still_frames_ < kept_frames) {
                    return wait("the plane to come to the climb it keeps");
                }
            }
            kept_flight_ = plane;
            queue_frames(29);
            queue_frame([this] { return flight_changed(); });
            return go_on(4, "30 frames");
        case 4:
            ++flight_key_;
            return go_on(1, "the next key");
        default:
            return pass(done);
    }
}

std::optional<std::string> Smoke::arrows_moved_focus() const {
    return ImGui::GetIO().NavVisible
               ? std::optional<std::string>("an arrow key in flight moved the interface's focus")
               : std::nullopt;
}

// Esc, and then frames that need nothing of the flight any more.
void Smoke::end_flight_for_good() {
    // Before the mouse moves: that hides the focus.
    end_flight([this] { return arrows_moved_focus(); });
    for (int k = 0; k < 10; ++k) {
        queue_frame([this]() -> std::optional<std::string> {
            if (views().drawn.detail.ahead_needed != 0) {
                return "after the flight tiles are still made for the view ahead";
            }
            return std::nullopt;
        });
    }
}

std::optional<std::string> Smoke::picture_not_tilted() {
    const FlightView& flight = views().flight;
    const lm::vec3 wings = lm::drawn_attitude(flight.plane, views().exaggeration).right;
    kept_value_ = lm::length(flight.camera.axes.right - wings) / lm::radians_per_degree;
    if (kept_value_ > most_off_wings_deg) {
        return "the picture is " + num(kept_value_) + " degrees off the wings";
    }
    return lm::bank_rad(flight.plane) < 40.0 * lm::radians_per_degree
               ? std::optional<std::string>("the bank was not kept")
               : std::nullopt;
}

// A bank that is kept, whose picture tilts with it, then a stall.
Smoke::Verdict Smoke::check_fly_tilt() {
    FlightView& flight = views().flight;
    lm::Flight& plane = flight.plane;
    if (phase_ == 0) {
        most_ahead_ = 0;
    }
    if (const std::optional<Verdict> waiting = after_take_off()) {
        return *waiting;
    }
    most_ahead_ = std::max(most_ahead_, views().drawn.detail.ahead_needed);
    air_s_ += std::min(static_cast<double>(ImGui::GetIO().DeltaTime), 0.1);  // as the plane's
    const auto key = [this](SDL_Keycode code, SDL_Scancode scancode, bool down) {
        queue(key_step(code, scancode, down, SDL_KMOD_NONE,
                       [this] { return arrows_moved_focus(); }));
    };
    switch (phase_) {
        case 1:
            for (const bool down : {true, false}) {
                key(SDLK_UP, SDL_SCANCODE_UP, down);
                key(SDLK_DOWN, SDL_SCANCODE_DOWN, down);
            }
            return go_on(2, "the arrows");
        case 2:
            // Once the view and what is around it have their tiles.
            if (most_ahead_ == 0) {
                return wait("tiles needed by the view ahead");
            }
            key(SDLK_D, SDL_SCANCODE_D, true);
            return go_on(3, "D");
        case 3:
            if (lm::bank_rad(plane) < 45.0 * lm::radians_per_degree) {
                return wait("a bank of 45 degrees");
            }
            // 1.5 s at 61 m/s are 91 m.
            if (!flight.ahead || lm::length(flight.ahead->eye - flight.camera.eye) < 50.0) {
                return fail("the view ahead is not where the eye will be");
            }
            key(SDLK_D, SDL_SCANCODE_D, false);
            air_s_ = 0.0;
            return go_on(4, "D let go");
        case 4: {
            if (air_s_ < 1.0) {
                kept_propeller_rad_ = flight.propeller_rad;
                return wait("a second in the air");
            }
            if (flight.propeller_rad == kept_propeller_rad_) {
                return fail("the propeller stands with the motor on");
            }
            if (const auto problem = picture_not_tilted()) {
                return fail(*problem);
            }
            const double ground_m = ground_under(plane.at).value_or(0.0);
            plane = lm::start_flight({plane.at.x, plane.at.y, ground_m + 300.0}, 0.0);
            plane.speed_m_s = 32.0;
            plane.motor = 0.0;
            kept_propeller_rad_ = flight.propeller_rad;
            key(SDLK_S, SDL_SCANCODE_S, true);
            air_s_ = 0.0;
            return go_on(5, "S");
        }
        case 5:
            if (!flight.line.starts_with("stalled: let go of S   motor")) {
                return air_s_ > 5.0 ? fail("no stall in 5 s: \"" + flight.line + "\"")
                                    : wait("the stall");
            }
            key(SDLK_S, SDL_SCANCODE_S, false);
            air_s_ = 0.0;
            return go_on(6, "S let go");
        case 6:
            if (air_s_ < 1.0) {
                return wait("a second without S");
            }
            if (flight.propeller_rad != kept_propeller_rad_) {
                return fail("the propeller turns with the motor off");
            }
            if (!flight.line.starts_with("motor")) {
                return fail("a second after S was let go: \"" + flight.line + "\"");
            }
            // As when it falls over by itself.
            plane.alpha_rad = lm::small_plane.most_pulled_rad;
            queue_frame([this]() -> std::optional<std::string> {
                return views().flight.line.starts_with("motor")
                           ? std::nullopt
                           : std::optional("without S: \"" + views().flight.line + "\"");
            });
            end_flight_for_good();
            return go_on(7, "Esc");
        default:
            return pass("the picture " + num(kept_value_) + " degrees off the wings, " +
                        std::to_string(most_ahead_) + " tiles needed ahead");
    }
}

std::optional<std::string> Smoke::plane_not_in_picture() const {
    using Surface = std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)>;
    const std::string file = last_screenshot();
    const Surface read(
        SDL_LoadPNG_IO(SDL_IOFromConstMem(file.data(), file.size()), true), SDL_DestroySurface);
    const Surface picture(
        read ? SDL_ConvertSurface(read.get(), SDL_PIXELFORMAT_RGB24) : nullptr,
        SDL_DestroySurface);
    if (!picture) {
        return "the picture cannot be read";
    }
    // Only the plane's paint is so red.
    ImVec2 low(static_cast<float>(picture->w), static_cast<float>(picture->h));
    ImVec2 high(0.0f, 0.0f);
    for (int y = 0; y < picture->h; ++y) {
        const auto* row = static_cast<const std::uint8_t*>(picture->pixels) + y * picture->pitch;
        for (int x = 0; x < picture->w; ++x) {
            const std::uint8_t* rgb = row + 3 * x;
            if (rgb[0] > 5 * rgb[1] / 2 && rgb[0] > 5 * rgb[2] / 2) {
                const ImVec2 at(static_cast<float>(x), static_cast<float>(y));
                low = ImVec2(std::min(low.x, at.x), std::min(low.y, at.y));
                high = ImVec2(std::max(high.x, at.x), std::max(high.y, at.y));
            }
        }
    }
    if (high.x == 0.0f) {
        return "the plane is not drawn";
    }
    // In the middle, 30 m ahead and 4.2 m below the line of sight, whose half picture is 12.4 m
    // high there. The small plane's red is 11 m wide; the jet's 9.8, from one wing's tip to the
    // other's, which lie 1.7 m further back, and up to 3.4 m above them on its fin.
    const bool jet = views().flight.chosen == &lm::jet_plane;
    const float expected_wide = jet ? 0.833f : 0.885f;
    const float expected_below = jet ? 0.2f : 0.34f;
    const float half = 0.5f * static_cast<float>(picture->h);
    const float wide = (high.x - low.x) / half;
    const float middle = (0.5f * (high.x + low.x) - 0.5f * static_cast<float>(picture->w)) / half;
    const float below = 0.5f * (high.y + low.y) / half - 1.0f;
    return std::abs(wide - expected_wide) < 0.02f && std::abs(middle) < 0.01f &&
                   std::abs(below - expected_below) < 0.1f
               ? std::nullopt
               : std::optional<std::string>("the plane is " + num(wide) + " wide, " +
                                            num(middle) + " to the right and " + num(below) +
                                            " below the middle, in half pictures");
}

void Smoke::take_flight_pictures() {
    const std::string& folder = controls().screenshot_dir;
    counted_files_ = count_files(folder, ".png");
    press(SDLK_F12, SDL_SCANCODE_F12);
    queue_frame(expect([this, &folder] {
        return count_files(folder, ".png") == counted_files_ + 1 && !drawn("message");
    }, "F12 took no picture in flight, or its message is drawn"));
    queue_frame([this] { return plane_not_in_picture(); });
    end_flight();
    queue_frames(3);
    press(SDLK_F12, SDL_SCANCODE_F12);
    queue_frame(expect([this] { return plane_not_in_picture() == "the plane is not drawn"; },
                       "after the flight the picture still has the plane's red"));
}

Smoke::Verdict Smoke::check_fly_screen() {
    ControlsState& state = controls();
    const FlightView& flight = views().flight;
    if (const std::optional<Verdict> waiting = after_take_off()) {
        return *waiting;
    }
    switch (phase_) {
        case 1:
            // All that could be drawn.
            pin_middle();
            state.open_panel = Panel::processes;
            press(SDLK_V, SDL_SCANCODE_V);
            press(SDLK_F1, SDL_SCANCODE_F1);
            press(SDLK_H, SDL_SCANCODE_H);
            queue_frame([this, &state, &flight]() -> std::optional<std::string> {
                if (!in_flight(views()) || views().mode != ViewMode::terrain_3d || state.hidden ||
                    state.open_panel != Panel::processes) {
                    return "V, F1 or H did something in flight";
                }
                for (const char* name : controls_over_land) {
                    if (drawn(name)) {
                        return std::string("in flight \"") + name + "\" is drawn";
                    }
                }
                if (!drawn("bar") || !drawn("notice")) {
                    return "in flight the line or the corner's text is missing";
                }
                return flight.line.starts_with("motor  75 %   speed 2") &&
                               flight.line.ends_with(" m")
                           ? std::nullopt
                           : std::optional<std::string>("the line says \"" + flight.line + "\"");
            });
            take_flight_pictures();
            return go_on(2, "the events");
        default:
            for (const char* name : controls_over_land) {
                // Whether the pin and its card are in sight is up to the view.
                if (!drawn(name) && std::string(name) != "pin" && std::string(name) != "card") {
                    return fail(std::string("after the flight \"") + name + "\" is not drawn");
                }
            }
            state.pin.reset();
            state.show_numbers = false;
            state.open_panel = Panel::none;
            return pass("\"" + flight.line + "\"");
    }
}

Smoke::Verdict Smoke::check_fly_crash() {
    FlightView& flight = views().flight;
    const lm::Flight& plane = flight.plane;
    if (const std::optional<Verdict> waiting = after_take_off()) {
        return *waiting;
    }
    switch (phase_) {
        case 1:
            // For a short dive, from 60 m up.
            flight.plane = lm::start_flight(plane.at - lm::vec3{0.0, 0.0, 390.0},
                                            start_azimuth_deg * lm::radians_per_degree);
            flight.plane.motor = 0.5;
            queue(key_step(SDLK_W, SDL_SCANCODE_W, true, SDL_KMOD_NONE));
            return go_on(2, "the dive");
        case 2: {
            if (flight.phase != FlightPhase::crashed) {
                return wait("the dive to end on the ground");
            }
            const double over = plane.at.z - ground_under(plane.at).value_or(0.0);
            if (over < 1.0 || over >= 2.0) {
                return fail("the crash is " + num(over) + " m above the ground");
            }
            kept_flight_ = plane;
            counted_from_ = std::chrono::steady_clock::now();
            queue(key_step(SDLK_W, SDL_SCANCODE_W, false, SDL_KMOD_NONE));
            queue_frame(expect([this] {
                return drawn("crash") && drawn("bar") && views().flight.plane.at == kept_flight_.at;
            }, "the message after a crash is not drawn, or the plane moves"));
            return go_on(3, "the message");
        }
        case 3: {
            if (flight.phase != FlightPhase::flying) {
                return wait("the plane to be in the air again");
            }
            if (plane.at.x != kept_flight_.at.x || plane.at.y != kept_flight_.at.y) {
                return fail("the plane is not above the place of the crash");
            }
            if (const auto problem = not_at_start(heading_deg_of(kept_flight_))) {
                return fail(*problem);
            }
            if (drawn("crash")) {
                return fail("the message is still drawn");
            }
            kept_value_ = lm::seconds_since(counted_from_);
            if (kept_value_ < 1.3 || kept_value_ > 2.0) {  // 1.5 s, give or take a few frames
                return fail("the message stood for " + num(kept_value_) + " s");
            }
            end_flight();
            return go_on(4, "Esc");
        }
        default:
            return pass("back in the air after " + num(kept_value_) + " s");
    }
}

// Chosen by the cards, flown, crashed and flown again; the choice outlives the flight.
Smoke::Verdict Smoke::check_fly_jet() {
    FlightView& flight = views().flight;
    const auto chosen = [this](const lm::PlaneKind& kind, const char* otherwise) {
        return expect([this, &kind] { return views().flight.chosen == &kind; }, otherwise);
    };
    switch (phase_) {
        case 0:
            show_all_of_map(ViewMode::terrain_3d);
            views().camera.azimuth_deg = start_azimuth_deg;
            queue_frame(expect([this] { return !drawn("planes/jet"); },
                               "the planes are offered before Fly"));
            click_control("view/fly");
            click_control("planes/jet", chosen(lm::jet_plane, "the card did not choose the jet"));
            click_control("planes/small plane",
                          chosen(lm::small_plane, "the card did not choose the small plane"));
            click_control("planes/jet", chosen(lm::jet_plane, "the jet was not chosen again"));
            click(land_point(), false);
            return go_on(1, "the clicks");
        case 1:
            if (!in_flight(views())) {
                return wait("the start");
            }
            if (const auto problem = not_at_start(start_azimuth_deg)) {
                return fail(*problem);
            }
            type('1', chosen(lm::jet_plane, "1 chose another plane in flight"));
            press(SDLK_F12, SDL_SCANCODE_F12);
            queue_frames(1);
            queue_frame([this] { return plane_not_in_picture(); });
            queue_frame([this, &flight]() -> std::optional<std::string> {
                flight.plane.at.z = ground_under(flight.plane.at).value_or(0.0) + 1.0;
                return std::nullopt;
            });
            return go_on(2, "the picture and the crash");
        case 2:
            if (flight.phase != FlightPhase::crashed) {
                return wait("the crash");
            }
            kept_flight_ = flight.plane;
            return go_on(3, "the message");
        case 3:
            if (flight.phase != FlightPhase::flying) {
                return wait("the jet to be in the air again");
            }
            if (flight.plane.at.x != kept_flight_.at.x || flight.plane.at.y != kept_flight_.at.y) {
                return fail("the jet is not above the place of the crash");
            }
            if (const auto problem = not_at_start(heading_deg_of(kept_flight_))) {
                return fail(*problem);
            }
            end_flight(chosen(lm::jet_plane, "the choice did not outlive the flight"));
            click_control("view/fly", chosen(lm::jet_plane, "Fly forgot the choice"));
            click_control("view/fly", expect([this] { return !before_flight(views()); },
                                             "Fly did not give the start up"));
            // F and 2 in one frame.
            queue_frame([this]() -> std::optional<std::string> {
                views().flight.chosen = &lm::small_plane;
                Step fly = key_step(SDLK_F, SDL_SCANCODE_F, true, SDL_KMOD_NONE);
                Step two = typed_step('2', {});
                SDL_PushEvent(&fly.event);
                SDL_PushEvent(&two.event);
                return std::nullopt;
            });
            queue_frames(1);
            queue_frame(expect([this] {
                return before_flight(views()) && views().flight.chosen == &lm::jet_plane;
            }, "2 in the frame of F did not choose the jet"));
            queue(key_step(SDLK_F, SDL_SCANCODE_F, false, SDL_KMOD_NONE));
            queue(key_step(SDLK_2, SDL_SCANCODE_2, false, SDL_KMOD_NONE));
            return go_on(4, "Esc and the choice");
        default:
            give_up_start(controls(), views());
            flight.chosen = &lm::small_plane;
            return pass("1500 m up at 900 km/h, and again after a crash");
    }
}

// From 2D, so northwards, and over the northern edge.
Smoke::Verdict Smoke::check_fly_edge() {
    FlightView& flight = views().flight;
    const lm::MapExtent land = lm::shown_extent(f_->map.extent());
    const double north_edge = lm::anchor_position(land, {0, land.ny - 1}).y;
    switch (phase_) {
        case 0:
            show_all_of_map(ViewMode::map_2d);
            click_control("view/fly");
            click(map_point(), false, expect([this] {
                const lm::vec2 at = mouse_pixel(f_->size).value();
                const lm::WorldPoint expected =
                    lm::pixel_to_world(views().flat, f_->size.viewport, at.x, at.y);
                const lm::WorldPoint& start = views().flight.start;
                return start.x == expected.x && start.y == expected.y;
            }, "the start is not the clicked spot of 2D"));
            return go_on(1, "the clicks");
        case 1:
            if (!in_flight(views())) {
                return wait("the start");
            }
            if (views().mode != ViewMode::terrain_3d) {
                return fail("a flight from 2D is not in 3D");
            }
            if (const auto problem = not_at_start(0.0)) {
                return fail(*problem);
            }
            flight.plane.at.y = north_edge - 30.0;
            return go_on(2, "the edge");
        case 2:
            if (flight.plane.at.y <= north_edge) {
                return wait("the plane to cross the edge");
            }
            counted_from_ = std::chrono::steady_clock::now();
            return go_on(3, "the flight outside");
        case 3:
            if (flight.phase != FlightPhase::flying || !flight.line.ends_with(" -")) {
                return fail("outside, the flight does not go on without a height: \"" +
                            flight.line + "\"");
            }
            if (lm::seconds_since(counted_from_) < beyond_edge_s) {
                return wait("the flight outside");
            }
            kept_value_ = flight.plane.at.y - north_edge;
            end_flight(expect([this, north_edge] {
                const lm::vec3& target = views().camera.target;
                return nearly(target.y, north_edge) && ground_under(target).has_value();
            }, "after the flight the target is not at the land's edge"));
            return go_on(4, "Esc");
        default:
            return pass("ended " + num(kept_value_) + " m outside, at the land's edge");
    }
}

Smoke::Verdict Smoke::check_fly_small_window() {
    if (const std::optional<Verdict> waiting = after_take_off()) {
        return *waiting;
    }
    switch (phase_) {
        case 1:
            asked_window_ = start_window_ = window_size();
            still_frames_ = 0;
            return go_on(2, "the small window");
        case 2:
            if (const std::optional<Verdict> waiting = settle_at(scaled(smallest_size))) {
                return *waiting;
            }
            if (const auto problem = crowded(std::array{"bar", "notice"})) {
                return fail(*problem);
            }
            return go_on(3, "the first size");
        case 3:
            if (const std::optional<Verdict> waiting = settle_at(start_window_)) {
                return *waiting;
            }
            end_flight();
            return go_on(4, "Esc");
        default:
            show_all_of_map(ViewMode::map_2d);
            return pass("the line and the corner's text at " + size_text(scaled(smallest_size)));
    }
}

// A page can only open in flight by itself, and a new map come in one that was asked for before.
Smoke::Verdict Smoke::check_fly_ended_by_others() {
    ControlsState& state = controls();
    const auto ended = [this, &state]() -> std::optional<std::string> {
        if (views().mode != ViewMode::terrain_3d || state.run.held) {
            return "the orbit camera is not back, or the run is still held";
        }
        return not_over_land_ahead();
    };
    switch (phase_) {
        case 2:
            if (views().flight.phase != FlightPhase::off) {
                return wait("the page to end the flight");
            }
            if (const auto problem = ended()) {
                return fail("a page: " + *problem);
            }
            show_page(state, Page::none);
            click_control("view/fly");
            click(land_point(), false);
            return go_on(3, "the clicks");
        case 3:
            if (!in_flight(views())) {
                return wait("the second start");
            }
            generate_action(state);
            return go_on(4, "the new map");
        case 4:
            if (views().flight.phase != FlightPhase::off) {
                return wait("the new map to end the flight");
            }
            if (state.map.world.time_s != 0.0) {
                return fail("the flight ended before the new map was there");
            }
            if (const auto problem = ended()) {
                return fail("a new map: " + *problem);
            }
            show_all_of_map(ViewMode::map_2d);
            return pass("by a page and by a new map, over the land ahead");
        default:
            if (const std::optional<Verdict> waiting = after_take_off()) {
                return *waiting;
            }
            show_page(state, Page::worlds);
            return go_on(2, "the page");
    }
}
