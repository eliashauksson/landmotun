#include "smoke.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <iterator>
#include <string>
#include <utility>

#include "message_box.hpp"
#include "run_controls.hpp"

// The smoke run's checks of the view group, of what a switch between 2D and 3D keeps, of the
// corner button with the 3D look behind it, and of the ground's colours in 3D.

namespace {

bool nearly(double value, double expected) {
    return std::abs(value - expected) <= 1e-12 * std::abs(expected);
}

bool nearly(const lm::View2D& a, const lm::View2D& b) {
    return nearly(a.centre_x, b.centre_x) && nearly(a.centre_y, b.centre_y) &&
           nearly(a.metres_per_pixel, b.metres_per_pixel);
}

}  // namespace

void Smoke::queue_drag(std::uint8_t button, float dx, float dy, Seen after) {
    queue(move_to(map_point()));
    queue(button_step(button, true));
    queue(move_by(dx, dy));
    queue(button_step(button, false, std::move(after)));
}

bool Smoke::whole_map_shown(ViewMode mode) const {
    if (views().mode != mode) {
        return false;
    }
    if (mode == ViewMode::map_2d) {
        return same(views().flat, lm::fit_view(f_->map.extent(), f_->size.viewport));
    }
    ViewState fitted = views();
    fit_camera(fitted, controls().map, f_->map, f_->size.viewport);
    return same(views().camera, fitted.camera) && views().target_level_m == fitted.target_level_m;
}

// Starts and ends with the whole map in 2D. The camera has not been fitted before.
Smoke::Verdict Smoke::check_switch_keeps_place() {
    if (phase_ != 0) {
        return pass("from " + num(start_flat_.metres_per_pixel) + " m per pixel, and from " +
                    num(start_camera_.distance_m) + " m away");
    }
    queue_drag(SDL_BUTTON_LEFT, -60.0f, 20.0f);
    queue(wheel_step(3.0f, [this]() -> std::optional<std::string> {
        start_flat_ = views().flat;
        const lm::View2D fitted = lm::fit_view(f_->map.extent(), f_->size.viewport);
        return start_flat_.centre_x != fitted.centre_x &&
                       start_flat_.metres_per_pixel < fitted.metres_per_pixel
                   ? std::nullopt
                   : std::optional<std::string>("the 2D view did not move; the script is void");
    }));
    // The first time with the angles of the fitted camera.
    click_control("view/3D", expect([this] {
                      ViewState fitted = views();
                      fit_camera(fitted, controls().map, f_->map, f_->size.viewport);
                      const lm::OrbitCamera expected = lm::orbit_from_flat(
                          fitted.camera, start_flat_, lm::shown_extent(f_->map.extent()),
                          f_->size.viewport);
                      const lm::OrbitCamera& camera = views().camera;
                      return views().mode == ViewMode::terrain_3d &&
                             same_ground_position(camera.target, expected.target) &&
                             camera.distance_m == expected.distance_m &&
                             camera.azimuth_deg == expected.azimuth_deg &&
                             camera.elevation_deg == expected.elevation_deg;
                  }, "\"3D\" did not show the 2D view's place at its size"));
    press(SDLK_V, SDL_SCANCODE_V, expect([this] {
              return views().mode == ViewMode::map_2d && nearly(views().flat, start_flat_);
          }, "V did not bring back the 2D view"));
    // From closer than the wheel goes in 2D.
    press(SDLK_V, SDL_SCANCODE_V);
    queue(move_to(map_point()));
    queue(wheel_step(wheel_to_limit, expect([this] {
        return views().camera.distance_m ==
               camera_limits(views(), f_->map, f_->size.viewport).min_distance_m;
    }, "the wheel did not reach the closest distance; the script is void")));
    // North is up already, but this moves the target to the ground in the middle (THE ANCHOR),
    // which V shows in 2D.
    press(SDLK_N, SDL_SCANCODE_N, expect([this] {
              start_camera_ = views().camera;
              return !views().zoomed;
          }, "N did not anchor the target"));
    press(SDLK_V, SDL_SCANCODE_V, expect([this] {
              return views().mode == ViewMode::map_2d &&
                     nearly(views().flat, lm::flat_from_orbit(start_camera_, f_->size.viewport));
          }, "V did not show the closest 3D view's place at its size"));
    press(SDLK_V, SDL_SCANCODE_V, expect([this] {
              return views().mode == ViewMode::terrain_3d &&
                     same_ground_position(views().camera.target, start_camera_.target) &&
                     nearly(views().camera.distance_m, start_camera_.distance_m);
          }, "V did not bring back the closest 3D view"));
    // Moved since, or the 2D view would have this place already.
    queue_drag(SDL_BUTTON_RIGHT, 60.0f, 20.0f, [this]() -> std::optional<std::string> {
        const bool moved = !same_ground_position(views().camera.target, start_camera_.target);
        start_camera_ = views().camera;
        return moved ? std::nullopt
                     : std::optional<std::string>("the 3D view did not move; the script is void");
    });
    click_control("view/2D", expect([this] {
                      return views().mode == ViewMode::map_2d &&
                             nearly(views().flat,
                                    lm::flat_from_orbit(start_camera_, f_->size.viewport));
                  }, "\"2D\" did not show the 3D view's place at its size"));
    press(SDLK_HOME, SDL_SCANCODE_HOME);
    phase_ = 1;
    return wait("the events");
}

// In 3D, with the target on land that rises.
Smoke::Verdict Smoke::check_target_level_at_switch() {
    const auto shows = [this](ViewMode mode) {
        return views().mode == mode && controls().run.status.playing;
    };
    switch (phase_) {
        case 0: {
            const lm::CellIndex cell = target_cell();
            if (controls().map.water->fill.sea.at(cell.i, cell.j) != 0) {
                return fail("the target is on the sea; the script is void");
            }
            start_camera_ = views().camera;
            kept_value_ = views().target_level_m;
            baseline_steps_ = shown_steps();
            start_run(controls());
            phase_ = 1;
            return wait("the run");
        }
        case 1: {
            if (!controls().run.status.playing || shown_steps() == baseline_steps_ ||
                ground_at_target() == kept_value_) {
                return wait("a picture with other ground under the target");
            }
            const auto keeps_level = [this, shows](ViewMode mode) {
                return expect([this, shows, mode] {
                    return shows(mode) && views().target_level_m == kept_value_;
                }, "the target's height followed the run at a switch that kept its place");
            };
            press(SDLK_V, SDL_SCANCODE_V, keeps_level(ViewMode::map_2d));
            press(SDLK_V, SDL_SCANCODE_V, keeps_level(ViewMode::terrain_3d));
            press(SDLK_V, SDL_SCANCODE_V, [this]() -> std::optional<std::string> {
                views().target_over_ground_m = 5.0;  // as a zoom and a drag may leave it
                return std::nullopt;
            });
            queue_drag(SDL_BUTTON_LEFT, -60.0f, 20.0f);
            press(SDLK_V, SDL_SCANCODE_V, expect([this, shows] {
                      return shows(ViewMode::terrain_3d) &&
                             !same_ground_position(views().camera.target, start_camera_.target) &&
                             views().target_level_m == ground_at_target();
                  }, "after a pan in 2D the target's height is not the ground's at its place"));
            phase_ = 2;
            return wait("the events");
        }
        case 2:
            controls().sim.pause();
            phase_ = 3;
            return wait("the run to stop");
        default:
            if (!settled()) {
                return wait("the run to stop");
            }
            return pass("stayed at " + num(kept_value_) + " m, then " +
                        num(views().target_level_m) + " m at the new place");
    }
}

Smoke::Verdict Smoke::check_north_up() {
    if (phase_ != 0) {
        return pass("by N and by the compass, from azimuth " + num(start_camera_.azimuth_deg));
    }
    const auto turn = [this] {
        queue_drag(SDL_BUTTON_LEFT, 80.0f, 20.0f, expect([this] {
                       start_camera_ = views().camera;
                       kept_value_ = views().target_level_m;
                       return start_camera_.azimuth_deg != 0.0;
                   }, "the drag did not turn the camera; the script is void"));
    };
    const auto only_turned = [this](const std::string& what) {
        return expect([this] {
            const lm::OrbitCamera& camera = views().camera;
            return camera.azimuth_deg == 0.0 && same_ground_position(camera.target, start_camera_.target) &&
                   camera.distance_m == start_camera_.distance_m &&
                   camera.elevation_deg == start_camera_.elevation_deg &&
                   views().target_level_m == kept_value_;
        }, what + " did not turn north up, or moved the camera");
    };
    turn();
    press(SDLK_N, SDL_SCANCODE_N, only_turned("N"));
    turn();
    click_control("view/north", only_turned("the compass"));
    phase_ = 1;
    return wait("the events");
}

// From 2D to 3D.
Smoke::Verdict Smoke::check_whole_map() {
    if (phase_ != 0) {
        return pass("by Home and by the button, in 2D and in 3D");
    }
    for (const bool flat : {true, false}) {
        const std::string where = flat ? " in 2D" : " in 3D";
        const ViewMode mode = flat ? ViewMode::map_2d : ViewMode::terrain_3d;
        const auto pan = [this, flat, mode] {
            queue_drag(flat ? SDL_BUTTON_LEFT : SDL_BUTTON_RIGHT, -60.0f, 20.0f,
                       expect([this, mode] { return views().mode == mode && !whole_map_shown(mode); },
                              "the drag did not move the view; the script is void"));
        };
        const auto fitted = [this, &where, mode](const char* what) {
            return expect([this, mode] { return whole_map_shown(mode); },
                          what + (" did not show the whole map" + where));
        };
        pan();
        click_control("view/whole map", fitted("the button"));
        pan();
        press(SDLK_HOME, SDL_SCANCODE_HOME, fitted("Home"));
        if (flat) {
            press(SDLK_V, SDL_SCANCODE_V, expect([this] {
                      return views().mode == ViewMode::terrain_3d;
                  }, "V did not switch to 3D"));
        }
    }
    phase_ = 1;
    return wait("the events");
}

// From 3D to 2D. The rivers are those of the last frame, so what is chosen shows in the text
// one frame later.
Smoke::Verdict Smoke::check_corner_button() {
    ControlsState& state = controls();
    ViewState& view = views();
    const auto click_and_wait = [this](const char* control, Seen after) {
        click_control(control);
        queue_frame(std::move(after));
    };
    const auto says = [this, &state](std::string text) {
        return expect([this, &state, text] { return drawn("notice") && state.corner_text == text; },
                      "the corner does not say \"" + text + "\"");
    };
    switch (phase_) {
        case 0:
            previous_rivers_ = f_->map.show_rivers();
            f_->map.set_show_rivers(true);
            view.look = lm::Look::scenic;
            view.exaggeration = 2.0;
            queue_frame();
            queue_frame(says("heights 2x, rivers wider"));
            click_and_wait("notice/look", expect([this, &state] {
                               return state.open_panel == Panel::look && drawn("look");
                           }, "the corner button did not open the 3D look"));
            // The middle of 1 to 20 on a logarithmic scale is 4.47.
            click_and_wait("look/heights", expect([&state, &view] {
                               return view.exaggeration == 4.5 &&
                                      state.corner_text == "heights 4.5x, rivers wider";
                           }, "the slider's middle is not 4.5x, or the corner does not say so"));
            click_and_wait("look/true scale", expect([&state, &view] {
                               return view.exaggeration == 1.0 &&
                                      state.corner_text == "rivers wider";
                           }, "\"true scale\" did not change the heights and the corner's text"));
            click_and_wait("look/true width", expect([&state, &view] {
                               return view.look == lm::Look::accurate &&
                                      state.corner_text == "true to scale";
                           }, "\"true\" did not change the rivers and the corner's text"));
            click_and_wait("look/wider", expect([&state, &view] {
                               return view.look == lm::Look::scenic &&
                                      state.corner_text == "rivers wider";
                           }, "\"wider from afar\" did not change the rivers and the corner's text"));
            click_control("look/detail", expect([&view] { return !view.detail; },
                                                "the detail switch did not turn it off"));
            click_control("look/detail", expect([&view] { return view.detail; },
                                                "the detail switch did not turn it on"));
            phase_ = 1;
            return wait("the clicks");
        case 1:
            f_->map.set_show_rivers(false);
            queue_frame();
            queue_frame(says("true to scale"));
            phase_ = 2;
            return wait("frames without rivers");
        case 2:
            close_message(state);  // Esc would close that first
            f_->map.set_show_rivers(previous_rivers_);
            view.exaggeration = 2.0;
            press(SDLK_H, SDL_SCANCODE_H, expect([this, &state] {
                      return drawn("notice") && !drawn("notice/look") && !drawn("look") &&
                             state.corner_text.starts_with("heights 2x");
                  }, "hidden, the corner's text does not stand there alone"));
            press(SDLK_H, SDL_SCANCODE_H);
            click_control("notice/look", expect([&state] {
                              return state.open_panel == Panel::none;
                          }, "the corner button did not close the 3D look"));
            click_and_wait("notice/look", expect([this] { return drawn("look"); },
                                                 "the corner button did not open it again"));
            click_and_wait("look/close", expect([this, &state] {
                               return state.open_panel == Panel::none && !drawn("look");
                           }, "the x did not close the 3D look"));
            click_control("notice/look");
            press(SDLK_ESCAPE, SDL_SCANCODE_ESCAPE, expect([&state] {
                      return state.open_panel == Panel::none;
                  }, "Esc did not close the 3D look"));
            click_control("notice/look");
            click_and_wait("top/processes", expect([this, &state] {
                               return state.open_panel == Panel::processes && !drawn("look");
                           }, "Processes did not take the 3D look's place"));
            click_and_wait("notice/look", expect([this, &state] {
                               return state.open_panel == Panel::look && !drawn("processes");
                           }, "the 3D look did not take the place of Processes"));
            click_control("view/2D", expect([this, &state] {
                              return state.open_panel == Panel::none && !drawn("look") &&
                                     !drawn("notice");
                          }, "the 3D look or the corner button stayed in 2D"));
            phase_ = 3;
            return wait("the events");
        default:
            return pass("its text followed the heights and the rivers");
    }
}

// Over the whole map, so that the pictures hold more than one value of each scale. Without
// rivers, whose colour changes with the ground's.
Smoke::Verdict Smoke::check_ground_colours_3d() {
    lm::MapRenderer& map = f_->map;
    ControlsState& state = controls();
    if (phase_ == 0) {
        previous_ground_ = map.ground_colour();
        previous_rivers_ = map.show_rivers();
        map.set_show_rivers(false);
        screenshots_.clear();
        phase_ = 1;
        return wait("a frame without rivers");
    }
    if (views().mode != ViewMode::terrain_3d) {
        return fail("the view is not 3D");
    }
    if (phase_ == 1) {
        const lm::SimStatus& run = state.run.status;
        if (run.playing || !run.idle || !views().drawn.detail.settled()) {
            return wait("the run to stand still and the tiles to settle");
        }
        choose_colour(lm::ground_colours[screenshots_.size()], expect([this] {
                          return f_->map.ground_colour() ==
                                 lm::ground_colours[screenshots_.size()];
                      }, "the entry did not colour the ground"));
        phase_ = 2;
        return wait("the clicks");
    }
    if (phase_ == 2) {
        state.screenshot_requested = true;  // as F12 does
        phase_ = 3;
        return wait("the screenshot");
    }
    const std::string said = "screenshot ";
    if (!state.status.starts_with(said)) {
        return fail("the screenshot left the status \"" + state.status + "\"");
    }
    std::ifstream in(state.status.substr(said.size()), std::ios::binary);
    std::string picture{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    if (picture.empty()) {
        return fail("cannot read " + state.status);
    }
    const auto same = std::ranges::find(screenshots_, picture);
    if (same != screenshots_.end()) {
        return fail("ground colours " + std::to_string(same - screenshots_.begin()) + " and " +
                    std::to_string(screenshots_.size()) + " give the same picture");
    }
    screenshots_.push_back(std::move(picture));
    if (screenshots_.size() < lm::ground_colours.size()) {
        phase_ = 1;
        return wait("the next colour");
    }
    map.set_ground_colour(previous_ground_);
    map.set_show_rivers(previous_rivers_);
    screenshots_.clear();
    return pass(std::to_string(lm::ground_colours.size()) + " colours, all different pictures");
}
