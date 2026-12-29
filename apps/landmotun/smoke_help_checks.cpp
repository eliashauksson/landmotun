#include "smoke.hpp"

#include <algorithm>
#include <cctype>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "core/timer.hpp"
#include "io/settings_help.hpp"
#include "message_box.hpp"
#include "page.hpp"
#include "run_controls.hpp"

// The smoke run's checks of what the panel "Help" lists: that its search finds, and that each key
// does something.

namespace {

constexpr double key_timeout_s = 10.0;  // a step or a file takes less

bool contains(const std::vector<const lm::SettingHelp*>& entries, const lm::SettingHelp* entry) {
    return std::ranges::find(entries, entry) != entries.end();
}

std::string in_case(std::string_view text, int (*change)(int)) {
    std::string changed(text);
    std::ranges::transform(changed, changed.begin(), [change](unsigned char c) {
        return static_cast<char>(change(c));
    });
    return changed;
}

}  // namespace

void Smoke::search_help(const char* text, Seen after) {
    press(SDLK_A, SDL_SCANCODE_A, {}, SDL_KMOD_CTRL);
    if (*text == '\0') {
        press(SDLK_BACKSPACE, SDL_SCANCODE_BACKSPACE);
    } else {
        queue(text_step(text, {}));
    }
    queue_frame(std::move(after));
}

Smoke::Verdict Smoke::check_help_search() {
    ControlsState& state = controls();
    if (phase_ != 0) {
        state.open_panel = Panel::none;
        return pass("by config key, name, text, topic, group and key; nothing for \"zzz\"");
    }
    const std::vector<const lm::SettingHelp*>& shown = state.help.shown;
    const lm::SettingHelp* river = lm::find_setting_help("erosion", "channel_area_m2");
    const lm::SettingHelp* north = lm::find_setting_help("view", "north up");
    const lm::SettingHelp* rock = lm::find_setting_help("geology", "hard_k_factor");
    const lm::SettingHelp* uplift = lm::find_setting_help("uplift", "rate_m_per_yr");
    help_searches_ = {in_case(lm::shown_name(*river), std::tolower),
                      in_case(lm::shown_name(*river), std::toupper)};
    const auto found = [&shown, river, north] {
        return contains(shown, river) && !contains(shown, north);
    };
    state.open_panel = Panel::help;
    click_control("help/search");
    search_help("erosion.channel_area",
                expect([&shown, river] { return shown.size() == 1 && shown.front() == river; },
                       "\"erosion.channel_area\" did not find that one entry alone"));
    for (const std::string& name : help_searches_) {
        search_help(name.c_str(), expect(found, "\"" + name + "\" did not find its entry, or "
                                                               "found \"north up\" too"));
    }
    const lm::SettingHelp* rain = lm::find_setting_help("climate", "rain_m_per_yr");
    for (const auto& [text, wanted, in] :
         {std::tuple{"red half", north, "its longer text"}, std::tuple{"looking", north, "its topic"},
          std::tuple{"at the start (can", rain, "its group"}}) {
        search_help(text, expect([&shown, wanted, river] {
                        return contains(shown, wanted) && !contains(shown, river);
                    }, "\"" + std::string(text) + "\" did not find an entry by " + in));
    }
    search_help("hide or show the controls", expect([this, &shown] {
                    return shown.empty() && drawn("help/Keys and mouse") && !drawn("help/Looking");
                }, "what a key does did not find the key alone"));
    // Uplift is found before it, but its group stands below that of the rock.
    search_help("how fast", expect([&shown, rock, uplift] {
                    const auto at = std::ranges::find(shown, rock);
                    return at != shown.end() && std::find(at, shown.end(), uplift) != shown.end();
                }, "\"how fast\" shows the groups of a new map in another order"));
    search_help("zzz", expect([this, &shown] {
                    return shown.empty() && drawn("help/nothing") && !drawn("help/Looking");
                }, "\"zzz\" found something, or the panel does not say that nothing is found"));
    search_help("", expect([this, &state, &shown] {
                    for (const char* topic : {"Keys and mouse", "Running", "Looking", "Processes",
                                              "A new map", "Worlds"}) {
                        if (!drawn((std::string("help/") + topic).c_str())) {
                            return false;
                        }
                    }
                    const float keys = state.places.now.at("help/Keys and mouse").max.y;
                    const float next = state.places.now.at("help/Running").min.y;
                    const float rows = static_cast<float>(lm::key_help().size());
                    return shown.empty() && next - keys > rows * ImGui::GetTextLineHeight();
                }, "without a search a topic is missing, the keys are not first and open, or another "
                   "topic is open"));
    return go_on(1, "the searches");
}

Smoke::Verdict Smoke::check_help_topics() {
    ControlsState& state = controls();
    if (phase_ != 0) {
        state.open_panel = Panel::none;
        return pass("Looking opened, stayed open and closed; so did the keys");
    }
    const lm::SettingHelp* north = lm::find_setting_help("view", "north up");
    const auto looking = [&state, north](bool open, const char* otherwise) {
        return expect([&state, north, open] {
            return contains(state.help.shown, north) == open;
        }, otherwise);
    };
    // Whether the first topic stands right below the keys' line.
    const auto keys_closed = [this] {
        const Places& places = controls().places;
        return places.now.at("help/Running").min.y - places.now.at("help/Keys and mouse").max.y <
               ImGui::GetTextLineHeight();
    };
    state.open_panel = Panel::help;
    click_then("help/Keys and mouse", expect(keys_closed, "a click did not close the keys"));
    click_then("help/Looking", looking(true, "a click did not open the topic"));
    queue_frames(3);
    queue_frame(looking(true, "the topic did not stay open"));
    click_then("help/Looking", looking(false, "a second click did not close the topic"));
    click_then("help/Keys and mouse", expect([keys_closed] { return !keys_closed(); },
                                             "a second click did not open the keys again"));
    return go_on(1, "the clicks");
}

// A line for each key of lm::key_help(), in any order. before makes what the key changes not so
// yet; changed says that the key has acted.
std::vector<Smoke::KeyLine> Smoke::key_lines() {
    ControlsState& state = controls();
    const auto key = [this](SDL_Keycode code, SDL_Scancode scancode,
                            SDL_Keymod mod = SDL_KMOD_NONE) {
        return [this, code, scancode, mod] { press(code, scancode, {}, mod); };
    };
    const auto view = [this](ViewMode mode) {
        switch_view(views(), mode, controls().map, f_->map, f_->size.viewport);
    };
    const auto count = [this](const std::string& folder, const char* extension) {
        return [this, &folder, extension] { counted_files_ = count_files(folder, extension); };
    };
    const auto one_more = [this](const std::string& folder, const char* extension) {
        return [this, &folder, extension] {
            return count_files(folder, extension) == counted_files_ + 1;
        };
    };
    return {
        {"Space", {}, key(SDLK_SPACE, SDL_SCANCODE_SPACE),
         [&state] { return state.run.status.playing; }},
        {". (full stop)", {}, [this] { type('.', {}); },
         [this] { return shown_steps() == baseline_steps_ + 1; }},
        {"+ and -", [&state] { state.run.pace_yr_per_s = 5000.0; },
         [this, &state] {
             type('+', expect([&state] { return state.run.pace_yr_per_s == 10000.0; },
                              "+ did not make the pace one place faster"));
             type('-', {});
             type('-', {});
         },
         [&state] { return state.run.pace_yr_per_s == 2000.0; }},
        {"V", [view] { view(ViewMode::map_2d); }, key(SDLK_V, SDL_SCANCODE_V),
         [this] { return views().mode == ViewMode::terrain_3d; }},
        {"N",
         [this, view] {
             view(ViewMode::terrain_3d);
             views().camera.azimuth_deg = 40.0;
         },
         key(SDLK_N, SDL_SCANCODE_N), [this] { return views().camera.azimuth_deg == 0.0; }},
        {"Home",
         [this, view] {
             view(ViewMode::map_2d);
             lm::pan_by_pixels(views().flat, 50.0, 0.0);
         },
         key(SDLK_HOME, SDL_SCANCODE_HOME), [this] { return whole_map_shown(ViewMode::map_2d); }},
        {"F", {}, key(SDLK_F, SDL_SCANCODE_F),
         [this] { return views().flight.phase == FlightPhase::choosing; }},
        {"1 and 2",
         [this, &state] {
             toggle_flight_choice(state, views());
             views().flight.chosen = &lm::jet_plane;
         },
         [this] {
             type('1', expect([this] { return views().flight.chosen == &lm::small_plane; },
                              "1 did not choose the small plane"));
             type('2', expect([this] { return views().flight.chosen == &lm::jet_plane; },
                              "2 did not choose the jet"));
             type('1', {});
         },
         [this] { return views().flight.chosen == &lm::small_plane; }},
        {"Ctrl+S", count(state.worlds_dir, ".lmsnap"),
         key(SDLK_S, SDL_SCANCODE_S, SDL_KMOD_CTRL), one_more(state.worlds_dir, ".lmsnap")},
        {"F12", count(state.screenshot_dir, ".png"), key(SDLK_F12, SDL_SCANCODE_F12),
         one_more(state.screenshot_dir, ".png")},
        {"F1", {}, key(SDLK_F1, SDL_SCANCODE_F1),
         [&state] { return state.open_panel == Panel::help; }},
        {"F3", [&state] { state.show_numbers = false; }, key(SDLK_F3, SDL_SCANCODE_F3),
         [&state] { return state.show_numbers; }},
        {"H", {}, key(SDLK_H, SDL_SCANCODE_H), [&state] { return state.hidden; }},
        {"Esc", [&state] { state.open_panel = Panel::help; },
         key(SDLK_ESCAPE, SDL_SCANCODE_ESCAPE),
         [&state] { return state.open_panel == Panel::none; }},
    };
}

// Phase 0 readies a key, 1 presses it and 2 waits for what it does.
Smoke::Verdict Smoke::check_every_key() {
    ControlsState& state = controls();
    const std::span<const lm::KeyHelp> listed = lm::key_help();
    while (key_row_ < listed.size() && listed[key_row_].mouse) {
        ++key_row_;
    }
    if (key_row_ == listed.size()) {
        return pass(std::to_string(keys_pressed_) + " keys of the list");
    }
    const std::string name(listed[key_row_].keys);
    const std::vector<KeyLine> lines = key_lines();
    const auto line = std::ranges::find(lines, name, &KeyLine::keys);
    if (line == lines.end()) {
        return fail("the check has no line for the key " + name);
    }
    switch (phase_) {
        case 0:
            pause_run(state);
            show_page(state, Page::none);
            close_message(state);
            state.open_panel = Panel::none;
            state.hidden = false;
            state.pin.reset();
            give_up_start(state, views());
            if (line->before) {
                line->before();
            }
            return go_on(1, "a frame before " + name);
        case 1:
            if (!state.run.status.idle || shown_steps() != state.run.status.steps) {
                return wait("the run to stop before " + name);
            }
            baseline_steps_ = shown_steps();
            if (line->changed()) {
                return fail("what " + name + " does is so before it; the script is void");
            }
            line->press();
            counted_from_ = std::chrono::steady_clock::now();
            return go_on(2, name);
        default:
            if (!line->changed()) {
                return lm::seconds_since(counted_from_) > key_timeout_s
                           ? fail(name + " did not do what the list says")
                           : wait("what " + name + " does");
            }
            ++key_row_;
            ++keys_pressed_;
            return go_on(0, "the next key");
    }
}
