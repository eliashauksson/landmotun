#include "smoke.hpp"

#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <limits>
#include <string>
#include <string_view>
#include <utility>

#include <imgui_internal.h>  // ScrollMax

#include "io/snapshot.hpp"
#include "message_box.hpp"
#include "page.hpp"
#include "replace_world.hpp"
#include "run_controls.hpp"
#include "worlds_page.hpp"

// The smoke run's checks of the page of worlds and of the question before a world is replaced.
// They begin and leave with a small world.

namespace {

namespace fs = std::filesystem;

constexpr float any_width = std::numeric_limits<float>::max();
constexpr std::size_t many_worlds = 40;

std::string tile_of(const fs::path& world) { return "worlds/tile/" + world.string(); }

// What the world's button and the page's header say.
std::string title(const ControlsState& state) {
    std::string text;
    for (const ColouredText& part : world_title(state, any_width)) {
        text += part.text;
    }
    return text;
}

}  // namespace

fs::path Smoke::world_path(const std::string& name) const {
    return worlds_folder() / (name + ".lmsnap");
}

void Smoke::type_name(const char* name) {
    click_control("worlds/name");
    press(SDLK_A, SDL_SCANCODE_A, {}, SDL_KMOD_CTRL);
    queue(text_step(name, {}));
}

void Smoke::set_name(const char* name) {
    controls().worlds.name = name;
    controls().worlds.typed = true;
}

void Smoke::one_more_step() {
    baseline_steps_ = shown_steps() + 1;
    step_action(controls());
}

bool Smoke::step_done() const { return settled() && shown_steps() == baseline_steps_; }

std::optional<Smoke::Verdict> Smoke::after_a_step() {
    if (phase_ == 0) {
        one_more_step();
        phase_ = 1;
    }
    if (phase_ == 1) {
        if (!step_done()) {
            return wait("a step");
        }
        saved_world_ = controls().map.world;
    }
    return std::nullopt;
}

// Whether the world on screen is still that of after_a_step, not saved.
bool Smoke::world_kept() const {
    return shown_steps() == baseline_steps_ && !f_->controls.run.status.busy &&
           world_would_be_lost(f_->controls) &&
           !lm::world_difference(saved_world_, f_->controls.map.world);
}

// The same picture of the land, in a file of its own, by F12 on the land, by F12 in the page's name
// field and by its button; the export; and Enter in the path field.
void Smoke::use_page_buttons() {
    ControlsState& state = controls();
    counted_files_ = count_files(state.screenshot_dir, ".png");
    const auto pictures = [this, &state](std::size_t count) {
        return [this, &state, count]() -> std::optional<std::string> {
            screenshots_.push_back(last_screenshot());
            if (screenshots_.back().empty() ||
                count_files(state.screenshot_dir, ".png") != counted_files_ + count) {
                return "no picture was taken: " + state.status;
            }
            return screenshots_.size() == count && screenshots_.back() == screenshots_.front()
                       ? std::nullopt
                       : std::optional<std::string>("the page's picture is not that of the land");
        };
    };
    press(SDLK_F12, SDL_SCANCODE_F12, pictures(1));
    click_control("world button");
    click_control("worlds/name");
    press(SDLK_F12, SDL_SCANCODE_F12, pictures(2));
    click_control("worlds/picture", pictures(3));
    click_control("worlds/export", expect(
        [&state] {
            return is_file(fs::path(state.export_dir) / "found" / "ground.pgm");
        },
        "\"Export heights\" wrote no heights under the saved world's name"));
    click_control("worlds/path", [this, &state] {
        replace_path(state.snapshot_path, world_path("found").string(), state.snapshot_field);
        return std::optional<std::string>();
    });
    click_control("worlds/path");
    press(SDLK_RETURN, SDL_SCANCODE_RETURN,
          expect([&state] { return state.status.starts_with("opening "); },
                 "Enter in the path field did not open the file"));
}

Smoke::Verdict Smoke::check_world_saved() {
    ControlsState& state = controls();
    if (const std::optional<Verdict> waiting = after_a_step()) {
        return *waiting;
    }
    if (phase_ == 1) {
        const std::string before = title(state);
        if (before != "seed " + std::to_string(state.map.world.seed) + ", not saved") {
            return fail("after a step the button says \"" + before + "\"");
        }
        queue_frame();  // a group that has changed its width stands right a frame later
        queue_frame([this, &state] {
            kept_corner_ = state.places.now.at("world button").min;
            return std::optional<std::string>();
        });
        click_control("world button");
        type_name("found");
        click_control("worlds/save", expect([&state] { return world_saved(state); },
                                            "Save did not save the world"));
        queue_frame(expect(
            [this, &state] {
                // A picture that cannot be read is dropped when its tile is drawn.
                const lm::WorldFile& first = state.worlds.worlds.front();
                return is_file(world_path("found")) && is_file(worlds_folder() / "found.png") &&
                       drawn(tile_of(world_path("found")).c_str()) && first.name == "found" &&
                       first.has_picture;
            },
            "no file, no picture that can be read, or no tile at the front"));
        click_control("page/close");
        queue_frame();
        queue_frame(expect([this] { return drawn("world button") && !drawn("page"); },
                           "the page did not close"));
        phase_ = 2;
        return wait("the events");
    }
    if (phase_ == 2) {
        if (title(state) != "found") {
            return fail("the button says \"" + title(state) + "\"");
        }
        if (state.places.now.at("world button").min.x != kept_corner_.x) {
            return fail("the button is wider or narrower with another text");
        }
        screenshots_.clear();
        use_page_buttons();
        phase_ = 3;
        return wait("the events");
    }
    if (state.run.status.busy || state.run.last || state.open_page != Page::none) {
        return wait("the file opened with Enter, and the page to close");
    }
    return pass("its picture, tile and name; the page's own picture, export and Enter");
}

Smoke::Verdict Smoke::check_world_never_over() {
    ControlsState& state = controls();
    const auto save_as_twice = [this, &state] {
        set_name("twice");
        save_world(state);
        return world_saved(state);
    };
    if (phase_ == 0) {
        if (!save_as_twice()) {
            return fail(state.status);
        }
        kept_text_ = file_bytes(world_path("twice"));
    }
    if (const std::optional<Verdict> waiting = after_a_step()) {
        return *waiting;
    }
    if (!save_as_twice() || state.world_name != "twice-2") {
        return fail("the second save made \"" + state.world_name + "\"");
    }
    if (file_bytes(world_path("twice")) != kept_text_) {
        return fail("the second save changed the first file");
    }
    if (const std::string second = file_bytes(world_path("twice-2"));
        second.empty() || second == kept_text_) {
        return fail("the second file is missing or the first one's copy");
    }
    return pass("twice.lmsnap unchanged, twice-2.lmsnap beside it");
}

Smoke::Verdict Smoke::check_world_save_key() {
    ControlsState& state = controls();
    const auto save_key = [this](Seen seen) {
        press(SDLK_S, SDL_SCANCODE_S, std::move(seen), SDL_KMOD_CTRL);
    };
    if (const std::optional<Verdict> waiting = after_a_step()) {
        return *waiting;
    }
    switch (phase_) {
        case 1:
            kept_text_ = name_to_save(state);
            save_key(expect(
                [this, &state] {
                    return world_saved(state) && state.open_page == Page::none &&
                           state.world_name == kept_text_ && message_shown(state) &&
                           state.status.find(world_path(kept_text_).string()) !=
                               std::string::npos;
                },
                "Ctrl+S did not save the world, or did not say where"));
            click_control("world button");
            type_name("typed here");
            save_key(expect([&state] { return state.world_name == "typed here"; },
                            "Ctrl+S in the name's field did not save under what is typed"));
            phase_ = 2;
            return wait("the keys");
        case 2:
            show_page(state, Page::none);
            counted_files_ = count_files(state.worlds_dir, ".lmsnap");
            set_name("a/b");
            expects_error_ = true;
            save_key(expect(
                [this, &state] {
                    return state.status == "Save failed: a name cannot have a / in it" &&
                           count_files(state.worlds_dir, ".lmsnap") == counted_files_ &&
                           state.world_name == "typed here";
                },
                "a name with a / was taken, or the message does not say why not"));
            phase_ = 3;
            return wait("the key");
        default:
            end_expected_error();
            state.worlds.typed = false;
            return pass("without the page, in the name's field, and refused for \"a/b\"");
    }
}

// What replaces a saved world while a step is in progress waits for it: that step's world is
// not saved. Nothing if it does.
std::optional<std::string> Smoke::replaced_too_early() {
    ControlsState& state = controls();
    bool replaced = false;
    state.run.status.idle = false;
    replace_world(state, [&replaced] { replaced = true; });
    const bool early = replaced;
    state.run.status.idle = true;
    go_on_when_settled(state);
    show_page(state, Page::none);
    if (early) {
        return "a world is replaced while its step is not finished";
    }
    return replaced ? std::nullopt
                    : std::optional<std::string>("a saved world is not replaced at once");
}

// The page is open, and the world was stepped: a click on the tile asks. Cancel keeps all.
void Smoke::ask_and_cancel(const std::string& tile) {
    ControlsState& state = controls();
    click_control(tile.c_str());
    queue_frame(expect(
        [this, &state] {
            return drawn("worlds/question") && world_kept() &&
                   state.question.text.ends_with(
                       " yr of seed " + std::to_string(state.map.world.seed) +
                       " are not saved.");
        },
        "a click on a tile replaced the world or did not ask"));
    click_control("worlds/cancel", expect(
        [this, &state] {
            return !state.question.waiting && state.open_page == Page::worlds && world_kept();
        },
        "Cancel did not keep the world and the page"));
}

// The world was stepped, and no page is open.
void Smoke::pick_and_escape() {
    ControlsState& state = controls();
    pick_file(world_path("twice").string());
    queue_frame();
    queue_frame(expect([this] { return drawn("worlds/question") && world_kept(); },
                       "a file picked in the dialog replaced the world or did not ask"));
    press(SDLK_ESCAPE, SDL_SCANCODE_ESCAPE, expect([&state] {
              return !state.question.waiting && state.open_page == Page::worlds;
          }, "Esc did not take back the question alone"));
    press(SDLK_ESCAPE, SDL_SCANCODE_ESCAPE, expect([this, &state] {
              return state.open_page == Page::none && world_kept();
          }, "a second Esc did not close the page"));
}

// "Save first" while the last step has no picture, as after one that failed: what is saved is the
// step before it, so the question stays.
void Smoke::save_behind(const std::string& tile) {
    ControlsState& state = controls();
    click_control(tile.c_str(), [&state] {
        --state.run.last->steps;
        return std::optional<std::string>();
    });
    click_control("worlds/save first");
    queue_frame(expect(
        [this, &state] {
            const bool asks = is_file(world_path(kept_text_)) && drawn("worlds/question") &&
                              !state.run.status.busy && world_would_be_lost(state);
            ++state.run.last->steps;
            return asks;
        },
        "\"Save first\" replaced a world whose last step was not saved"));
}

// Three rounds, each of which begins with a step, so that there is something to lose.
Smoke::Verdict Smoke::check_world_asked() {
    ControlsState& state = controls();
    const std::string tile = tile_of(world_path("found"));
    if (phase_ == 0 && asked_round_ == 0) {
        if (const auto wrong = replaced_too_early()) {
            return fail(*wrong);
        }
    }
    if (const std::optional<Verdict> waiting = after_a_step()) {
        return *waiting;
    }
    if (phase_ == 1) {
        phase_ = 2;
        if (asked_round_ == 2) {
            pick_and_escape();
            return wait("the events");
        }
        kept_text_ = name_to_save(state);
        if (fs::exists(world_path(kept_text_))) {
            return fail(kept_text_ + " is there already; the script is void");
        }
        open_worlds(state);
        if (asked_round_ == 0) {
            ask_and_cancel(tile);
            click_control(tile.c_str());
            click_control("worlds/don't save");
        } else {
            save_behind(tile);
            click_control("worlds/save first");
        }
        return wait("the clicks");
    }
    if (asked_round_ == 2) {
        return pass("Cancel, \"Don't save\", \"Save first\", and a picked file");
    }
    if (state.run.status.busy || state.world_name != "found" || !world_saved(state) ||
        state.open_page != Page::none) {
        return wait("the other world, and the page to close");
    }
    if (asked_round_ == 0 && is_file(world_path(kept_text_))) {
        return fail("\"Don't save\" saved " + kept_text_);
    }
    if (asked_round_ == 1) {  // save_behind has written the first file of this name
        const fs::path saved = world_path(kept_text_ + "-2");
        if (!is_file(saved) ||
            lm::world_difference(saved_world_,
                                 lm::world_from_snapshot(lm::read_snapshot(saved), {}).world)) {
            return fail("\"Save first\" did not save the world to " + saved.string());
        }
    }
    ++asked_round_;
    phase_ = 0;
    return wait("the next round");
}

Smoke::Verdict Smoke::check_world_save_fails() {
    ControlsState& state = controls();
    if (const std::optional<Verdict> waiting = after_a_step()) {
        return *waiting;
    }
    if (phase_ == 1) {
        close_message(state);
        open_worlds(state);
        click_control(tile_of(world_path("found")).c_str(), [this, &state] {
            expects_error_ = true;
            state.worlds_dir = world_path("found").string();
            return std::optional<std::string>();
        });
        click_control("worlds/save first");
        queue_frame(expect(
            [this, &state] {
                return state.status.starts_with("Save failed: ") && drawn("message") &&
                       drawn("worlds/question") && world_kept();
            },
            "a save that failed lost the question or the world, or gave no message"));
        click_control("worlds/cancel", expect(
            [this, &state] { return state.open_page == Page::worlds && world_kept(); },
            "Cancel did not keep the world and the page"));
        phase_ = 2;
        return wait("the clicks");
    }
    state.worlds_dir = worlds_folder().string();
    end_expected_error();
    show_page(state, Page::none);
    return pass("the message, the question and the same world");
}

Smoke::Verdict Smoke::check_world_load_fails() {
    ControlsState& state = controls();
    if (phase_ == 0) {
        set_name("kept");
        save_world(state);
        saved_world_ = state.map.world;
        const std::string whole = file_bytes(world_path("found"));
        std::ofstream(world_path("half"), std::ios::binary) << whole.substr(0, whole.size() / 2);
        expects_error_ = true;
        open_worlds(state);
        click_control(tile_of(world_path("half")).c_str());
        phase_ = 1;
        return wait("the click on the tile");
    }
    if (phase_ == 1) {
        if (state.run.status.busy || !state.status_is_error) {
            return wait("the message");
        }
        queue_frame();
        phase_ = 2;
        return wait("a frame");
    }
    if (!state.status.starts_with("Opening the saved world failed: ") || !drawn("message") || !drawn("page")) {
        return fail("the message is \"" + state.status + "\", or the page closed");
    }
    if (state.world_name != "kept" || !world_saved(state)) {
        return fail("the world on screen is now called \"" + title(state) + "\"");
    }
    if (const auto part = lm::world_difference(saved_world_, state.map.world)) {
        return fail("the world changed: " + *part);
    }
    end_expected_error();
    fs::remove(world_path("half"));
    show_page(state, Page::none);
    return pass("the message, the page, and the world with its name");
}

Smoke::Verdict Smoke::check_new_map_asks() {
    ControlsState& state = controls();
    if (const std::optional<Verdict> waiting = after_a_step()) {
        return *waiting;
    }
    switch (phase_) {
        case 1:
            click_control("world button");
            click_control("worlds/new map", [&state] {
                state.new_map.config.terrain.seed = 11;
                return std::optional<std::string>();
            });
            queue_frame([this, &state] {
                kept_corner_ = state.places.now.at("page/create").min;
                return std::optional<std::string>();
            });
            click_control("page/create");
            queue_frame(expect([this] { return drawn("worlds/question") && world_kept(); },
                               "Create replaced the world or did not ask"));
            queue_frame(expect(
                [this, &state] {
                    const ImVec2 now = state.places.now.at("page/create").min;
                    return now.x == kept_corner_.x && now.y == kept_corner_.y;
                },
                "Create moved as the question came"));
            click_control("worlds/cancel", expect(
                [this, &state] {
                    return state.open_page == Page::new_map && world_kept() &&
                           state.new_map.config.terrain.seed == 11;
                },
                "Cancel did not keep the world, the page and its settings"));
            queue_frame();  // the foot is lower without the question
            click_control("page/create");
            click_control("worlds/don't save");
            phase_ = 2;
            return wait("the clicks");
        default:
            if (state.run.status.busy || state.map.world.seed != 11) {
                return wait("the new map");
            }
            if (state.open_page != Page::none || title(state) != "seed 11, not saved") {
                return fail("the page is open, or the button says \"" + title(state) + "\"");
            }
            return pass("Cancel kept the page, \"Don't save\" made the map");
    }
}

// The pin in the middle and, where the card would stand on the numbers, near the west edge.
Smoke::Verdict Smoke::check_card_and_numbers() {
    ControlsState& state = controls();
    if (phase_ == 0) {
        begin_sizes();
        state.messages.assign(3, std::string(400, 'm'));
        pin_middle();
        cards_shown_ = 0;
        phase_ = 1;
    }
    if (const std::optional<Verdict> waiting = settle_at(check_size(window_size_))) {
        return *waiting;
    }
    if (window_size_ == window_size_count()) {
        end_expected_error();
        state.pin.reset();
        state.show_numbers = false;
        return pass("two pins at three sizes, the card shown in " +
                    std::to_string(cards_shown_) + " of 6");
    }
    const std::string at = " at " + size_text(window_size());
    if (const auto problem = crowded(std::array{"legend", "numbers", "bar"})) {
        return fail(*problem);
    }
    if (state.places.now.at("numbers").max.y > state.places.now.at("bar").min.y) {
        return fail("the numbers end below the bar's upper edge" + at);
    }
    if (drawn("card")) {
        ++cards_shown_;
        if (const auto problem = crowded(std::array{"numbers", "bar", "card"})) {
            return fail(*problem);
        }
    }
    still_frames_ = 0;
    if (phase_ == 1) {
        const lm::MapExtent& extent = f_->map.extent();
        pin_at({extent.origin_x + 0.1 * extent.nx * extent.dx, state.pin->spot.y});
        phase_ = 2;
        return wait("the pin in the west");
    }
    pin_middle();
    phase_ = 1;
    ++window_size_;
    return wait("the next size");
}

Smoke::Verdict Smoke::check_worlds_page_fits() {
    ControlsState& state = controls();
    if (phase_ == 0) {
        for (std::size_t k = 0; k < many_worlds; ++k) {
            fs::copy_file(world_path("found"), world_path("many-" + std::to_string(k)));
        }
    }
    if (const std::optional<Verdict> waiting = after_a_step()) {
        return *waiting;
    }
    if (phase_ == 1) {
        begin_sizes();
        open_worlds(state);
        replace_world(state, [] {});
        phase_ = 2;
    }
    const bool slim = window_size_ == window_size_count();
    if (const std::optional<Verdict> waiting =
            settle_at(slim ? ImVec2(400.0f, 800.0f) : check_size(window_size_))) {
        return *waiting;
    }
    if (window_size_ > window_size_count()) {
        end_expected_error();
        show_page(state, Page::none);
        return pass("at three sizes and 400 x 800, with the question, a message and " +
                    std::to_string(state.worlds.worlds.size()) + " worlds");
    }
    for (const auto& problem :
         {crowded(std::array{"page/header", "worlds/name", "worlds/save", "worlds/question",
                             "worlds/tiles", "page/foot"}),
          crowded(std::array{"worlds/save first", "worlds/don't save", "worlds/cancel"}),
          crowded(std::array{"worlds/picture", "worlds/export", "worlds/path", "worlds/open",
                             "worlds/browse"}),
          crowded(std::array{"page/header", "page/foot", "message"})}) {
        if (problem) {
            return fail(*problem);
        }
    }
    const auto& windows = ImGui::GetCurrentContext()->Windows;
    if (std::ranges::none_of(windows, [](const ImGuiWindow* window) {
            return std::string_view(window->Name).starts_with("page/tiles") &&
                   window->ScrollMax.y > 0.0f;
        })) {
        return fail("the tiles do not scroll at " + size_text(window_size()));
    }
    ++window_size_;
    return wait("the next size");
}
