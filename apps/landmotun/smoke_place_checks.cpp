#include "smoke.hpp"

#include <array>
#include <chrono>
#include <cmath>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include <imgui_internal.h>  // HoveredWindow, ImRect, BringWindowToDisplayFront

#include "message_box.hpp"
#include "run_controls.hpp"
#include "session/process_settings.hpp"

// The smoke run's checks of the message, of what lies over what, and of where the groups stand.

namespace {

constexpr int settle_frames = 4;  // until every group stands by its neighbour's last size
constexpr std::chrono::seconds past_good_news{5};
constexpr const char* long_problem =
    "Step failed: erosion with deposition did not converge: this problem is part of the check";

// At the display's scale 1; the last one is narrow.
constexpr std::array<ImVec2, 3> window_sizes{ImVec2(1280.0f, 800.0f), ImVec2(1600.0f, 900.0f),
                                             ImVec2(900.0f, 800.0f)};
constexpr std::size_t narrow_size = 2;
constexpr ImVec2 card_gone_size{800.0f, 800.0f};  // too narrow for the card beside the help

ImRect rect(const Box& box) { return {box.min, box.max}; }

}  // namespace

Smoke::Verdict Smoke::check_message() {
    ControlsState& state = controls();
    switch (phase_) {
        case 0:
            save_world(state);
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
            pin_low();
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
            const ImRect card = rect(state.places.now.at("card"));
            const ImRect message = rect(state.places.now.at("message"));
            if (!card.Overlaps(message)) {
                return fail("the message does not lie on the card; the script is void");
            }
            click({card.GetCenter().x, card.Min.y + 0.5f * ImGui::GetFrameHeight()}, true);
            ImRect both = card;
            both.ClipWith(message);
            queue(move_to(ImFloor(both.GetCenter()), true));
            phase_ = 5;
            return wait("the click in the card");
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
            state.pin.reset();
            return pass("the news went, the problem stayed in front until closed");
    }
}

Smoke::Verdict Smoke::check_escape() {
    ControlsState& state = controls();
    if (phase_ == 0) {
        show_expected_error();
        state.open_panel = Panel::help;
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
                           (state.open_panel == Panel::help) == help;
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
    constexpr const char* entry = "bar/pace/10000";
    ControlsState& state = controls();
    if (phase_ == 0) {
        kept_value_ = state.run.pace_yr_per_s;
        show_expected_error(long_problem);
        click_control("bar/pace");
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
    const double pace = state.run.pace_yr_per_s;
    set_pace(state, kept_value_);
    if (pace != 10000.0) {
        return fail("a click on 10,000 yr a second under the message left " + num(pace));
    }
    end_expected_error();
    return pass("an entry over the message took its click");
}

Smoke::Verdict Smoke::check_hide() {
    ControlsState& state = controls();
    if (phase_ == 0) {
        if (!drawn("notice") || !drawn("bar") || !drawn("top")) {
            return wait("the bar, the buttons at the top and the notice");
        }
        const auto shown = [this](bool all) {
            return expect(
                [this, all] {
                    return drawn("bar") == all && drawn("top") == all && drawn("notice");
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
        press(SDLK_F1, SDL_SCANCODE_F1);  // what it shows is drawn one frame later
        queue_frame(expect(
            [this, &state] {
                return drawn("bar") && drawn("top") && state.open_panel == Panel::help;
            },
            "F1 did not bring the controls back with the help"));
        press(SDLK_F1, SDL_SCANCODE_F1,
              expect([&state] { return state.open_panel != Panel::help; },
                     "a second F1 left the help"));
        phase_ = 3;
        return wait("the key events");
    }
    return pass("the notice and a problem stay; F1 brings all back");
}

std::string Smoke::size_text(ImVec2 size) {
    return num(static_cast<double>(size.x)) + " x " + num(static_cast<double>(size.y));
}

ImVec2 Smoke::window_size() const {
    int width = 0;
    int height = 0;
    SDL_GetWindowSize(f_->window, &width, &height);
    return {static_cast<float>(width), static_cast<float>(height)};
}

void Smoke::pin_middle() {
    const lm::WorldPoint middle = lm::map_centre(f_->map.extent());
    controls().pin = Pin{.spot = middle, .cell = *lm::cell_at(f_->map.extent(), middle)};
    controls().show_numbers = true;
}

void Smoke::pin_low() {
    const lm::MapExtent& extent = f_->map.extent();
    const lm::WorldPoint middle = lm::map_centre(extent);
    const lm::WorldPoint low{middle.x, extent.origin_y + 0.1 * extent.ny * extent.dx};
    controls().pin = Pin{.spot = low, .cell = *lm::cell_at(extent, low)};
}

void Smoke::begin_sizes() {
    asked_window_ = start_window_ = window_size();
    window_size_ = 0;
    still_frames_ = 0;
    show_expected_error(long_problem);
}

std::optional<Smoke::Verdict> Smoke::settle_at(ImVec2 wanted) {
    if (asked_window_.x != wanted.x || asked_window_.y != wanted.y) {
        if (!SDL_SetWindowSize(f_->window, static_cast<int>(wanted.x),
                               static_cast<int>(wanted.y))) {
            return fail(std::string("SDL_SetWindowSize failed: ") + SDL_GetError());
        }
        asked_window_ = wanted;
        still_frames_ = 0;
        return wait("the window to be " + size_text(wanted));
    }
    const ImVec2 size = window_size();
    if (size.x != wanted.x || size.y != wanted.y) {
        still_frames_ = 0;
        return wait("the window to be " + size_text(wanted) + ", not " + size_text(size));
    }
    if (++still_frames_ <= settle_frames) {
        return wait("the groups to settle at " + size_text(wanted));
    }
    return std::nullopt;
}

std::size_t Smoke::window_size_count() { return window_sizes.size(); }

ImVec2 Smoke::check_size(std::size_t index) const {
    if (index >= window_sizes.size()) {
        return start_window_;
    }
    const float scale = ImGui::GetStyle().FontScaleDpi;
    return {std::floor(window_sizes[index].x * scale), std::floor(window_sizes[index].y * scale)};
}

std::optional<std::string> Smoke::crowded(std::span<const char* const> names) const {
    const ImVec2 size = window_size();
    const ImRect window(ImVec2(0.0f, 0.0f), size);
    for (std::size_t a = 0; a < names.size(); ++a) {
        if (!drawn(names[a])) {
            return std::string("no ") + names[a] + " at " + size_text(size);
        }
        const ImRect box = rect(controls().places.now.at(names[a]));
        if (!window.Contains(box)) {
            return std::string("the ") + names[a] + " goes beyond the window at " +
                   size_text(size);
        }
        for (std::size_t b = 0; b < a; ++b) {
            if (box.Overlaps(rect(controls().places.now.at(names[b])))) {
                return std::string("the ") + names[a] + " covers the " + names[b] + " at " +
                       size_text(size);
            }
        }
    }
    return std::nullopt;
}

Smoke::Verdict Smoke::check_groups_clear() {
    if (phase_ == 0) {
        begin_sizes();
        pin_middle();
        phase_ = 1;
    }
    if (const std::optional<Verdict> waiting = settle_at(check_size(window_size_))) {
        return *waiting;
    }
    if (window_size_ == window_sizes.size()) {
        end_expected_error();
        controls().pin.reset();
        controls().show_numbers = false;
        return pass("at 1280 x 800, 1600 x 900 and 900 x 800, also of the card and the numbers");
    }
    // The message may lie over the card.
    if (const auto problem = crowded(std::array{"bar", "top", "view", "colours", "legend",
                                                "notice", "numbers", "card"})) {
        return fail(*problem);
    }
    if (const auto problem = crowded(std::array{"bar", "top", "view", "colours", "legend",
                                                "message", "notice"})) {
        return fail(*problem);
    }
    if (window_size_ == narrow_size &&
        !(controls().places.now.at("legend").min.y > controls().places.now.at("colours").max.y)) {
        return fail("the legend does not stand below its button in the narrow window");
    }
    ++window_size_;
    return wait("the next size");
}

// With Help open in the smallest window: the card is not drawn, its pin stays, and Esc closes the
// help and not the card. Then the first size again, and nothing once that is there.
std::optional<Smoke::Verdict> Smoke::card_gives_way() {
    ControlsState& state = controls();
    if (phase_ == 1) {
        end_expected_error();  // no message, which Esc would close first
        state.open_panel = Panel::help;
        phase_ = 2;
    }
    if (phase_ == 2) {
        const float scale = ImGui::GetStyle().FontScaleDpi;
        if (const std::optional<Verdict> waiting = settle_at(ImVec2(
                std::floor(card_gone_size.x * scale), std::floor(card_gone_size.y * scale)))) {
            return waiting;
        }
        if (!drawn("help") || !state.pin) {
            return fail("the help or the pin went at " + size_text(window_size()));
        }
        if (drawn("card") || drawn("numbers")) {
            return fail("the card or the numbers do not give way to the help at " +
                        size_text(window_size()));
        }
        press(SDLK_ESCAPE, SDL_SCANCODE_ESCAPE, expect([&state] {
                  return state.open_panel == Panel::none && state.pin.has_value();
              }, "Esc did not close the help, or closed the card that is not drawn"));
        phase_ = 3;
        return wait("Esc");
    }
    return settle_at(check_size(window_size_));
}

// UI 1's check with each panel open and all of its values shown, in 3D and in 2D, where there
// is no notice and the 3D look closes. Help leaves too little beside it in the narrow window for
// the numbers, and the message lies over it there. In a still narrower one the card goes too.
Smoke::Verdict Smoke::check_groups_clear_with_panel() {
    constexpr std::array panels{Panel::processes, Panel::forcing, Panel::help, Panel::look};
    ControlsState& state = controls();
    if (phase_ == 0) {
        begin_sizes();
        pin_middle();
        panel_case_ = 0;
        for (const lm::NumberSetting& setting : lm::process_settings()) {
            state.process_panel.all_of_group.insert(setting.group);
        }
        state.open_panel = panels[0];
        phase_ = 1;
    }
    if (window_size_ == window_sizes.size()) {
        if (const std::optional<Verdict> waiting = card_gives_way()) {
            return *waiting;
        }
        state.pin.reset();
        state.show_numbers = false;
        return pass("four panels at three sizes, in 3D and in 2D, each with the card");
    }
    if (const std::optional<Verdict> waiting = settle_at(check_size(window_size_))) {
        return *waiting;
    }
    const bool flat = views().mode == ViewMode::map_2d;
    const char* open = panel_name(panels[panel_case_]);
    if (flat && drawn("notice")) {
        return fail("the notice shows in 2D; the script is void");
    }
    const bool closes = flat && panels[panel_case_] == Panel::look;
    if (closes != (state.open_panel == Panel::none)) {
        return fail(std::string("the panel ") + open + (closes ? " stays in 2D" : " closed"));
    }
    std::vector<const char*> apart{"bar", "top", "view", "colours", "legend"};
    if (!flat) {
        apart.push_back("notice");
    }
    std::vector<const char*> with_message = apart;
    with_message.push_back("message");
    if (!closes) {
        apart.push_back(open);
    }
    // They give way where an open panel leaves too little room, the numbers first.
    const bool narrow = window_size_ == narrow_size;
    if (narrow && state.open_panel == Panel::help && drawn("numbers")) {
        return fail("the numbers do not give way to the help");
    }
    if (!state.pin || (!narrow && !drawn("numbers"))) {
        return fail("the pin or the numbers went");
    }
    if (drawn("numbers")) {
        apart.push_back("numbers");
    }
    if (!drawn("card")) {
        return fail("no card at " + size_text(window_size()) + " with " + open);
    }
    apart.push_back("card");
    std::optional<std::string> problem = crowded(apart);
    if (!problem) {
        problem = crowded(with_message);
    }
    if (!problem && !closes) {
        const bool narrow_help = narrow && state.open_panel == Panel::help;
        const bool over = rect(state.places.now.at("message"))
                              .Overlaps(rect(state.places.now.at(open)));
        if (over != narrow_help) {
            problem = std::string("the message ") + (over ? "covers" : "does not lie over") +
                      " the panel " + open + " at " + size_text(window_size());
        }
    }
    if (problem) {
        return fail(*problem + (flat ? ", in 2D" : ", in 3D") + " with " + open + " open");
    }
    // 3D, then 2D, then the next panel, then the next size.
    views().mode = flat ? ViewMode::terrain_3d : ViewMode::map_2d;
    if (flat && ++panel_case_ == panels.size()) {
        panel_case_ = 0;
        if (++window_size_ == window_sizes.size()) {
            state.open_panel = Panel::none;
            state.process_panel = {};
            return wait("the first size");
        }
    }
    state.open_panel = panels[panel_case_];
    still_frames_ = 0;
    return wait("the next panel");
}
