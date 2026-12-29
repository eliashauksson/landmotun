#include "smoke.hpp"

#include <array>
#include <cmath>
#include <string>

#include "core/flight.hpp"

// The smoke run's checks of steering in flight: every key, the mouse, the picture that tilts and
// the stall. The other checks of flying are in smoke_flight_checks.cpp.

namespace {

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

}  // namespace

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
