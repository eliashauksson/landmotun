#include "smoke.hpp"

#include <array>
#include <chrono>
#include <string>
#include <utility>

#include <imgui_internal.h>  // HoveredWindow, ImRect, BringWindowToDisplayFront

#include "message_box.hpp"
#include "run_controls.hpp"

// The smoke run's checks of the message, of what lies over what, and of where the groups stand.

namespace {

constexpr int settle_frames = 4;  // until every group stands by its neighbour's last size
constexpr std::chrono::seconds past_good_news{5};
constexpr const char* long_problem =
    "Step failed: erosion with deposition did not converge: this problem is part of the check";

ImRect rect(const Box& box) { return {box.min, box.max}; }

}  // namespace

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
            const ImRect panel = rect(state.places.now.at("panel"));
            const ImRect message = rect(state.places.now.at("message"));
            if (!panel.Overlaps(message)) {
                return fail("the message does not lie on the panel; the script is void");
            }
            // The panel's title, right of its arrow.
            click({panel.GetCenter().x, panel.Min.y + 0.5f * ImGui::GetFrameHeight()}, true);
            ImRect both = panel;
            both.ClipWith(message);
            queue(move_to(ImFloor(both.GetCenter()), true));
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
            if (drawn("message") || !state.status.empty()) {
                return wait("its x to close the message");
            }
            end_expected_error();
            return pass("the news went, the problem stayed in front until closed");
    }
}

Smoke::Verdict Smoke::check_escape() {
    ControlsState& state = controls();
    if (phase_ == 0) {
        show_expected_error();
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

// The message is put in front, as Dear ImGui puts a window that shows for the first time.
Smoke::Verdict Smoke::check_list_in_front() {
    constexpr const char* entry = "bar/step size/5000";
    ControlsState& state = controls();
    if (phase_ == 0) {
        kept_value_ = state.settings.time.dt_yr;
        show_expected_error(long_problem);
        click_control("bar/step size");
        still_frames_ = 0;
        phase_ = 1;
        return wait("the click on the list");
    }
    if (phase_ == 1) {
        if (!state.list_was_open || !drawn("message") || !drawn(entry)) {
            return wait("the list and the message");
        }
        if (++still_frames_ < settle_frames) {
            return wait("the list to find its place");
        }
        const ImRect message = rect(state.places.now.at("message"));
        const ImVec2 point = rect(state.places.now.at(entry)).GetCenter();
        if (!message.Contains(point)) {
            return fail("the entry's middle (" + num(point.x) + ", " + num(point.y) +
                        ") is not over the message (" + num(message.Min.x) + ", " +
                        num(message.Min.y) + " to " + num(message.Max.x) + ", " +
                        num(message.Max.y) + "); the script is void");
        }
        ImGui::BringWindowToDisplayFront(ImGui::FindWindowByName("message"));
        click_control(entry);
        phase_ = 2;
        return wait("the click on the entry");
    }
    const double size = std::exchange(state.settings.time.dt_yr, kept_value_);
    if (size != 5000.0) {
        return fail("a click on 5,000 yr under the message left " + num(size));
    }
    end_expected_error();
    return pass("an entry over the message took its click");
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
        show_expected_error();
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
        show_expected_error(long_problem);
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
    const ImRect window(0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height));
    const std::array names{"bar", "message", "notice"};
    for (std::size_t a = 0; a < names.size(); ++a) {
        if (!drawn(names[a])) {
            return fail(std::string("no ") + names[a] + " at " + size);
        }
        const ImRect box = rect(state.places.now.at(names[a]));
        if (!window.Contains(box)) {
            return fail(std::string("the ") + names[a] + " goes beyond the window at " + size);
        }
        for (std::size_t b = 0; b < a; ++b) {
            if (box.Overlaps(rect(state.places.now.at(names[b])))) {
                return fail(std::string("the ") + names[a] + " covers the " + names[b] + " at " +
                            size);
            }
        }
    }
    ++window_size_;
    phase_ = 1;
    return wait("the next size");
}
