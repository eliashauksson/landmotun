#include "smoke.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <deque>
#include <optional>
#include <string>
#include <utility>

#include "core/terrain_lod.hpp"
#include "run_controls.hpp"
#include "session/cell_card.hpp"

// The smoke run's checks of the pinned card, of the 3D wheel, which zooms to the spot under the
// mouse, and of the technical numbers.

namespace {

constexpr int notches = 10;
constexpr float short_drag_px = 5.0f;  // just a drag (drag_starts_px)

ImVec2 middle_of(const Box& box) {
    return {0.5f * (box.min.x + box.max.x), 0.5f * (box.min.y + box.max.y)};
}

}  // namespace

ImVec2 Smoke::land_point() const {
    const ImVec2 size = window_size();
    return {std::floor(0.6f * size.x), std::floor(0.6f * size.y)};
}

std::optional<lm::vec3> Smoke::spot_under_pointer() const {
    const auto at = mouse_pixel(f_->size);
    return at ? spot_at(views(), controls().map, f_->map, f_->size.viewport, at->x, at->y)
              : std::nullopt;
}

Smoke::Seen Smoke::pinned_at_pointer(const char* where) {
    return [this, where]() -> std::optional<std::string> {
        const std::string said = std::string("the click in ") + where;
        const std::optional<Pin>& pin = controls().pin;
        if (!pin) {
            return said + " pinned nothing";
        }
        if (!drawn("pin") || !drawn("card")) {
            return said + " drew no pin or no card";
        }
        const ImVec2 at = middle_of(controls().places.now.at("pin"));
        const ImVec2 mouse = ImGui::GetIO().MousePos;
        if (std::hypot(at.x - mouse.x, at.y - mouse.y) > 1.0f) {
            return said + " drew the pin at (" + num(at.x) + ", " + num(at.y) + "), not at (" +
                   num(mouse.x) + ", " + num(mouse.y) + ")";
        }
        if (lm::cell_at(f_->map.extent(), pin->spot) != std::optional(pin->cell)) {
            return "the pin's spot is not in its cell";
        }
        kept_pin_ = pin;
        return std::nullopt;
    };
}

bool Smoke::card_is_true() const {
    const Pin& pin = *controls().pin;
    return controls().card_shown == lm::cell_card(controls().map, pin.cell, pin.spot);
}

Smoke::Seen Smoke::pin_kept(std::string otherwise) {
    return expect([this] {
        const std::optional<Pin>& pin = controls().pin;
        return pin && kept_pin_ && pin->spot.x == kept_pin_->spot.x &&
               pin->spot.y == kept_pin_->spot.y && pin->cell == kept_pin_->cell;
    }, std::move(otherwise));
}

void Smoke::queue_not_pinning(ImVec2 pinned) {
    queue(move_to({pinned.x, pinned.y + 100.0f}));  // the card is beside the pin, not below it
    queue(button_step(SDL_BUTTON_LEFT, true));
    queue(move_by(-short_drag_px, 0.0f));
    queue(button_step(SDL_BUTTON_LEFT, false, pin_kept("a drag moved the pin")));
    // A quick one, whose movement comes in the frame of its release.
    const SDL_Event moved = move_by(-short_drag_px, 0.0f).event;
    queue(button_step(SDL_BUTTON_LEFT, true, [this, moved]() -> std::optional<std::string> {
        start_flat_ = views().flat;
        start_camera_ = views().camera;
        SDL_Event event = moved;
        return SDL_PushEvent(&event) ? std::nullopt
                                     : std::optional<std::string>("SDL_PushEvent failed");
    }));
    queue(button_step(SDL_BUTTON_LEFT, false, [this]() -> std::optional<std::string> {
        const bool stood = views().mode == ViewMode::map_2d
                               ? same(views().flat, start_flat_)
                               : views().camera.azimuth_deg == start_camera_.azimuth_deg;
        return stood ? "a quick drag did not move the view"
                     : pin_kept("a quick drag moved the pin")();
    }));
    click_control("view/north", pin_kept("a click on a button moved the pin"));
}

Smoke::Verdict Smoke::check_pin_2d() {
    if (phase_ == 0) {
        press(SDLK_HOME, SDL_SCANCODE_HOME);
        // Right over the bar, where the card has no room below its pin.
        const Box& bar = controls().places.now.at("bar");
        click({std::floor(0.5f * (bar.min.x + bar.max.x)), std::floor(bar.min.y) - 4.0f}, false);
        for (int k = 0; k < 2; ++k) {  // it goes by its height in the last frame
            queue_frame();
        }
        queue_frame([this]() -> std::optional<std::string> {
            if (!drawn("card")) {
                return "the click over the bar drew no card";
            }
            return crowded(std::array{"bar", "card"});
        });
        click(map_point(), false, [this]() -> std::optional<std::string> {
            const std::optional<Pin>& pin = controls().pin;
            const lm::vec2 at = mouse_pixel(f_->size).value();
            const lm::WorldPoint expected =
                lm::pixel_to_world(views().flat, f_->size.viewport, at.x, at.y);
            if (!pin || lm::cell_at(f_->map.extent(), expected) != std::optional(pin->cell)) {
                return "the click did not pin the cell under the mouse";
            }
            return pinned_at_pointer("2D")();
        });
        queue_not_pinning(map_point());
        press(SDLK_H, SDL_SCANCODE_H, expect([this] {
                  return controls().pin && !drawn("pin") && !drawn("card");
              }, "hidden, the pin or the card is still drawn"));
        click(map_point(), false, pin_kept("a click while hidden moved the pin"));
        press(SDLK_H, SDL_SCANCODE_H, expect([this] { return drawn("pin") && drawn("card"); },
                                             "the pin and the card did not come back"));
        phase_ = 1;
        return wait("the events");
    }
    return pass("cell (" + std::to_string(kept_pin_->cell.i) + ", " +
                std::to_string(kept_pin_->cell.j) + ")");
}

// With the pin of the check before. The user's own text is put back.
Smoke::Verdict Smoke::check_card_copy() {
    if (phase_ == 0) {
        const char* before = ImGui::GetClipboardText();
        kept_text_ = before != nullptr ? before : "";
        ImGui::SetClipboardText("nothing copied");
        click_control("card/copy");
        phase_ = 1;
        return wait("the click");
    }
    const char* now = ImGui::GetClipboardText();
    const std::string copied = now != nullptr ? now : "";
    ImGui::SetClipboardText(kept_text_.c_str());
    const std::string expected = lm::exact_values(controls().map, controls().pin->cell);
    return copied == expected
               ? pass(std::to_string(std::ranges::count(copied, '\n')) + " values")
               : fail("the clipboard holds \"" + copied + "\"");
}

Smoke::Verdict Smoke::check_card_closes() {
    ControlsState& state = controls();
    if (phase_ == 0) {
        end_expected_error();  // no message, which Esc would close first
        state.open_panel = Panel::processes;
        queue_frame(expect([this] { return drawn("card") && drawn("processes"); },
                           "the card is not drawn beside Processes; the script is void"));
        press(SDLK_ESCAPE, SDL_SCANCODE_ESCAPE, expect([&state] {
                  return !state.pin && state.open_panel == Panel::processes;
              }, "the first Esc did not close the card alone"));
        press(SDLK_ESCAPE, SDL_SCANCODE_ESCAPE, expect([&state] {
                  return state.open_panel == Panel::none;
              }, "the second Esc did not close the panel"));
        click(map_point(), false);
        click_control("card/close", expect([&state] { return !state.pin; },
                                           "the x did not close the card"));
        phase_ = 1;
        return wait("the events");
    }
    return pass("by Esc and by its x");
}

// One metre of uplift a step, so that the height changes as soon as a step or two are shown.
Smoke::Verdict Smoke::check_card_during_run() {
    ControlsState& state = controls();
    switch (phase_) {
        case 0:
            click(map_point(), false, [this]() -> std::optional<std::string> {
                if (!controls().pin) {
                    return "the click pinned nothing";
                }
                kept_pin_ = controls().pin;
                kept_card_ = controls().card_shown;
                return card_is_true() ? std::nullopt
                                      : std::optional<std::string>(
                                            "the card does not say what its cell holds");
            });
            phase_ = 1;
            return wait("the click");
        case 1:
            if (state.map.water->fill.base_level.at(kept_pin_->cell.i, kept_pin_->cell.j) != 0) {
                return fail("the pin is on sea or an outlet; the script is void");
            }
            count_from_now();
            start_run(state);
            phase_ = 2;
            return wait("the run");
        case 2:
            if (state.card_shown == kept_card_) {
                return wait("the card's text to change");
            }
            if (const auto moved = pin_kept("the run moved the pin")()) {
                return fail(*moved);
            }
            if (!card_is_true()) {
                return fail("the card does not say what its cell holds during the run");
            }
            state.sim.pause();
            phase_ = 3;
            return wait("the run to stop");
        default:
            if (!settled()) {
                return wait("the run to stop");
            }
            state.pin.reset();
            return pass(kept_card_.title + " became " + state.card_shown.title);
    }
}

Smoke::Verdict Smoke::check_numbers_key() {
    if (phase_ == 0) {
        press(SDLK_F3, SDL_SCANCODE_F3);
        for (int k = 0; k < 3; ++k) {  // until the old panel stands below them
            queue_frame();
        }
        queue_frame(expect([this] {
            const auto& places = controls().places.now;
            return drawn("numbers") &&
                   places.at("panel").min.y > places.at("numbers").max.y &&
                   places.at("numbers").min.y > places.at("legend").max.y;
        }, "F3 did not show the numbers between the legend and the old panel"));
        press(SDLK_F3, SDL_SCANCODE_F3,
              expect([this] { return !drawn("numbers"); }, "a second F3 left the numbers"));
        phase_ = 1;
        return wait("the keys");
    }
    const std::deque<std::string>& messages = controls().messages;
    if (phase_ == 1) {
        kept_messages_ = messages;
        if (kept_messages_.size() != 3) {
            return fail(std::to_string(kept_messages_.size()) + " messages are kept, not 3");
        }
        run_action(controls(), "Smoke", [] { return std::string("a fourth outcome"); });
        phase_ = 2;
        return wait("the outcome");
    }
    kept_messages_.pop_front();
    kept_messages_.push_back("a fourth outcome");
    if (messages != kept_messages_) {
        return fail("the messages kept are not the last 3 outcomes");
    }
    return pass("the newest before the script's own: " +
                messages[1].substr(0, messages[1].find('\n')));
}

// ---- 3D --------------------------------------------------------------------

Smoke::Verdict Smoke::check_pin_3d() {
    if (phase_ == 0) {
        press(SDLK_HOME, SDL_SCANCODE_HOME);
        click(land_point(), false, pinned_at_pointer("3D"));
        // The strip over the map, where the fitted camera sees no ground.
        const ImVec2 size = window_size();
        click({0.5f * size.x, 0.1f * size.y}, false, [this]() -> std::optional<std::string> {
            if (spot_under_pointer()) {
                return "there is ground beside the map; the script is void";
            }
            return pin_kept("a click beside the ground moved the pin")();
        });
        queue_not_pinning(land_point());
        press(SDLK_H, SDL_SCANCODE_H);
        click({land_point().x + 60.0f, land_point().y}, false,
              pin_kept("a click while hidden moved the pin"));
        press(SDLK_H, SDL_SCANCODE_H);
        phase_ = 1;
        return wait("the events");
    }
    return pass("cell (" + std::to_string(kept_pin_->cell.i) + ", " +
                std::to_string(kept_pin_->cell.j) + ")");
}

// A low view over the whole map. A pin whose pixel shows ground that is much nearer lies behind
// it; one whose pixel shows its own cell does not.
Smoke::Verdict Smoke::check_pin_behind_hill() {
    if (phase_ == 0) {
        views().camera.elevation_deg = 8.0;
        phase_ = 1;
        queue_frame();
        queue_frame();
        return wait("the low view");
    }
    const lm::MapExtent& extent = f_->map.extent();
    const lm::ViewportPx viewport = f_->size.viewport;
    const bool find_hidden = phase_ < 3;
    if (phase_ == 1 || phase_ == 3) {
        const lm::vec3 eye = lm::eye_position(views().camera);
        for (int cell = 0; cell < extent.nx * extent.ny; cell += 37) {
            const lm::CellIndex at{cell % extent.nx, cell / extent.nx};
            const lm::vec3 centre = lm::anchor_position(extent, at);
            const lm::WorldPoint place{centre.x, centre.y};
            if (!lm::cell_at(lm::shown_extent(extent), place)) {
                continue;
            }
            const lm::vec3 point{
                place.x, place.y,
                drawn_height(views(), controls().map, f_->map, viewport, place)};
            const auto pixel = lm::pixel_of(views().camera, viewport, point);
            if (!pixel || pixel->x < 0.0 || pixel->y < 0.0 || pixel->x > viewport.width ||
                pixel->y > viewport.height) {
                continue;
            }
            const auto shown = spot_at(views(), controls().map, f_->map, viewport, pixel->x,
                                       pixel->y);
            const double nearer =
                shown ? lm::length(point - eye) - lm::length(*shown - eye) : 0.0;
            if (shown && (find_hidden ? nearer > 5.0 * extent.dx
                                      : std::abs(nearer) < 0.1 * extent.dx)) {
                controls().pin = Pin{.spot = place, .cell = at};
                ++phase_;
                queue_frame();
                return wait("the pin to be drawn");
            }
        }
        return fail(find_hidden ? "no cell is behind a hill; the script is void"
                                : "no cell is in sight; the script is void");
    }
    if (!drawn("pin") || drawn("pin/dot") == find_hidden) {
        return fail(find_hidden ? "a pin behind a hill has its red dot"
                                : "a pin in sight has no red dot");
    }
    if (phase_ == 2) {
        phase_ = 3;
        return wait("a pin in sight");
    }
    controls().pin.reset();
    fit_camera(views(), controls().map, f_->map, viewport);
    return pass("the ring alone there, with its dot in sight");
}

// Each keeps the spot now under the mouse at the mouse's pixel. False if there is none.
bool Smoke::queue_notches(int count) {
    const std::optional<lm::vec3> spot = spot_under_pointer();
    if (!spot) {
        return false;
    }
    spot_ = *spot;
    for (int k = 0; k < count; ++k) {
        queue(wheel_step(1.0f, [this]() -> std::optional<std::string> {
            const lm::vec2 mouse = mouse_pixel(f_->size).value();
            const auto at = lm::pixel_of(views().camera, f_->size.viewport, spot_);
            if (!at || lm::length(*at - mouse) > 0.01) {
                return "the spot under the mouse moved " +
                       (at ? num(lm::length(*at - mouse)) + " pixels" : "behind the eye");
            }
            return std::nullopt;
        }));
    }
    return true;
}

Smoke::Verdict Smoke::check_wheel_3d() {
    if (phase_ == 0) {
        queue(move_to(land_point()));
        phase_ = 1;
        return wait("the pointer");
    }
    if (phase_ == 1) {
        start_camera_ = views().camera;
        if (!queue_notches(notches)) {
            return fail("no ground is under the mouse; the script is void");
        }
        phase_ = 2;
        return wait("the wheel");
    }
    const double before = lm::length(spot_ - lm::eye_position(start_camera_));
    const double now = lm::length(spot_ - lm::eye_position(views().camera));
    if (std::abs(before / now / std::pow(wheel_zoom_ratio, notches) - 1.0) > 1e-6) {
        return fail("ten notches brought the eye from " + num(before) + " to " + num(now) +
                    " m from the spot");
    }
    return pass("the spot from " + num(before / 1000.0) + " to " + num(now / 1000.0) +
                " km away, at its pixel");
}

std::optional<lm::vec3> Smoke::hang_target() {
    const lm::ViewportPx viewport = f_->size.viewport;
    const std::optional<lm::vec3> middle =
        spot_at(views(), controls().map, f_->map, viewport, 0.5 * viewport.width,
                0.5 * viewport.height);
    if (!middle || !views().zoomed) {
        return std::nullopt;
    }
    lm::OrbitCamera& camera = views().camera;
    lm::set_target_depth(camera, 0.9 * lm::length(*middle - lm::eye_position(camera)));
    views().target_level_m = camera.target.z / views().exaggeration;
    return middle;
}

// After the wheel's check: the target hangs beside the ground until the first drag. The wheel
// then zooms to what is under the mouse now, also when only the mouse has moved or the window
// has another width.
Smoke::Verdict Smoke::check_drag_after_wheel() {
    if (phase_ == 0) {
        const lm::ViewportPx viewport = f_->size.viewport;
        spot_pixel_ = *lm::pixel_of(views().camera, viewport, spot_);
        // The drag first brings the target to the ground in the middle, and then pans it.
        const std::optional<lm::vec3> middle = hang_target();
        if (!middle) {
            return fail("no zoom came before, or no ground is in the middle; the script is void");
        }
        start_camera_ = views().camera;
        lm::set_target_depth(start_camera_,
                             lm::length(*middle - lm::eye_position(views().camera)));
        over_ground_m_ = middle->z / views().exaggeration -
                         level_at(controls().map, finest_level(), {middle->x, middle->y});
        lm::pan_orbit(start_camera_, lm::shown_extent(f_->map.extent()), viewport,
                      -short_drag_px * f_->size.pixels_per_unit_x, 0.0);
        queue(button_step(SDL_BUTTON_RIGHT, true));
        queue(move_by(-3.0f, 0.0f, expect([this] {
            const auto at = lm::pixel_of(views().camera, f_->size.viewport, spot_);
            return at && lm::length(*at - spot_pixel_) < 0.01;
        }, "the view moved before the mouse had moved 4 pixels")));
        queue(move_by(3.0f - short_drag_px, 0.0f, [this]() -> std::optional<std::string> {
            const auto at = lm::pixel_of(views().camera, f_->size.viewport, spot_);
            const double wanted = -short_drag_px * f_->size.pixels_per_unit_x;
            if (!at || std::abs(at->x - spot_pixel_.x - wanted) > 1.0 ||
                std::abs(at->y - spot_pixel_.y) > 1.0) {
                return "a drag of 5 pixels moved the spot by " +
                       (at ? num(at->x - spot_pixel_.x) + ", " + num(at->y - spot_pixel_.y)
                           : "too much");
            }
            const lm::vec3& target = views().camera.target;
            const double level = ground_at_target() + over_ground_m_;
            if (std::hypot(target.x - start_camera_.target.x,
                           target.y - start_camera_.target.y) > 0.01 ||
                std::abs(views().target_level_m - level) > 0.01) {
                return "the drag did not start from the ground in the middle: the target is at " +
                       num(target.x) + ", " + num(target.y) + ", " +
                       num(views().target_level_m) + ", not at " + num(start_camera_.target.x) +
                       ", " + num(start_camera_.target.y) + ", " + num(level);
            }
            return std::nullopt;
        }));
        queue(button_step(SDL_BUTTON_RIGHT, false));
        phase_ = 1;
        return wait("the drag");
    }
    if (phase_ == 1 || phase_ == 3) {
        if (!queue_notches(1)) {
            return fail("no ground is under the mouse; the script is void");
        }
        ++phase_;
        return wait("the wheel");
    }
    if (phase_ == 2) {
        queue(move_by(-60.0f, 30.0f));
        phase_ = 3;
        return wait("the pointer");
    }
    if (phase_ == 4 || phase_ == 6) {
        kept_width_ = window_size().x;
        const float by = phase_ == 4 ? -200.0f : 200.0f;
        if (!SDL_SetWindowSize(f_->window, static_cast<int>(kept_width_ + by),
                               static_cast<int>(window_size().y))) {
            return fail(std::string("SDL_SetWindowSize failed: ") + SDL_GetError());
        }
        ++phase_;
        return wait("the window's size");
    }
    if (window_size().x == kept_width_) {
        return wait("the window's size");
    }
    if (phase_ == 5) {
        if (!queue_notches(1)) {
            return fail("no ground is under the mouse; the script is void");
        }
        phase_ = 6;
        return wait("the wheel");
    }
    return pass("the target was " + num(over_ground_m_) + " m over the ground");
}

// After the check above. A turn goes round the ground in the middle of the screen, also when the
// wheel has left the target beside it. The wheel then zooms to what is under the mouse now,
// though only the camera has moved.
Smoke::Verdict Smoke::check_turn_after_wheel() {
    if (phase_ == 0 || phase_ == 2 || phase_ == 4) {
        if (!queue_notches(1)) {
            return fail("no ground is under the mouse; the script is void");
        }
        ++phase_;
        return wait("the wheel");
    }
    if (phase_ == 1) {
        const std::optional<lm::vec3> middle = hang_target();
        if (!middle) {
            return fail("no zoom came before, or no ground is in the middle; the script is void");
        }
        queue(button_step(SDL_BUTTON_LEFT, true));
        queue(move_by(80.0f, -20.0f, [this, middle]() -> std::optional<std::string> {
            const lm::ViewportPx viewport = f_->size.viewport;
            const auto at = lm::pixel_of(views().camera, viewport, *middle);
            const lm::vec2 centre{0.5 * viewport.width, 0.5 * viewport.height};
            if (!at || lm::length(*at - centre) > 1.0) {
                return "the turn moved the ground in the middle by " +
                       (at ? num(lm::length(*at - centre)) + " pixels" : "too much");
            }
            return std::nullopt;
        }));
        queue(button_step(SDL_BUTTON_LEFT, false));
        phase_ = 2;
        return wait("the drag");
    }
    if (phase_ == 3) {
        const double azimuth = views().camera.azimuth_deg;
        press(SDLK_N, SDL_SCANCODE_N, expect([this, azimuth] {
                  return std::abs(views().camera.azimuth_deg - azimuth) > 1.0;
              }, "N did not turn the view; the script is void"));
        phase_ = 4;
        return wait("the key");
    }
    return pass("round the ground in the middle");
}

// While the target hangs, V shows the ground in the middle of the screen in 2D, and other heights
// leave it in the middle.
Smoke::Verdict Smoke::check_middle_after_wheel() {
    if (phase_ == 0 || phase_ == 2) {
        if (!queue_notches(1)) {
            return fail("no ground is under the mouse; the script is void");
        }
        ++phase_;
        return wait("the wheel");
    }
    if (phase_ == 4) {
        controls().open_panel = Panel::none;
        views().exaggeration = 2.0;
        return pass("the ground in the middle stayed there");
    }
    const std::optional<lm::vec3> middle = hang_target();
    if (!middle || views().exaggeration == 1.0) {
        return fail("no zoom came before, no ground is in the middle or the heights are true; "
                    "the script is void");
    }
    if (phase_ == 1) {
        press(SDLK_V, SDL_SCANCODE_V, expect([this, middle] {
                  return std::hypot(views().flat.centre_x - middle->x,
                                    views().flat.centre_y - middle->y) < 0.01;
              }, "V did not show the ground that was in the middle"));
        press(SDLK_V, SDL_SCANCODE_V);
        phase_ = 2;
        return wait("the keys");
    }
    controls().open_panel = Panel::look;
    click_control("look/true scale", [this, middle]() -> std::optional<std::string> {
        const lm::ViewportPx viewport = f_->size.viewport;
        const lm::vec3 now{middle->x, middle->y,
                           drawn_height(views(), controls().map, f_->map, viewport,
                                        {middle->x, middle->y})};
        const auto at = lm::pixel_of(views().camera, viewport, now);
        const lm::vec2 centre{0.5 * viewport.width, 0.5 * viewport.height};
        if (views().exaggeration != 1.0 || !at || lm::length(*at - centre) > 1.0) {
            return "true scale moved the ground in the middle by " +
                   (at ? num(lm::length(*at - centre)) + " pixels" : "too much");
        }
        return std::nullopt;
    });
    phase_ = 4;
    return wait("the click");
}

// In the zoomed view of the checks above, which has ground there: a pin right over the notice in
// the corner, where the card has no room below it.
Smoke::Verdict Smoke::check_card_over_notice() {
    if (phase_ == 0) {
        const Box& notice = controls().places.now.at("notice");
        click({middle_of(notice).x, notice.min.y - 2.0f}, false);
        for (int k = 0; k < 2; ++k) {  // it goes by its height in the last frame
            queue_frame();
        }
        queue_frame([this]() -> std::optional<std::string> {
            if (!drawn("card") || !drawn("notice")) {
                return "the click over the notice drew no card";
            }
            return crowded(std::array{"notice", "card"});
        });
        phase_ = 1;
        return wait("the click");
    }
    controls().pin.reset();
    return pass("above it");
}

// 3D leaves out the map's edge (THE CUT): a pin there keeps its card, but nothing is drawn beside
// the land.
Smoke::Verdict Smoke::check_pin_in_cut() {
    if (phase_ == 0) {
        fit_camera(views(), controls().map, f_->map, f_->size.viewport);
        constexpr lm::CellIndex corner{1, 1};
        controls().pin = Pin{.spot = lm::cell_place(f_->map.extent(), {1.0, 1.0}), .cell = corner};
        queue_frame();
        queue_frame(expect([this] { return drawn("card") && !drawn("pin"); },
                           "the card is gone, or its pin is drawn beside the land"));
        phase_ = 1;
        return wait("the card");
    }
    controls().pin.reset();
    return pass("its card alone");
}
