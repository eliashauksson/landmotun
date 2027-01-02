#include "smoke.hpp"

#include <algorithm>
#include <array>
#include <string>
#include <utility>

#include <imgui.h>

#include "io/toml_write.hpp"
#include "message_box.hpp"
#include "panels.hpp"
#include "process_panel.hpp"
#include "run_controls.hpp"
#include "session/process_settings.hpp"

// The smoke run's checks of the panels at the right: which one is open, and what is changed in
// "Processes" and in "Uplift and rain" while a run plays.

namespace {

constexpr const char* k_field = "processes/erosion.k";
constexpr const char* creep_field = "processes/hillslope.diffusivity_m2_per_yr";
constexpr const char* creep_slider = "processes/hillslope.diffusivity_m2_per_yr/slider";

bool nothing_waits(const RunState& run) { return !run.waiting_uplift && !run.waiting_rain; }

}  // namespace

void Smoke::enter_number(const char* control, const char* text, Seen after_enter) {
    click_control(control);  // which chooses the whole text
    queue(text_step(text, {}));
    press(SDLK_RETURN, SDL_SCANCODE_RETURN, std::move(after_enter));
}

bool Smoke::run_has(const std::string& key, double value) const {
    return f_->controls.map.config_text.find("\n" + key + " = " + lm::toml_float(value) + "\n") !=
           std::string::npos;
}

void Smoke::run_with_panel(const char* button) {
    kept_settings_ = controls().settings;
    start_run(controls());
    baseline_steps_ = shown_steps();
    click_control(button);
}

Smoke::Verdict Smoke::run_goes_on() const {
    if (!f_->controls.run.status.playing) {
        return fail("the run stopped");
    }
    return shown_steps() < baseline_steps_ + 2 ? wait("two more steps") : pass("");
}

Smoke::Verdict Smoke::put_back_and_pass(std::string detail) {
    ControlsState& state = controls();
    if (state.run.status.playing) {
        state.sim.pause();
    }
    if (!settled()) {
        return wait("the run to stop");
    }
    state.settings = kept_settings_;
    state.open_panel = Panel::none;
    state.process_panel = {};
    return pass(std::move(detail));
}

Smoke::Verdict Smoke::check_one_panel() {
    struct Way {
        Panel panel;
        const char* button;
    };
    static constexpr std::array<Way, 3> panels{{{Panel::processes, "top/processes"},
                                                {Panel::help, "top/help"},
                                                {Panel::forcing, "bar/forcing"}}};
    ControlsState& state = controls();
    if (phase_ == 0) {
        close_message(state);  // Esc would close that first
        // Whether this panel is the only one open; Panel::none: whether none is.
        const auto only = [this, &state](Panel open, const std::string& after) {
            return expect(
                [this, &state, open] {
                    bool right = state.open_panel == open;
                    for (const Way& way : panels) {
                        right = right && drawn(panel_name(way.panel)) == (way.panel == open);
                    }
                    return right;
                },
                after + " left the wrong panel open");
        };
        for (const Way& way : panels) {  // each in place of the one before
            click_control(way.button, only(way.panel, std::string("\"") + way.button + "\""));
        }
        click_control(panels.back().button, only(Panel::none, "the last button again"));
        for (const Way& way : panels) {
            const std::string name = panel_name(way.panel);
            click_control(way.button);
            click_control(way.button, only(Panel::none, "the button of " + name + " again"));
            click_control(way.button);
            // The x is drawn in the panel that it closes, which is gone one frame later.
            click_then((name + "/close").c_str(), only(Panel::none, "the x of " + name));
            click_control(way.button);
            press(SDLK_ESCAPE, SDL_SCANCODE_ESCAPE, only(Panel::none, "Esc on " + name));
        }
        return go_on(1, "the clicks");
    }
    return pass("three panels, closed by their button, their x and Esc");
}

// "cut rock" typed in while playing, with a hard_fraction in the settings of a new map that no
// run would take.
Smoke::Verdict Smoke::check_process_beside_wrong_value() {
    ControlsState& state = controls();
    const auto button_width = [&state] {
        const Box& box = state.places.now.at("top/processes");
        return box.max.x - box.min.x;
    };
    switch (phase_) {
        case 0:
            button_width_ = button_width();
            run_with_panel("top/processes");
            return go_on(1, "the click on Processes");
        case 1:
            if (!state.run.status.playing || shown_steps() == baseline_steps_) {
                return wait("a step of the run");
            }
            state.settings.geology.hard_fraction = 2.0;
            enter_number(k_field, "2e-5", expect([&state] {
                             return state.settings.erosion.k == 2e-5;
                         }, "the number typed was not taken"));
            return go_on(2, "the events");
        case 2:
            if (!run_has("k", 2e-5)) {
                return wait("a picture of the run with the new value");
            }
            if (!run_has("hard_fraction", kept_settings_.geology.hard_fraction)) {
                return fail("another value of the panel got into the run");
            }
            if (changed_processes(state) != 1 || button_width() <= button_width_) {
                return fail("the button does not say that 1 value is changed");
            }
            baseline_steps_ = shown_steps();
            return go_on(3, "the run to go on");
        case 3:
            if (const Verdict on = run_goes_on(); on.kind != Verdict::Kind::passed) {
                return on;
            }
            phase_ = 4;
            [[fallthrough]];
        default:
            return put_back_and_pass("cut rock 2e-5 from step " + std::to_string(baseline_steps_) +
                        " or before");
    }
}

Smoke::Verdict Smoke::check_process_refused() {
    ControlsState& state = controls();
    switch (phase_) {
        case 0:
            run_with_panel("top/processes");
            click_control("processes/Rivers/more");
            enter_number("processes/erosion.n", "9", {});
            return go_on(1, "the events");
        case 1:
            if (state.settings.erosion.n != kept_settings_.erosion.n) {
                return fail("the value became " + num(state.settings.erosion.n));
            }
            if (!drawn("processes/erosion.n/problem")) {
                return wait("the reason in the panel");
            }
            counts_.clear();
            for (const NumberField& field : state.process_panel.fields) {
                if (!field.problem.empty()) {
                    counts_ += "\"" + field.typed + "\" " + field.problem;
                }
            }
            if (counts_ != "\"9\" must be 0.5 to 4") {
                return fail("the panel holds: " + counts_);
            }
            baseline_steps_ = shown_steps();
            return go_on(2, "the run to go on");
        case 2:
            if (const Verdict on = run_goes_on(); on.kind != Verdict::Kind::passed) {
                return on;
            }
            if (!run_has("n", kept_settings_.erosion.n)) {
                return fail("the refused value got into the run");
            }
            phase_ = 3;
            [[fallthrough]];
        default:
            return put_back_and_pass(counts_);
    }
}

Smoke::Verdict Smoke::check_process_reset() {
    ControlsState& state = controls();
    const lm::Config& usual = state.defaults;
    switch (phase_) {
        case 0:
            run_with_panel("top/processes");
            enter_number(k_field, "2e-5", {});
            enter_number(creep_field, "1", {});
            return go_on(1, "the events");
        case 1:
            if (!run_has("k", 2e-5) || !run_has("diffusivity_m2_per_yr", 1.0)) {
                return wait("a picture with both values");
            }
            click_control("processes/erosion.k/reset", expect([&state, &usual] {
                              return state.settings.erosion.k == usual.erosion.k &&
                                     changed_processes(state) == 1;
                          }, "\"reset\" did not bring back the default of one value"));
            return go_on(2, "the click on reset");
        case 2:
            if (!run_has("k", usual.erosion.k)) {
                return wait("a picture with the default of cut rock");
            }
            if (!run_has("diffusivity_m2_per_yr", 1.0)) {
                return fail("\"reset\" changed another value of the run");
            }
            click_control("processes/all defaults", expect([&state] {
                              return changed_processes(state) == 0;
                          }, "\"all defaults\" left a changed value"));
            return go_on(3, "the click on all defaults");
        case 3:
            if (!run_has("diffusivity_m2_per_yr", usual.hillslope.diffusivity_m2_per_yr)) {
                return wait("a picture with the defaults");
            }
            phase_ = 4;
            [[fallthrough]];
        default:
            return put_back_and_pass("one value, then all, also in the run");
    }
}

Smoke::Verdict Smoke::check_forcing_playing() {
    ControlsState& state = controls();
    const lm::Forcing& forcing = state.map.world.forcing;
    const RunState& run = state.run;
    switch (phase_) {
        case 0:
            kept_forcing_ = forcing;
            // So slowly that the next picture is always ready when one is on screen.
            state.run.frame_share = 10'000;
            run_with_panel("bar/forcing");
            enter_number("forcing/uplift", "2", expect([&state, &run] {
                             const Box& last = state.places.last.at("forcing/uplift/slider");
                             const Box& now = state.places.now.at("forcing/uplift/slider");
                             return run.waiting_uplift == 0.002 && !run.waiting_rain &&
                                    last.min.y == now.min.y;
                         }, "2 mm/yr does not wait for the next step, or moved the slider"));
            return go_on(1, "the events");
        case 1:
            if (!nothing_waits(run) || forcing.uplift_m_per_yr != 0.002) {
                return wait("a picture with the uplift, and nothing waiting");
            }
            if (forcing.rain_m_per_yr != kept_forcing_.rain_m_per_yr) {
                return fail("the rain changed too");
            }
            enter_number("forcing/rain", "3", expect([&run] {
                             return run.waiting_rain == 3.0 && !run.waiting_uplift;
                         }, "3 m/yr does not wait for the next step"));
            return go_on(2, "the events");
        case 2:
            if (!nothing_waits(run) || forcing.rain_m_per_yr != 3.0) {
                return wait("a picture with the rain, and nothing waiting");
            }
            if (forcing.uplift_m_per_yr != 0.002) {
                return fail("the uplift did not stay");
            }
            if (!run.status.playing) {
                return fail("the run stopped");
            }
            change_forcing(state, lm::CommandKind::set_rain, kept_forcing_.rain_m_per_yr);
            baseline_steps_ = shown_steps();
            frames_arriving_ = 0;
            return go_on(3, "the next picture but one");
        case 3:
            // Some frames after a picture began to come the worker has made the next one.
            if (!run.arriving || shown_steps() == baseline_steps_ || ++frames_arriving_ < 30) {
                return wait("the next picture but one");
            }
            change_forcing(state, lm::CommandKind::set_uplift_rate, 0.003);
            baseline_steps_ = shown_steps();
            frames_arriving_ = 0;
            return go_on(4, "a step to take 3 mm/yr");
        case 4:
            // Taken, while the picture from before it arrives: the one after it will show it.
            if (run.status.pending_changes != 0 || !run.arriving ||
                shown_steps() == baseline_steps_ || ++frames_arriving_ < 30) {
                return wait("a step to take 3 mm/yr");
            }
            // Set back before that picture is on screen.
            change_forcing(state, lm::CommandKind::set_uplift_rate, 0.002);
            between_shown_ = false;
            return go_on(5, "the value set back");
        case 5:
            between_shown_ = between_shown_ || forcing.uplift_m_per_yr == 0.003;
            if (forcing.uplift_m_per_yr == 0.003 && run.waiting_uplift != 0.002) {
                return fail("3 mm/yr counts as settled, but the run has 2 again");
            }
            if (!nothing_waits(run) || !between_shown_) {
                return wait("a picture with 3 mm/yr, and then one with 2 again");
            }
            change_forcing(state, lm::CommandKind::set_uplift_rate,
                           kept_forcing_.uplift_m_per_yr);
            return go_on(6, "the old uplift");
        case 6:
            if (!nothing_waits(run)) {
                return wait("a picture with the old values");
            }
            state.run.frame_share = small_share;
            phase_ = 7;
            [[fallthrough]];
        default:
            return put_back_and_pass("uplift 2 mm/yr, rain 3 m/yr");
    }
}

// The slider's middle is the stop at 0.5, where the grab stands for 0.6 too.
Smoke::Verdict Smoke::check_forcing_stop() {
    ControlsState& state = controls();
    const RunState& run = state.run;
    switch (phase_) {
        case 0:
            kept_forcing_ = state.map.world.forcing;
            run_with_panel("bar/forcing");
            enter_number("forcing/rain", "0.6", expect([&run] { return run.waiting_rain == 0.6; },
                                                       "0.6 m/yr was not taken"));
            click_control("forcing/rain/slider", expect([&state, &run] {
                              return run.waiting_rain.value_or(
                                         state.map.world.forcing.rain_m_per_yr) == 0.5;
                          }, "a click on the slider's grab did not choose its stop"));
            return go_on(1, "the click on the slider");
        case 1:
            change_forcing(state, lm::CommandKind::set_rain, kept_forcing_.rain_m_per_yr);
            return go_on(2, "the old rain");
        case 2:
            if (!nothing_waits(run)) {
                return wait("a picture with the old rain");
            }
            phase_ = 3;
            [[fallthrough]];
        default:
            return put_back_and_pass("rain 0.5 m/yr by a click where 0.6 stood");
    }
}

Smoke::Verdict Smoke::check_slider() {
    ControlsState& state = controls();
    const double before = kept_settings_.hillslope.diffusivity_m2_per_yr;
    switch (phase_) {
        case 0:
            run_with_panel("top/processes");
            return go_on(1, "the click on Processes");
        case 1:
            if (!state.run.status.playing) {
                return wait("the run to play");
            }
            aim_at(creep_slider);  // the moves below begin where this ends
            return go_on(2, "the pointer on the slider");
        case 2: {
            const auto held = [&state, before] {
                return expect(
                    [&state, before] {
                        bool dragged = false;
                        for (const NumberField& field : state.process_panel.fields) {
                            dragged = dragged || field.held.has_value();
                        }
                        return dragged &&
                               state.settings.hillslope.diffusivity_m2_per_yr == before &&
                               state.run.started_with->hillslope.diffusivity_m2_per_yr == before;
                    },
                    "the slider is not held, or its value counted before it was let go");
            };
            queue(button_step(SDL_BUTTON_LEFT, true, held()));
            for (int k = 0; k < 3; ++k) {
                queue(move_by(20.0f, 0.0f, held()));
            }
            queue(button_step(SDL_BUTTON_LEFT, false, expect([&state, before] {
                const double after = state.settings.hillslope.diffusivity_m2_per_yr;
                return after > before &&
                       state.run.started_with->hillslope.diffusivity_m2_per_yr == after;
            }, "the slider was let go and its value does not count")));
            return go_on(3, "the drag");
        }
        case 3:
            kept_value_ = state.settings.hillslope.diffusivity_m2_per_yr;
            if (!run_has("diffusivity_m2_per_yr", kept_value_)) {
                return wait("a picture with the new value");
            }
            phase_ = 4;
            [[fallthrough]];
        default:
            return put_back_and_pass("soil creep from " + num(before) + " to " + num(kept_value_));
    }
}

Smoke::Verdict Smoke::check_help_while_hidden() {
    ControlsState& state = controls();
    if (phase_ == 0) {
        const auto shown = [this, &state](bool bar, bool help, const char* after) {
            return expect(
                [this, &state, bar, help] {
                    return drawn("bar") == bar && drawn("help") == help && state.hidden != bar;
                },
                std::string(after) + " left the wrong controls");
        };
        // F1 is answered once the panels are drawn, so what it did shows one frame later.
        const auto press_f1 = [this](Seen after) {
            press(SDLK_F1, SDL_SCANCODE_F1);
            queue_frame(std::move(after));
        };
        press_f1(shown(true, true, "F1"));
        press(SDLK_H, SDL_SCANCODE_H, shown(false, false, "H"));
        press_f1(shown(true, true, "F1 while hidden"));
        press(SDLK_H, SDL_SCANCODE_H, shown(false, false, "the second H"));
        press(SDLK_H, SDL_SCANCODE_H, shown(true, true, "the third H"));
        press_f1(shown(true, false, "the last F1"));
        return go_on(1, "the key events");
    }
    return pass("the controls came back with the help");
}

// What was typed and what became of it, in the cases that are easy to lose.
Smoke::Verdict Smoke::check_edits_kept() {
    ControlsState& state = controls();
    switch (phase_) {
        case 0:
            run_with_panel("top/processes");
            click_control(k_field);
            queue(text_step("2e-5", {}));
            press(SDLK_F1, SDL_SCANCODE_F1, expect([&state] {
                      return state.settings.erosion.k == 2e-5 && state.open_panel == Panel::help;
                  }, "F1 lost the number being typed, or did not open the help"));
            click_control("top/processes");
            click_control("processes/Rivers/more");
            enter_number("processes/erosion.n", "4.0000000001", {});
            return go_on(1, "the events");
        case 1: {
            const auto index =
                std::ranges::find(lm::process_settings(), "n", &lm::NumberSetting::key) -
                lm::process_settings().begin();
            const NumberField& n = state.process_panel.fields.at(static_cast<std::size_t>(index));
            if (n.typed != "4.0000000001" || n.problem.empty()) {
                return fail("the refused text became \"" + n.typed + "\"");
            }
            // 0 is refused as long as gravel shields the rivers' beds.
            enter_number("processes/erosion.k_sediment", "0", expect([&state] {
                             return state.settings.erosion.k_sediment > 0.0;
                         }, "cut sediment 0 was taken beside a gravel shield"));
            enter_number("processes/erosion.gravel_scale_m", "0", {});
            enter_number("processes/erosion.k_sediment", "0", expect([&state] {
                             return state.settings.erosion.k_sediment == 0.0;
                         }, "a refusal that no longer holds kept its value out"));
            return go_on(2, "the events");
        }
        case 2:
            if (!run_has("k_sediment", 0.0)) {
                return wait("a picture with cut sediment 0");
            }
            phase_ = 3;
            [[fallthrough]];
        default:
            return put_back_and_pass("F1 while typing, and refused texts");
    }
}

// Space and a changed process value in one frame.
Smoke::Verdict Smoke::check_change_with_pause() {
    ControlsState& state = controls();
    const auto toggle_and_change = [&state](double k) {
        toggle_run(state);  // as Space does
        lm::Config next = state.settings;
        next.erosion.k = k;
        change_processes(state, next);
    };
    switch (phase_) {
        case 0:
            kept_settings_ = state.settings;
            start_run(state);
            return go_on(1, "the run to play");
        case 1:
            if (!state.run.status.playing) {
                return wait("the run to play");
            }
            toggle_and_change(3e-5);
            return go_on(2, "the run to stop");
        case 2:
            if (state.run.status.playing) {
                return fail("a change in the frame of Pause made the run play on");
            }
            if (!settled()) {
                return wait("the run to stop");
            }
            toggle_and_change(4e-5);
            return go_on(3, "the run to play");
        case 3:
            if (!run_has("k", 4e-5)) {
                return wait("a picture with the value changed in the frame of Play");
            }
            phase_ = 4;
            [[fallthrough]];
        default:
            return put_back_and_pass("a change with Pause and one with Play");
    }
}
