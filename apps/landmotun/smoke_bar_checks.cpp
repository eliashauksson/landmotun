#include "smoke.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <string>
#include <utility>

#include <imgui_internal.h>  // HoveredWindow

#include "core/timer.hpp"
#include "core/units.hpp"
#include "message_box.hpp"
#include "run_controls.hpp"

// The smoke run's checks of the bar, its keys, the message and where the groups stand.

namespace {

constexpr int settle_frames = 4;  // until every group stands by its neighbour's last size
constexpr double hold_s = 3.0;    // how long steps are counted
constexpr double step_size_hold_s = 4.0;
constexpr std::chrono::seconds past_good_news{5};

bool overlap(const Box& a, const Box& b) {
    return a.min.x < b.max.x && b.min.x < a.max.x && a.min.y < b.max.y && b.min.y < a.max.y;
}

}  // namespace

Smoke::Verdict Smoke::check_bar_play() {
    switch (phase_) {
        case 0:
            click_control("bar/play");
            phase_ = 1;
            return wait("the click on Play");
        case 1:
            if (!controls().run.status.playing || shown_steps() < 1) {
                return wait("a step shown while playing");
            }
            click_control("bar/play");
            phase_ = 2;
            return wait("the click on Pause");
        default:
            if (!settled()) {
                return wait("the run to stop");
            }
            return pass("played to step " + std::to_string(shown_steps()));
    }
}

// Space does nothing else, also while a button has the keyboard's focus: first Play itself,
// then "+", which Space would press as well.
Smoke::Verdict Smoke::check_space() {
    ControlsState& state = controls();
    // Dear ImGui shows the focus in the frame after an arrow key that leads nowhere.
    const auto press_arrow = [this] {
        queue(key_step(SDLK_DOWN, SDL_SCANCODE_DOWN, true, SDL_KMOD_NONE));
        queue(key_step(SDLK_DOWN, SDL_SCANCODE_DOWN, false, SDL_KMOD_NONE,
                       expect([] { return ImGui::GetIO().NavVisible; },
                              "the arrow key gave no button the focus; the script is void")));
    };
    switch (phase_) {
        case 0:
            click_control("bar/play");
            phase_ = 1;
            return wait("the click on Play");
        case 1:
            if (!state.run.status.playing) {
                return wait("the run to play");
            }
            press_arrow();
            press(SDLK_SPACE, SDL_SCANCODE_SPACE);
            still_frames_ = 0;
            phase_ = 2;
            return wait("the key events");
        case 2:
            if (++still_frames_ <= 3) {
                return wait("three frames");
            }
            if (state.run.status.playing) {
                return fail("Space did not pause the run, or it went on");
            }
            if (!settled()) {
                return wait("the run to stop");
            }
            state.run.pace_yr_per_s = 2000.0;
            click_control("bar/faster");
            press_arrow();
            press(SDLK_SPACE, SDL_SCANCODE_SPACE);
            phase_ = 3;
            return wait("the key events");
        case 3:
            if (!state.run.status.playing) {
                return wait("Space to play");
            }
            if (state.run.pace_yr_per_s != 5000.0) {
                return fail("Space pressed the focused + too: the pace is " +
                            num(state.run.pace_yr_per_s));
            }
            press(SDLK_SPACE, SDL_SCANCODE_SPACE);
            phase_ = 4;
            return wait("the key events");
        default:
            if (!settled()) {
                return wait("Space to pause");
            }
            state.run.pace_yr_per_s = 0.0;
            return pass("paused, played and paused");
    }
}

Smoke::Verdict Smoke::check_one_step() {
    if (phase_ == 0 || phase_ == 2) {
        baseline_steps_ = shown_steps();
        if (phase_ == 0) {
            typed_with_.clear();
            type('.', {});
        } else {
            click_control("bar/step");
        }
        ++phase_;
        return wait("the events");
    }
    if (!settled() || shown_steps() == baseline_steps_) {
        return wait("one more step");
    }
    if (shown_steps() != baseline_steps_ + 1) {
        return fail(std::string(phase_ == 1 ? "the full stop" : "the button") + " made " +
                    std::to_string(shown_steps() - baseline_steps_) + " steps");
    }
    if (++phase_ == 2) {
        return wait("the button");
    }
    return pass("one by the key, one by the button");
}

Smoke::Verdict Smoke::check_pace_places() {
    ControlsState& state = controls();
    if (phase_ == 0) {
        state.run.pace_yr_per_s = 5000.0;
        typed_with_.clear();
        const auto pace_is = [&state](double pace, const char* after) {
            return expect([&state, pace] { return state.run.pace_yr_per_s == pace; },
                          std::string(after) + " did not change the pace to " + num(pace));
        };
        type('+', pace_is(10000.0, "the typed +"));
        type('-', pace_is(5000.0, "the typed -"));
        click_control("bar/faster", pace_is(10000.0, "the button +"));
        click_control("bar/slower", pace_is(5000.0, "the button -"));
        phase_ = 1;
        return wait("the events");
    }
    state.run.pace_yr_per_s = 0.0;
    return pass(typed_with_);
}

// Steps of 1,000 yr at 2,000 yr a second: 6 in 3 s, and one that may be under way.
Smoke::Verdict Smoke::check_pace_holds() {
    ControlsState& state = controls();
    const auto count_from_now = [this] {
        counted_from_ = std::chrono::steady_clock::now();
        counted_steps_ = shown_steps();
    };
    switch (phase_) {
        case 0:
            if (state.settings.time.dt_yr != 1000.0) {
                return fail("the step is not 1,000 yr; the script is void");
            }
            state.run.pace_yr_per_s = 0.0;
            start_run(state);
            counted_steps_ = shown_steps();
            phase_ = 1;
            return wait("the run to play");
        case 1:
            if (!state.run.status.playing || shown_steps() < counted_steps_ + 3) {
                return wait("3 steps without a limit");
            }
            click_control("bar/pace");
            click_control("bar/pace/2000",
                          expect([&state] { return state.run.pace_yr_per_s == 2000.0; },
                                 "the list did not set the pace"));
            phase_ = 2;
            return wait("the clicks");
        case 2:
        case 5:
            count_from_now();
            ++phase_;
            return wait("3 s of the run");
        case 3:
        case 6: {
            if (lm::seconds_since(counted_from_) < hold_s) {
                return wait("3 s of the run");
            }
            const std::int64_t steps = shown_steps() - counted_steps_;
            if (steps < 3 || steps > 8) {
                return fail(std::to_string(steps) + " steps in 3 s " +
                            (phase_ == 3 ? "after the choice" : "after Pause and Play") +
                            ", not 3 to 8");
            }
            counts_ = (phase_ == 3 ? "" : counts_ + ", then ") + std::to_string(steps);
            state.sim.pause();
            ++phase_;
            return wait("the run to stop");
        }
        case 4:
            if (!settled()) {
                return wait("the run to stop");
            }
            // The worker would still hold the old limit, so Play proves nothing without this.
            state.sim.set_max_steps_per_second(0.0);
            click_control("bar/play");
            phase_ = 5;
            return wait("the click on Play");
        default:
            if (!settled()) {
                return wait("the run to stop");
            }
            state.run.pace_yr_per_s = 0.0;
            return pass(counts_ + " steps in 3 s at 2 a second");
    }
}

// At 2,000 yr a second steps of 2,000 yr come once a second. The panel holds a value that
// no run would take, which must neither block the change nor get into the run.
Smoke::Verdict Smoke::check_step_size_playing() {
    ControlsState& state = controls();
    const double time_s = state.map.world.time_s;
    switch (phase_) {
        case 0:
            state.run.pace_yr_per_s = 2000.0;
            start_run(state);
            counted_steps_ = shown_steps();
            phase_ = 1;
            return wait("the run to play");
        case 1:
            if (!state.run.status.playing || shown_steps() == counted_steps_) {
                return wait("a step of the run");
            }
            kept_value_ = std::exchange(state.settings.geology.hard_fraction, 5.0);
            click_control("bar/step size");
            click_control("bar/step size/2000",
                          expect([&state] { return state.settings.time.dt_yr == 2000.0; },
                                 "the list did not set the step size"));
            phase_ = 2;
            return wait("the clicks");
        case 2:
            counted_from_ = std::chrono::steady_clock::now();
            counted_steps_ = shown_steps();
            first_steps_.reset();
            phase_ = 3;
            return wait("4 s of the run");
        case 3: {
            const std::int64_t steps = shown_steps();
            // The first may have been under way at the old size.
            if (!first_steps_ && steps > counted_steps_) {
                first_steps_ = steps;
                first_time_s_ = time_s;
            }
            if (first_steps_) {
                const double years = (time_s - first_time_s_) / lm::seconds_per_year;
                const double expected = 2000.0 * static_cast<double>(steps - *first_steps_);
                if (std::abs(years - expected) > 1e-3) {
                    return fail(std::to_string(steps - *first_steps_) + " steps took " +
                                num(years) + " yr, not " + num(expected));
                }
            }
            if (lm::seconds_since(counted_from_) < step_size_hold_s) {
                return wait("4 s of the run");
            }
            const std::int64_t made = steps - counted_steps_;
            if (made < 3 || made > 5) {
                return fail(std::to_string(made) + " steps in 4 s, not 3 to 5");
            }
            counts_ = std::to_string(made);
            state.sim.pause();
            phase_ = 4;
            return wait("the run to stop");
        }
        default:
            if (!settled()) {
                return wait("the run to stop");
            }
            state.settings.geology.hard_fraction = kept_value_;
            state.settings.time.dt_yr = 1000.0;
            state.run.pace_yr_per_s = 0.0;
            return pass(counts_ + " steps of 2,000 yr in 4 s");
    }
}

Smoke::Verdict Smoke::check_step_size_refused() {
    ControlsState& state = controls();
    switch (phase_) {
        case 0:
            kept_value_ = state.settings.time.dt_yr;
            click_control("bar/step size");
            click_control("bar/step size/other");
            phase_ = 1;
            return wait("the clicks");
        case 1:
            if (!ImGui::GetIO().WantTextInput) {
                return wait("the field to take the keys");
            }
            queue(text_step("0", {}));
            press(SDLK_RETURN, SDL_SCANCODE_RETURN);
            phase_ = 2;
            return wait("the key events");
        case 2:
            if (state.settings.time.dt_yr != kept_value_) {
                return fail("the step size became " + num(state.settings.time.dt_yr));
            }
            if (!drawn("bar/step size/problem")) {
                return wait("the reason in the list");
            }
            counts_ = state.other_step.problem;
            // The field has the keyboard again: one Esc leaves it, one closes the list.
            press(SDLK_ESCAPE, SDL_SCANCODE_ESCAPE);
            press(SDLK_ESCAPE, SDL_SCANCODE_ESCAPE);
            phase_ = 3;
            return wait("the key events");
        default:
            if (state.list_was_open) {
                return fail("two Esc did not close the list");
            }
            return pass("\"" + counts_ + "\"");
    }
}

Smoke::Verdict Smoke::check_message() {
    ControlsState& state = controls();
    switch (phase_) {
        case 0:
            save_action(state);
            phase_ = 1;
            return wait("the message");
        case 1:
            if (!drawn("message")) {
                return fail("the good news was not shown");
            }
            state.status_since -= past_good_news;
            phase_ = 2;
            return wait("a frame 5 s later");
        case 2:
            if (drawn("message")) {
                return fail("the good news still shows after 5 s");
            }
            expects_error_ = true;
            kept_value_ = std::exchange(state.settings.erosion.k, 1e305);
            step_action(state);
            phase_ = 3;
            return wait("the refused step");
        case 3:
            if (!state.status_is_error) {
                return wait("the refused step");
            }
            state.settings.erosion.k = kept_value_;
            if (!state.status.starts_with("Step failed: ")) {
                return fail("the step was not refused by the engine: " + state.status);
            }
            state.status_since -= past_good_news;
            still_frames_ = 0;
            phase_ = 4;
            return wait("frames 5 s later");
        case 4: {
            if (++still_frames_ < settle_frames) {
                return wait("frames 5 s later");
            }
            if (!drawn("message")) {
                return fail("the problem went after 5 s");
            }
            const Box panel = state.places.now.at("panel");
            const Box message = state.places.now.at("message");
            if (!overlap(panel, message)) {
                return fail("the message does not lie on the panel; the script is void");
            }
            // The panel's title, right of its arrow.
            click({0.5f * (panel.min.x + panel.max.x),
                   panel.min.y + 0.5f * ImGui::GetFrameHeight()}, true);
            const ImVec2 both(0.5f * (std::max(panel.min.x, message.min.x) +
                                      std::min(panel.max.x, message.max.x)),
                              0.5f * (std::max(panel.min.y, message.min.y) +
                                      std::min(panel.max.y, message.max.y)));
            queue(move_to({std::floor(both.x), std::floor(both.y)}, true));
            phase_ = 5;
            return wait("the click in the panel");
        }
        case 5: {
            const ImGuiWindow* hovered = ImGui::GetCurrentContext()->HoveredWindow;
            const std::string name = hovered != nullptr ? hovered->Name : "nothing";
            if (name != "message") {
                return fail("over the message lies \"" + name + "\"");
            }
            click_control("message/close");
            phase_ = 6;
            return wait("the click on its x");
        }
        default:
            if (drawn("message") && ++still_frames_ < 2 * settle_frames) {
                return wait("the message to close");
            }
            if (drawn("message") || !state.status.empty() || state.status_is_error) {
                return fail("its x did not close the message");
            }
            end_expected_error();
            return pass("the news went, the problem stayed in front until closed");
    }
}

Smoke::Verdict Smoke::check_escape() {
    ControlsState& state = controls();
    if (phase_ == 0) {
        expects_error_ = true;
        report_error(state, "Smoke failed: this problem is part of the check");
        state.help.open = true;
        click_control("bar/pace");
        phase_ = 1;
        return wait("the click on the list");
    }
    if (phase_ == 1) {
        if (!state.list_was_open) {
            return wait("the list to open");
        }
        const auto left = [&state](bool list, bool message, bool help, const char* which) {
            return expect(
                [&state, list, message, help] {
                    return state.list_was_open == list && message_shown(state) == message &&
                           state.help.open == help;
                },
                std::string("the ") + which + " Esc closed too little or too much");
        };
        press(SDLK_ESCAPE, SDL_SCANCODE_ESCAPE, left(false, true, true, "first"));
        press(SDLK_ESCAPE, SDL_SCANCODE_ESCAPE, left(false, false, true, "second"));
        press(SDLK_ESCAPE, SDL_SCANCODE_ESCAPE, left(false, false, false, "third"));
        phase_ = 2;
        return wait("the key events");
    }
    end_expected_error();
    return pass("the list, the message, the help");
}

Smoke::Verdict Smoke::check_hide() {
    ControlsState& state = controls();
    if (phase_ == 0) {
        if (!drawn("notice") || !drawn("bar") || !drawn("panel")) {
            return wait("the bar, the panel and the notice");
        }
        const auto shown = [this](bool all) {
            return expect(
                [this, all] {
                    return drawn("bar") == all && drawn("panel") == all && drawn("notice");
                },
                all ? "the controls did not come back" : "H left controls, or hid the notice");
        };
        press(SDLK_H, SDL_SCANCODE_H, shown(false));
        press(SDLK_H, SDL_SCANCODE_H, shown(true));
        press(SDLK_H, SDL_SCANCODE_H, shown(false));
        phase_ = 1;
        return wait("the key events");
    }
    if (phase_ == 1) {
        expects_error_ = true;
        report_error(state, "Smoke failed: this problem is part of the check");
        phase_ = 2;
        return wait("a frame with a problem");
    }
    if (phase_ == 2) {
        if (!drawn("message")) {
            return fail("a problem is not shown while the controls are hidden");
        }
        end_expected_error();
        press(SDLK_F1, SDL_SCANCODE_F1, expect(
                                            [this, &state] {
                                                return drawn("bar") && drawn("panel") &&
                                                       state.help.open;
                                            },
                                            "F1 did not bring the controls back with the help"));
        press(SDLK_F1, SDL_SCANCODE_F1,
              expect([&state] { return !state.help.open; }, "a second F1 left the help"));
        phase_ = 3;
        return wait("the key events");
    }
    return pass("the notice and a problem stay; F1 brings all back");
}

Smoke::Verdict Smoke::check_groups_clear() {
    // At the display's scale 1; the last one is narrow.
    constexpr std::array<std::array<int, 2>, 3> sizes{{{1280, 800}, {1600, 900}, {900, 800}}};
    ControlsState& state = controls();
    int width = 0;
    int height = 0;
    SDL_GetWindowSize(f_->window, &width, &height);
    if (phase_ == 0) {
        start_window_ = ImVec2(static_cast<float>(width), static_cast<float>(height));
        window_size_ = 0;
        expects_error_ = true;
        report_error(state, "Step failed: erosion with deposition did not converge: this "
                            "problem is part of the check");
        phase_ = 1;
    }
    const bool back = window_size_ == sizes.size();
    const float scale = ImGui::GetStyle().FontScaleDpi;
    const auto scaled = [scale](int size) {
        return static_cast<int>(static_cast<float>(size) * scale);
    };
    const int wanted_width = back ? static_cast<int>(start_window_.x)
                                  : scaled(sizes[window_size_][0]);
    const int wanted_height = back ? static_cast<int>(start_window_.y)
                                   : scaled(sizes[window_size_][1]);
    const std::string size = std::to_string(wanted_width) + " x " + std::to_string(wanted_height);
    if (phase_ == 1) {
        if (!SDL_SetWindowSize(f_->window, wanted_width, wanted_height)) {
            return fail(std::string("SDL_SetWindowSize failed: ") + SDL_GetError());
        }
        still_frames_ = 0;
        phase_ = 2;
        return wait("the window to be " + size);
    }
    if (width != wanted_width || height != wanted_height) {
        still_frames_ = 0;
        return wait("the window to be " + size + ", not " + std::to_string(width) + " x " +
                    std::to_string(height));
    }
    if (++still_frames_ <= settle_frames) {
        return wait("the groups to settle at " + size);
    }
    if (back) {
        end_expected_error();
        return pass("at 1280 x 800, 1600 x 900 and 900 x 800");
    }
    const std::array names{"bar", "message", "notice"};
    for (std::size_t a = 0; a < names.size(); ++a) {
        if (!drawn(names[a])) {
            return fail(std::string("no ") + names[a] + " at " + size);
        }
        const Box& box = state.places.now.at(names[a]);
        if (box.min.x < 0.0f || box.min.y < 0.0f || box.max.x > static_cast<float>(width) ||
            box.max.y > static_cast<float>(height)) {
            return fail(std::string("the ") + names[a] + " goes beyond the window at " + size);
        }
        for (std::size_t b = 0; b < a; ++b) {
            if (overlap(box, state.places.now.at(names[b]))) {
                return fail(std::string("the ") + names[a] + " covers the " + names[b] + " at " +
                            size);
            }
        }
    }
    ++window_size_;
    phase_ = 1;
    return wait("the next size");
}
