#include "smoke.hpp"

#include <array>
#include <chrono>
#include <cmath>
#include <format>
#include <optional>
#include <string>
#include <utility>

#include <imgui.h>

#include "core/timer.hpp"
#include "core/units.hpp"
#include "run_controls.hpp"
#include "view_camera.hpp"

// The smoke run's checks of the bar and its keys.

namespace {

constexpr double hold_s = 3.0;  // how long steps are counted
constexpr double step_size_hold_s = 4.0;

}  // namespace

void Smoke::count_from_now() {
    counted_from_ = std::chrono::steady_clock::now();
    baseline_steps_ = shown_steps();
}

Smoke::Verdict Smoke::count_steps(double seconds, std::int64_t least, std::int64_t most) const {
    if (lm::seconds_since(counted_from_) < seconds) {
        return wait(num(seconds) + " s of the run");
    }
    const std::int64_t steps = shown_steps() - baseline_steps_;
    if (steps < least || steps > most) {
        return fail(std::to_string(steps) + " steps in " + num(seconds) + " s, not " +
                    std::to_string(least) + " to " + std::to_string(most));
    }
    return pass(std::to_string(steps));
}

Smoke::Verdict Smoke::check_bar_play() {
    switch (phase_) {
        case 0:
            click_control("bar/play");
            return go_on(1, "the click on Play");
        case 1:
            if (!controls().run.status.playing || shown_steps() < 1) {
                return wait("a step shown while playing");
            }
            click_control("bar/play");
            return go_on(2, "the click on Pause");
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
            return go_on(1, "the click on Play");
        case 1:
            if (!state.run.status.playing) {
                return wait("the run to play");
            }
            press_arrow();
            press(SDLK_SPACE, SDL_SCANCODE_SPACE);
            still_frames_ = 0;
            return go_on(2, "the key events");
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
            return go_on(3, "the key events");
        case 3:
            if (!state.run.status.playing) {
                return wait("Space to play");
            }
            if (state.run.pace_yr_per_s != 5000.0) {
                return fail("Space pressed the focused + too: the pace is " +
                            num(state.run.pace_yr_per_s));
            }
            press(SDLK_SPACE, SDL_SCANCODE_SPACE);
            return go_on(4, "the key events");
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
        return go_on(phase_ + 1, "the events");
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
        return go_on(1, "the events");
    }
    if (phase_ == 1) {
        // Both in one frame, at the slowest pace, where the - does nothing. In the other
        // order it would undo the +.
        state.run.pace_yr_per_s = 1000.0;
        const std::string typed_with = typed_with_;
        for (const char character : {'-', '+'}) {
            Step down = typed_step(character, {});
            Step up = key_step(down.event.key.key, down.event.key.scancode, false,
                               SDL_KMOD_NONE);
            SDL_PushEvent(&down.event);
            SDL_PushEvent(&up.event);
        }
        typed_with_ = typed_with;
        return go_on(2, "two keys in one frame");
    }
    if (state.run.pace_yr_per_s != 2000.0) {
        return fail("- and then + in one frame made the pace " + num(state.run.pace_yr_per_s) +
                    ", not 2000");
    }
    state.run.pace_yr_per_s = 0.0;
    return pass(typed_with_);
}

// Steps of 1,000 yr at 2,000 yr a second: 6 in 3 s, and one that may be under way.
Smoke::Verdict Smoke::check_pace_holds() {
    ControlsState& state = controls();
    switch (phase_) {
        case 0:
            if (state.settings.time.dt_yr != 1000.0) {
                return fail("the step is not 1,000 yr; the script is void");
            }
            state.run.pace_yr_per_s = 0.0;
            start_run(state);
            baseline_steps_ = shown_steps();
            return go_on(1, "the run to play");
        case 1:
            if (!state.run.status.playing || shown_steps() < baseline_steps_ + 3) {
                return wait("3 steps without a limit");
            }
            click_control("bar/pace");
            click_control("bar/pace/2000",
                          expect([&state] { return state.run.pace_yr_per_s == 2000.0; },
                                 "the list did not set the pace"));
            return go_on(2, "the clicks");
        case 2:
        case 5:
            // Steps from before the choice may still be on their way to the screen.
            if (!caught_up()) {
                return wait("the steps made so far on screen");
            }
            count_from_now();
            return go_on(phase_ + 1, "the count to begin");
        case 3:
        case 6: {
            const Verdict count = count_steps(hold_s, 3, 8);
            if (count.kind == Verdict::Kind::failed) {
                return fail((phase_ == 3 ? "after the choice: " : "after Pause and Play: ") +
                            count.text);
            }
            if (count.kind == Verdict::Kind::waiting) {
                return count;
            }
            counts_ = (phase_ == 3 ? "" : counts_ + ", then ") + count.text;
            state.sim.pause();
            return go_on(phase_ + 1, "the run to stop");
        }
        case 4:
            if (!settled()) {
                return wait("the run to stop");
            }
            // The worker would still hold the old limit, so Play proves nothing without this.
            state.sim.set_max_steps_per_second(0.0);
            click_control("bar/play");
            return go_on(5, "the click on Play");
        default:
            if (!settled()) {
                return wait("the run to stop");
            }
            state.run.pace_yr_per_s = 0.0;
            return pass(counts_ + " steps in " + num(hold_s) + " s at 2 a second");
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
            baseline_steps_ = shown_steps();
            return go_on(1, "the run to play");
        case 1:
            if (!state.run.status.playing || shown_steps() == baseline_steps_) {
                return wait("a step of the run");
            }
            kept_value_ = std::exchange(state.settings.geology.hard_fraction, 5.0);
            click_control("bar/step size");
            click_control("bar/step size/2000",
                          expect([&state] { return state.settings.time.dt_yr == 2000.0; },
                                 "the list did not set the step size"));
            return go_on(2, "the clicks");
        case 2:
            count_from_now();
            first_steps_.reset();
            return go_on(3, "the count to begin");
        case 3: {
            const std::int64_t steps = shown_steps();
            // The first may have been under way at the old size.
            if (!first_steps_ && steps > baseline_steps_) {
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
            const Verdict count = count_steps(step_size_hold_s, 3, 5);
            if (count.kind != Verdict::Kind::passed) {
                return count;
            }
            counts_ = count.text;
            state.sim.pause();
            return go_on(4, "the run to stop");
        }
        default:
            if (!settled()) {
                return wait("the run to stop");
            }
            state.settings.geology.hard_fraction = kept_value_;
            state.settings.time.dt_yr = 1000.0;
            state.run.pace_yr_per_s = 0.0;
            return pass(counts_ + " steps of 2,000 yr in " + num(step_size_hold_s) + " s");
    }
}

// "Other...": Enter without a change must not round the size, and a new one is taken.
Smoke::Verdict Smoke::check_step_size_typed() {
    constexpr double long_number = 1234.567890123;
    ControlsState& state = controls();
    switch (phase_) {
        case 0:
            kept_value_ = std::exchange(state.settings.time.dt_yr, long_number);
            click_control("bar/step size");
            click_control("bar/step size/other");
            return go_on(1, "the clicks");
        case 1:
            if (!ImGui::GetIO().WantTextInput) {
                return wait("the field to take the keys");
            }
            press(SDLK_RETURN, SDL_SCANCODE_RETURN);
            return go_on(2, "the key events");
        case 2:
            if (state.list_was_open) {
                return wait("Enter to close the list");
            }
            if (state.settings.time.dt_yr != long_number) {
                return fail("the step size became " +
                            std::format("{}", state.settings.time.dt_yr));
            }
            click_control("bar/step size");
            click_control("bar/step size/other");
            return go_on(3, "the clicks");
        case 3:
            if (!ImGui::GetIO().WantTextInput) {
                return wait("the field to take the keys");
            }
            queue(text_step("2,500", {}));
            press(SDLK_RETURN, SDL_SCANCODE_RETURN);
            return go_on(4, "the key events");
        default: {
            if (state.list_was_open) {
                return wait("Enter to close the list");
            }
            const double size = std::exchange(state.settings.time.dt_yr, kept_value_);
            if (size != 2500.0) {
                return fail("2,500 typed made the step size " + num(size));
            }
            return pass("1234.567890123 yr kept, then 2,500 yr taken");
        }
    }
}

Smoke::Verdict Smoke::check_step_size_refused() {
    ControlsState& state = controls();
    switch (phase_) {
        case 0:
            kept_value_ = state.settings.time.dt_yr;
            click_control("bar/step size");
            click_control("bar/step size/other");
            return go_on(1, "the clicks");
        case 1:
            if (!ImGui::GetIO().WantTextInput) {
                return wait("the field to take the keys");
            }
            queue(text_step("0", {}));
            press(SDLK_RETURN, SDL_SCANCODE_RETURN);
            return go_on(2, "the key events");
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
            return go_on(3, "the key events");
        default:
            if (state.list_was_open) {
                return fail("two Esc did not close the list");
            }
            return pass("\"" + counts_ + "\"");
    }
}

std::optional<std::string> Smoke::bar_wrong(bool with_sea, bool two_rows) const {
    const std::string at = " at " + size_text(window_size());
    if (drawn("bar/sea") != with_sea || controls().sea_shown != (with_sea ? "sea -12 m" : "")) {
        return "the bar says \"" + controls().sea_shown + "\" of the sea" + at;
    }
    if (const auto problem =
            with_sea ? crowded(std::array{"bar/clock", "bar/sea", "bar/pace"})
                     : crowded(std::array{"bar/clock", "bar/pace"})) {
        return problem;
    }
    if (const auto problem = crowded(std::array{"bar"})) {
        return problem;
    }
    const auto& now = controls().places.now;
    const auto below = [&now](const char* name) {
        return now.find(name)->second.min.y >= now.at("bar/pace").max.y;
    };
    if (below("bar/second half") != two_rows) {
        return std::string("the bar has ") + (two_rows ? "one row" : "two rows") + at;
    }
    if (with_sea && below("bar/sea") != two_rows) {
        return "the sea's level is on the other row" + at;
    }
    // The colours start at the lowest level of the sea, whatever its level now.
    if (controls().legend_shown.front() != (with_sea ? "-120 m" : "0 m")) {
        return "the legend starts at " + controls().legend_shown.front() + at;
    }
    return std::nullopt;
}

// It makes a map with a fixed sea, then one whose sea falls by 120 m in the default's 80,000
// years, so that 8 steps of 1000 years take it to -12 m.
Smoke::Verdict Smoke::check_sea_in_bar() {
    // Widths at the display's scale 1: 85, 77 and 60 font sizes.
    constexpr std::array<float, 3> widths{1280.0f, 1160.0f, 900.0f};
    ControlsState& state = controls();
    const auto make_map = [this, &state](const char* fall_m) {
        click_new_map();
        click_control("page/more");
        enter_number("page/map.nx", "64", {});
        enter_number("page/map.ny", "64", {});
        // Down to the last rows.
        queue(wheel_step(-wheel_to_limit, {}));
        enter_number("page/sea.fall_m", fall_m, {});
        click_control("page/create", expect([&state] { return state.open_page == Page::none; },
                                            "Create did not close the page"));
    };
    switch (phase_) {
        case 0:
            set_name("fixed sea");
            save_world(state);
            kept_settings_ = state.settings;
            state.settings.time.dt_yr = 1000.0;
            asked_window_ = start_window_ = window_size();
            still_frames_ = 0;
            make_map("0");
            return go_on(1, "the map with a fixed sea");
        case 1:
            if (state.map.world.sea.moves() || state.map.world.bedrock.nx() != 64) {
                return wait("the map with a fixed sea");
            }
            if (const auto waiting = settle_at(scaled({1160.0f, 800.0f}))) {
                return *waiting;
            }
            if (const auto problem = bar_wrong(false, false)) {
                return fail("with a fixed sea: " + *problem);
            }
            phase_ = 2;
            [[fallthrough]];
        case 2:
            if (const auto waiting = settle_at(start_window_)) {
                return *waiting;
            }
            make_map("120");
            return go_on(3, "the events");
        case 3:
            if (!state.map.world.sea.moves() || state.run.status.steps != 0) {
                return wait("the new map");
            }
            one_more_step();
            return go_on(4, "8 steps");
        case 4:
            if (!step_done()) {
                return wait("8 steps");
            }
            if (shown_steps() < 8) {
                one_more_step();
                return wait("8 steps");
            }
            window_size_ = 0;
            phase_ = 5;
            [[fallthrough]];
        case 5: {
            // The three widths in the view that is on, then in the other.
            const bool flat = views().mode == ViewMode::map_2d;
            const float width = widths.at(window_size_ % widths.size());
            if (const auto waiting = settle_at(scaled({width, 800.0f}))) {
                return *waiting;
            }
            if (const auto problem = bar_wrong(true, width < 1200.0f)) {
                return fail(std::string(flat ? "2D: " : "3D: ") + *problem);
            }
            still_frames_ = 0;
            if (++window_size_ % widths.size() == 0) {
                switch_view(views(), flat ? ViewMode::terrain_3d : ViewMode::map_2d, state.map,
                            f_->map, f_->size.viewport);
            }
            if (window_size_ < 2 * widths.size()) {
                return wait("the next size");
            }
            phase_ = 6;
            [[fallthrough]];
        }
        default:
            if (const auto waiting = settle_at(start_window_)) {
                return *waiting;
            }
            state.settings = kept_settings_;
            return pass("-12 m after 8 steps, in 2D and 3D at three widths; none with a fixed sea");
    }
}
