#include "smoke.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <deque>
#include <optional>
#include <string>
#include <utility>

#include "run_controls.hpp"
#include "session/cell_card.hpp"

// The smoke run's checks of the pinned card and of the technical numbers.

namespace {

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
        queue_frames(2);  // it goes by its height in the last frame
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
        return go_on(1, "the events");
    }
    return pass(cell_text(kept_pin_->cell));
}

// With the pin of the check before. The user's own text is put back.
Smoke::Verdict Smoke::check_card_copy() {
    if (phase_ == 0) {
        const char* before = ImGui::GetClipboardText();
        kept_text_ = before != nullptr ? before : "";
        ImGui::SetClipboardText("nothing copied");
        click_control("card/copy");
        return go_on(1, "the click");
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
        return go_on(1, "the events");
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
            return go_on(1, "the click");
        case 1:
            if (state.map.water->fill.base_level.at(kept_pin_->cell.i, kept_pin_->cell.j) != 0) {
                return fail("the pin is on sea or an outlet; the script is void");
            }
            count_from_now();
            start_run(state);
            return go_on(2, "the run");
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
            return go_on(3, "the run to stop");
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
        queue_frames(3);  // until they stand still
        queue_frame(expect([this] {
            const auto& places = controls().places.now;
            return drawn("numbers") &&
                   places.at("bar").min.y > places.at("numbers").max.y &&
                   places.at("numbers").min.y > places.at("legend").max.y;
        }, "F3 did not show the numbers between the legend and the bar"));
        press(SDLK_F3, SDL_SCANCODE_F3,
              expect([this] { return !drawn("numbers"); }, "a second F3 left the numbers"));
        return go_on(1, "the keys");
    }
    const std::deque<std::string>& messages = controls().messages;
    if (phase_ == 1) {
        kept_messages_ = messages;
        if (kept_messages_.size() != 3) {
            return fail(std::to_string(kept_messages_.size()) + " messages are kept, not 3");
        }
        run_action(controls(), "Smoke", [] { return std::string("a fourth outcome"); });
        return go_on(2, "the outcome");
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
        return go_on(1, "the events");
    }
    return pass(cell_text(kept_pin_->cell));
}

// A low view over the whole map. A pin whose pixel shows ground that is much nearer lies behind
// it; one whose pixel shows its own cell does not.
Smoke::Verdict Smoke::check_pin_behind_hill() {
    if (phase_ == 0) {
        views().camera.elevation_deg = 8.0;
        queue_frames(2);
        return go_on(1, "the low view");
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
        return go_on(3, "a pin in sight");
    }
    controls().pin.reset();
    fit_camera(views(), controls().map, f_->map, viewport);
    return pass("the ring alone there, with its dot in sight");
}

// In the zoomed view that the wheel's checks leave, which has ground there: a pin right over the
// notice in the corner, where the card has no room below it.
Smoke::Verdict Smoke::check_card_over_notice() {
    if (phase_ == 0) {
        const Box& notice = controls().places.now.at("notice");
        click({middle_of(notice).x, notice.min.y - 2.0f}, false);
        queue_frames(2);  // it goes by its height in the last frame
        queue_frame([this]() -> std::optional<std::string> {
            if (!drawn("card") || !drawn("notice")) {
                return "the click over the notice drew no card";
            }
            return crowded(std::array{"notice", "card"});
        });
        return go_on(1, "the click");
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
        return go_on(1, "the card");
    }
    controls().pin.reset();
    return pass("its card alone");
}
