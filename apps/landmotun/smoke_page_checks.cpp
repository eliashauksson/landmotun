#include "smoke.hpp"

#include <algorithm>
#include <array>
#include <limits>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <imgui_internal.h>  // ScrollbarX

#include "message_box.hpp"
#include "new_map_page.hpp"
#include "run_controls.hpp"
#include "session/new_map_settings.hpp"

// The smoke run's checks of the New map page. They leave a world of 64 x 64 cells.

namespace {

constexpr const char* width_field = "page/map.width_m";
constexpr const char* width_slider = "page/map.width_m/slider";
constexpr const char* all_closed = "At least one edge has to let water leave.";

ImRect rect(const Box& box) { return {box.min, box.max}; }

// The names of every setting on the page with "more settings" open.
std::vector<std::string> page_settings() {
    std::vector<std::string> names;
    for (const auto numbers : {lm::new_map_main_numbers(), lm::new_map_more_numbers()}) {
        for (const lm::NumberSetting& setting : numbers) {
            names.push_back("page/" + std::string(setting.section) + "." +
                            std::string(setting.key));
        }
    }
    for (const lm::WholeSetting& setting : lm::new_map_whole_numbers()) {
        names.push_back("page/" + std::string(setting.section) + "." + std::string(setting.key));
    }
    for (const lm::EdgeSetting& edge : lm::new_map_edges()) {
        names.push_back("page/edge/" + std::string(edge.key));
    }
    return names;
}

bool same_picture(const lm::MapPreview& a, const lm::MapPreview& b) { return a.rgb == b.rgb; }

}  // namespace

void Smoke::click_new_map(Seen after) {
    click_control("world button");
    click_control("worlds/new map", std::move(after));
    queue_frame();  // both pages have a "page/close"; the next click is for the new one's
}

// Opened while a run plays, with a card pinned.
Smoke::Verdict Smoke::check_page_keeps_world() {
    ControlsState& state = controls();
    switch (phase_) {
        case 0:
            pin_middle();
            state.show_numbers = false;
            kept_settings_ = state.settings;
            baseline_steps_ = shown_steps();
            start_run(state);
            return go_on(1, "the run to play");
        case 1:
            if (!state.run.status.playing || shown_steps() == baseline_steps_) {
                return wait("a step of the run");
            }
            click_new_map();
            queue_frame(expect(
                [&state] {
                    return state.places.now.contains("page") &&
                           std::ranges::all_of(state.places.now, [](const auto& place) {
                               return place.first.starts_with("page");
                           });
                },
                "the page is not open, or something else is drawn too"));
            return go_on(2, "the click on New map");
        case 2:
            if (!settled()) {
                return wait("the run to stop");
            }
            saved_world_ = state.map.world;
            baseline_steps_ = shown_steps();
            enter_number("page/terrain.relief_m", "2000", expect([&state] {
                             return state.new_map.config.terrain.relief_m == 2000.0;
                         }, "the number typed was not taken"));
            close_message(state);  // Esc would close that first
            press(SDLK_ESCAPE, SDL_SCANCODE_ESCAPE, expect([&state] {
                      return state.open_page == Page::none && state.pin.has_value();
                  }, "Esc did not close the page alone"));
            queue_frame();
            return go_on(3, "the events");
        default:
            if (!drawn("bar") || !drawn("card") || drawn("page")) {
                return fail("the bar and the card are not back");
            }
            state.pin.reset();
            if (const auto changed = world_or_settings_changed()) {
                return fail(*changed);
            }
            return pass("the same world, steps and settings");
    }
}

std::optional<std::string> Smoke::world_or_settings_changed() const {
    if (const auto part = lm::world_difference(saved_world_, controls().map.world)) {
        return "the world changed: " + *part;
    }
    if (!settled() || shown_steps() != baseline_steps_ || controls().settings != kept_settings_) {
        return "the steps or the settings changed";
    }
    return std::nullopt;
}

// With a card pinned. Its keys do nothing but F1 and Esc, which closes the message, the help and
// then the page.
Smoke::Verdict Smoke::check_page_keys() {
    ControlsState& state = controls();
    if (phase_ == 0) {
        pin_middle();
        state.show_numbers = false;
        kept_settings_ = state.settings;
        saved_world_ = state.map.world;
        baseline_steps_ = shown_steps();
        counted_files_ = count_files(state.screenshot_dir, ".png");
        open_new_map(state);
        for (const auto& [key, scancode] :
             {std::pair{SDLK_V, SDL_SCANCODE_V}, std::pair{SDLK_H, SDL_SCANCODE_H},
              std::pair{SDLK_F3, SDL_SCANCODE_F3}, std::pair{SDLK_F12, SDL_SCANCODE_F12}}) {
            press(key, scancode);
        }
        type('.', {});
        press(SDLK_F1, SDL_SCANCODE_F1);
        queue_frame(expect(
            [this, &state] {
                return views().mode == ViewMode::map_2d && !state.hidden && !state.show_numbers &&
                       !state.run.status.playing &&
                       count_files(state.screenshot_dir, ".png") == counted_files_ &&
                       drawn("page") && drawn("help");
            },
            "a key other than Esc and F1 acted, or F1 did not open the help"));
        return go_on(1, "the events");
    }
    if (phase_ == 1) {
        show_expected_error();
        const auto left = [&state](bool message, bool help, bool page, const char* which) {
            return expect(
                [&state, message, help, page] {
                    return message_shown(state) == message &&
                           (state.open_panel == Panel::help) == help &&
                           (state.open_page == Page::new_map) == page && state.pin.has_value();
                },
                std::string("the ") + which + " Esc closed too little or too much");
        };
        press(SDLK_ESCAPE, SDL_SCANCODE_ESCAPE, left(false, true, true, "first"));
        press(SDLK_ESCAPE, SDL_SCANCODE_ESCAPE, left(false, false, true, "second"));
        press(SDLK_ESCAPE, SDL_SCANCODE_ESCAPE, left(false, false, false, "third"));
        return go_on(2, "the key events");
    }
    end_expected_error();
    state.pin.reset();
    if (const auto changed = world_or_settings_changed()) {
        return fail(*changed);
    }
    return pass("F1 and Esc act; V, H, F3, F12 and the full stop do not");
}

Smoke::Verdict Smoke::check_preview_follows() {
    ControlsState& state = controls();
    if (phase_ == 0) {
        open_new_map(state);
        return go_on(1, "the page");
    }
    if (phase_ == 1) {
        if (!state.new_map.shown || !drawn("page/picture")) {
            return wait("the preview");
        }
        kept_preview_ = *state.new_map.shown;
        // A seed that "new seed" cannot give.
        enter_number("page/terrain.seed", "4242424", expect([this, &state] {
                         const lm::MapPreview& shown = *state.new_map.shown;
                         return state.new_map.config.terrain.seed == 4242424 &&
                                !same_picture(shown, kept_preview_) &&
                                shown.highest_m != kept_preview_.highest_m;
                     }, "another seed typed in did not change the preview"));
        click_control("page/new seed", expect([&state] {
                          const std::uint64_t seed = state.new_map.config.terrain.seed;
                          return seed >= 1 && seed <= 999'999;
                      }, "\"new seed\" gave none from 1 to 999,999"));
        return go_on(2, "the events");
    }
    show_page(state, Page::none);
    return pass("highest " + num(kept_preview_.highest_m) + " m, then another land");
}

Smoke::Verdict Smoke::check_page_edges() {
    ControlsState& state = controls();
    if (phase_ == 0) {
        open_new_map(state);
        state.new_map.config.boundary = {lm::EdgeKind::outlet, lm::EdgeKind::outlet,
                                         lm::EdgeKind::outlet, lm::EdgeKind::outlet};
        const auto may_create = [&state](bool may, const char* otherwise) {
            return expect(
                [&state, may] {
                    return state.new_map.can_create == may &&
                           (state.new_map.foot == all_closed) != may;
                },
                otherwise);
        };
        click_control("page/edge/west", may_create(true, "one closed edge stops Create"));
        click_control("page/edge/east");
        click_control("page/edge/south");
        click_control("page/edge/north",
                      may_create(false, "four closed edges do not stop Create, or not say why"));
        click_control("page/create", expect([&state] {
                          return state.open_page == Page::new_map && !state.run.status.busy;
                      }, "Create acted while it is off"));
        click_control("page/edge/west", may_create(true, "an open edge does not allow Create"));
        return go_on(1, "the clicks");
    }
    const lm::BoundaryConfig wanted{lm::EdgeKind::outlet, lm::EdgeKind::closed,
                                    lm::EdgeKind::closed, lm::EdgeKind::closed};
    if (state.new_map.config.boundary != wanted) {
        return fail("the clicks changed other edges than their own");
    }
    show_page(state, Page::none);
    return pass("\"" + std::string(all_closed) + "\"");
}

Smoke::Verdict Smoke::check_page_refused() {
    ControlsState& state = controls();
    NewMapPage& page = state.new_map;
    switch (phase_) {
        case 0:
            open_new_map(state);
            return go_on(1, "the page");
        case 1:
            if (!page.shown || !page.can_create) {
                return wait("the preview");
            }
            kept_preview_ = *page.shown;
            enter_number(width_field, "0", {});
            queue_frame(expect(
                [this, &page] {
                    return drawn("page/map.width_m/problem") && !page.can_create &&
                           page.foot == "map width: must be greater than 0" &&
                           same_picture(*page.shown, kept_preview_);
                },
                "a width of 0 is taken, gives no reason or leaves Create on"));
            // A refused number cannot be hidden.
            click_control("page/more");
            enter_number("page/map.nx", "1", {});
            click_control("page/more", expect([&page] { return page.more; },
                                              "\"fewer settings\" hides a refused number"));
            enter_number("page/map.nx", "128", {});
            click_control("page/more", expect([&page] { return !page.more; },
                                              "\"fewer settings\" stays off"));
            aim_at(width_slider);  // the move below begins where this ends
            return go_on(2, "the events");
        case 2: {
            const Box& slider = state.places.now.at(width_slider);
            queue(button_step(SDL_BUTTON_LEFT, true));
            // From its middle past its left end.
            queue(move_by(0.75f * (slider.min.x - slider.max.x), 0.0f, expect([this, &page] {
                              return page.config.map.width_m == 1000.0 &&
                                     !same_picture(*page.shown, kept_preview_);
                          }, "the preview does not follow the slider while it is dragged")));
            queue(button_step(SDL_BUTTON_LEFT, false));
            queue_frame(expect(
                [this, &page] {
                    return page.config.map.width_m == 1000.0 && page.can_create &&
                           !drawn("page/map.width_m/problem") &&
                           page.fields.at("map.width_m").typed == "1";
                },
                "the slider's left end is not 1 km, or the refusal stayed"));
            return go_on(3, "the drag");
        }
        default:
            show_page(state, Page::none);
            return pass("a width of 0 refused, then 1 km from the slider");
    }
}

// Esc right after the click that opens the page over a pinned card; detail, default values, Back
// and x.
Smoke::Verdict Smoke::check_page_buttons() {
    ControlsState& state = controls();
    NewMapPage& page = state.new_map;
    if (phase_ == 0) {
        kept_settings_ = state.settings;
        pin_middle();
        state.show_numbers = false;
        click_new_map();
        press(SDLK_ESCAPE, SDL_SCANCODE_ESCAPE, expect([&state] {
                  return state.open_page == Page::none && state.pin.has_value();
              }, "Esc after the click on New map closed the card, not the page"));
        click_new_map();
        for (const int cells : {256, 512, 1024, 2048}) {
            click_control(("page/cells/" + std::to_string(cells)).c_str(), expect([&page, cells] {
                              return page.config.map.nx == cells && page.config.map.ny == cells;
                          }, "the button " + std::to_string(cells) +
                                 " gives another number of cells"));
        }
        click_control("page/defaults", expect([&state, &page] {
                          return page.config == lm::with_new_map(page.config, state.defaults);
                      }, "\"default values\" leaves other values"));
        click_control("page/back", expect([&state] { return state.open_page == Page::none; },
                                          "Back did not close the page"));
        click_new_map(expect([this, &state, &page] {
            return state.open_page == Page::new_map && page.config == kept_settings_;
        }, "the page does not begin with the world's settings"));
        click_control("page/close", expect([&state] { return state.open_page == Page::none; },
                                           "x did not close the page"));
        return go_on(1, "the clicks");
    }
    if (phase_ == 1) {
        if (state.settings != kept_settings_) {
            return fail("a button other than Create changed the settings");
        }
        state.pin.reset();
        open_new_map(state);
        page.config.map.nx = 1000;
        page.config.map.ny = 3;
        click_control("page/cells/256");
        click_control("page/cells/1024", expect(
            [&page] { return page.config.map.nx == 1024 && page.config.map.ny == 3; },
            "the shape of the map changes from button to button"));
        return go_on(2, "the clicks");
    }
    show_page(state, Page::none);
    return pass("Esc at once, four details, default values, Back and x");
}

// A map so narrow that its cells have no width, which no check of the settings refuses, and a
// process value that the page does not show but Create would use.
Smoke::Verdict Smoke::check_page_cannot_create() {
    ControlsState& state = controls();
    NewMapPage& page = state.new_map;
    switch (phase_) {
        case 0:
            kept_settings_ = state.settings;
            open_new_map(state);
            return go_on(1, "the page");
        case 1: {
            if (!drawn("page/picture")) {
                return wait("the preview");
            }
            const ImVec2 size = rect(state.places.now.at("page/picture")).GetSize();
            page.config.map.width_m = std::numeric_limits<double>::denorm_min();
            page.config.map.ny = page.config.map.nx / 4;
            queue_frame(expect(
                [&page] {
                    return !page.can_create &&
                           page.foot.starts_with("Drawing the preview failed");
                },
                "a map that cannot be made does not stop Create, or not say why"));
            queue_frame(expect(
                [&state, size] {
                    const ImVec2 now = rect(state.places.now.at("page/picture")).GetSize();
                    return now.x == size.x && now.y == size.y;
                },
                "the last good preview has the shape of the map that cannot be made"));
            return go_on(2, "the page");
        }
        case 2:
            open_new_map(state);
            state.settings.erosion.k = -1.0;
            queue_frame(expect(
                [&page] {
                    return !page.can_create && page.foot.starts_with("cut rock must be");
                },
                "a process value that is not allowed does not stop Create"));
            return go_on(3, "the page");
        default:
            state.settings = kept_settings_;
            show_page(state, Page::none);
            return pass("a map without a width, and cut rock below 0");
    }
}

Smoke::Verdict Smoke::check_page_create() {
    ControlsState& state = controls();
    if (phase_ == 0) {
        set_name("page");
        save_world(state);
        if (!world_saved(state)) {
            return fail("the world does not count as saved after Save");
        }
        kept_value_ = std::exchange(state.settings.erosion.k, 2e-5);
        return go_on(1, "the buttons, which move as Processes says \"1 changed\"");
    }
    if (phase_ == 1) {
        click_new_map();
        click_control("page/more");
        enter_number("page/terrain.seed", "7", {});
        enter_number("page/map.nx", "64", {});
        enter_number("page/map.ny", "64", {});
        click_control("page/create", expect([&state] { return state.open_page == Page::none; },
                                            "Create did not close the page"));
        return go_on(2, "the events");
    }
    // The step count is the old world's until the next poll.
    if (state.map.elevation.nx() != 64 || state.run.status.steps != 0) {
        return wait("the new map");
    }
    if (state.map.elevation.ny() != 64 || state.settings.terrain.seed != 7 ||
        state.map.config_text.find("\nseed = 7\n") == std::string::npos) {
        return fail("the map is not of 64 x 64 cells and seed 7");
    }
    if (state.settings.erosion.k != 2e-5 || !run_has("k", 2e-5)) {
        return fail("a changed process value did not stay");
    }
    if (world_saved(state)) {
        return fail("the new map counts as saved, as the one before it was");
    }
    state.settings.erosion.k = kept_value_;
    return pass("64 x 64 cells of seed 7, with the processes as they were");
}

std::optional<Smoke::Verdict> Smoke::foot_warns(bool warns, const char* when) {
    if (still_frames_++ == 0) {
        return wait("a frame of the page");
    }
    still_frames_ = 0;
    const std::string& foot = controls().new_map.foot;
    if (foot.starts_with("Create replaces your unsaved world.") == warns) {
        return std::nullopt;
    }
    return fail(std::string(when) + " the foot says \"" + foot + "\"");
}

// What each phase of the check below does to the world, whose loss the foot then warns of or not.
std::optional<std::string> Smoke::change_world_under_page() {
    ControlsState& state = controls();
    switch (phase_) {
        case 1:
        case 4:
            one_more_step();
            break;
        case 2:
            save_world(state);
            break;
        case 5:
            expects_error_ = true;
            state.worlds_dir = world_path("page").string();
            save_world(state);
            state.worlds_dir = worlds_folder().string();
            if (!state.status_is_error) {
                return "a file was taken as the folder to save to";
            }
            break;
        case 6:
            end_expected_error();
            state.snapshot_path = world_path("page").string();
            state.new_map.config.terrain.seed = 99;
            load_action(state);
            click_control("worlds/don't save");
            break;
        default: break;
    }
    return std::nullopt;
}

// With the page open all the time, on the new world of the check before.
Smoke::Verdict Smoke::check_page_not_saved() {
    ControlsState& state = controls();
    if (phase_ == 0) {
        // The worker's first step is done, and its picture is not here yet.
        const std::int64_t steps = std::exchange(state.run.status.steps, 1);
        const bool lost = world_would_be_lost(state);
        state.run.status.steps = steps;
        if (!lost) {
            return fail("a first step whose picture is not here yet does not count");
        }
        open_new_map(state);
        still_frames_ = 0;
        phase_ = 1;
    }
    // Every second phase waits for what the one before began.
    const bool step_due = phase_ == 2 || phase_ == 5;
    if (step_due && !step_done()) {
        return wait("a step");
    }
    if (phase_ == 7 && (state.run.status.busy || state.run.last)) {
        return wait("the saved world");
    }
    struct Case {
        bool warns;
        const char* when;
    };
    constexpr std::array<Case, 7> cases{{{false, "at 0 yr"},
                                         {true, "after a step"},
                                         {false, "after Save"},
                                         {false, "a frame after Save"},
                                         {true, "after one more step"},
                                         {true, "after a save that failed"},
                                         {false, "after Load"}}};
    const Case& now = cases.at(static_cast<std::size_t>(phase_ - 1));
    if (const auto verdict = foot_warns(now.warns, now.when)) {
        return *verdict;
    }
    if (phase_ == 7) {
        if (state.new_map.config != state.settings) {
            return fail("after Load the page has the settings of the world before");
        }
        show_page(state, Page::none);
        return pass("warns after a step and after a failed save, not after Save and Load");
    }
    if (const auto wrong = change_world_under_page()) {
        return fail(*wrong);
    }
    return go_on(phase_ + 1, "the page");
}

Smoke::Verdict Smoke::check_page_fits() {
    ControlsState& state = controls();
    if (phase_ == 0) {
        begin_sizes();
        open_new_map(state);
        state.new_map.more = true;
        state.open_panel = Panel::help;
        phase_ = 1;
    }
    const bool slim = window_size_ == window_size_count();  // narrower than the settings
    const ImVec2 size = slim ? ImVec2(400.0f, 800.0f) : check_size(window_size_);
    if (const std::optional<Verdict> waiting = settle_at(size)) {
        return *waiting;
    }
    if (slim) {
        const auto& windows = ImGui::GetCurrentContext()->Windows;
        const bool scrolls = std::ranges::any_of(windows, [](const ImGuiWindow* window) {
            return std::string_view(window->Name).starts_with("page/settings") &&
                   window->ScrollbarX;
        });
        if (!scrolls) {
            return fail("the numbers cannot be reached at " + size_text(size));
        }
        ++window_size_;
        return wait("the first size");
    }
    if (window_size_ > window_size_count()) {
        end_expected_error();
        state.open_panel = Panel::none;
        show_page(state, Page::none);
        return pass("at three sizes, with all settings, the help and a message; it scrolls "
                    "sideways at 400 x 800");
    }
    if (const auto problem = crowded(std::array{"page/header", "page/settings", "page/preview",
                                                "page/foot"})) {
        return fail(*problem);
    }
    if (const auto problem = crowded(std::array{"page/header", "page/foot", "message"})) {
        return fail(*problem);
    }
    if (const auto problem = crowded(std::array{"page/header", "page/foot", "help"})) {
        return fail(*problem);
    }
    if (state.places.now.at("message").max.y > state.places.now.at("page/foot").min.y) {
        return fail("the message stands below the foot at " + size_text(size));
    }
    for (const std::string& name : page_settings()) {
        if (!drawn(name.c_str())) {
            return fail("no \"" + name + "\"");
        }
    }
    ++window_size_;
    return wait("the next size");
}
