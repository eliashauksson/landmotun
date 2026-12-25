#include "smoke.hpp"

#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <utility>

#include <imgui_internal.h>  // ScrollMax

#include "message_box.hpp"
#include "page.hpp"
#include "run_controls.hpp"
#include "worlds_page.hpp"

// The smoke run's checks of the page of worlds and of the question before a world is replaced.
// They begin and leave with a small world.

namespace {

namespace fs = std::filesystem;

constexpr float any_width = std::numeric_limits<float>::max();
constexpr std::size_t many_worlds = 40;

std::string file_bytes(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

std::ptrdiff_t files_in(const fs::path& folder) {
    std::error_code error;
    return std::distance(fs::directory_iterator(folder, error), fs::directory_iterator());
}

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
    return folder_ / "worlds" / (name + ".lmsnap");
}

void Smoke::type_name(const char* name) {
    click_control("worlds/name");
    press(SDLK_A, SDL_SCANCODE_A, {}, SDL_KMOD_CTRL);
    queue(text_step(name, {}));
}

void Smoke::one_more_step() {
    baseline_steps_ = shown_steps() + 1;
    step_action(controls());
}

bool Smoke::step_done() const { return settled() && shown_steps() == baseline_steps_; }

// Whether the world on screen is still that of one_more_step, not saved.
bool Smoke::world_kept() const {
    return shown_steps() == baseline_steps_ && !f_->controls.run.status.busy &&
           world_would_be_lost(f_->controls);
}

// The same picture of the land by F12 on the land, by F12 on the page and by its button; the
// export; and Enter in the path field.
void Smoke::use_page_buttons() {
    ControlsState& state = controls();
    const auto pictures = [this, &state](std::size_t count) {
        return [this, &state, count]() -> std::optional<std::string> {
            constexpr std::string_view start = "screenshot ";
            if (!state.status.starts_with(start)) {
                return "no picture was taken: " + state.status;
            }
            screenshots_.push_back(file_bytes(state.status.substr(start.size())));
            return screenshots_.size() == count && screenshots_.back() == screenshots_.front()
                       ? std::nullopt
                       : std::optional<std::string>("the page's picture is not that of the land");
        };
    };
    press(SDLK_F12, SDL_SCANCODE_F12, pictures(1));
    click_control("world button");
    press(SDLK_F12, SDL_SCANCODE_F12, pictures(2));
    click_control("worlds/picture", pictures(3));
    click_control("worlds/export", expect(
        [&state] {
            return fs::is_regular_file(fs::path(state.export_dir) / name_to_save(state) /
                                       "ground.pgm");
        },
        "\"Export heights\" wrote no heights"));
    click_control("worlds/path", [this, &state] {
        replace_path(state.snapshot_path, world_path("found").string(), state.snapshot_field);
        return std::optional<std::string>();
    });
    click_control("worlds/path");
    press(SDLK_RETURN, SDL_SCANCODE_RETURN,
          expect([&state] { return state.status.starts_with("loading "); },
                 "Enter in the path field did not open the file"));
}

Smoke::Verdict Smoke::check_world_saved() {
    ControlsState& state = controls();
    if (phase_ == 0) {
        one_more_step();
        phase_ = 1;
    }
    if (phase_ == 1) {
        if (!step_done()) {
            return wait("a step");
        }
        const std::string before = title(state);
        if (before != "seed " + std::to_string(state.map.world.seed) + ", not saved") {
            return fail("after a step the button says \"" + before + "\"");
        }
        click_control("world button");
        type_name("found");
        click_control("worlds/save", expect([&state] { return world_saved(state); },
                                            "Save did not save the world"));
        queue_frame(expect(
            [this, &state] {
                // A picture that cannot be read is dropped when its tile is drawn.
                const lm::WorldFile& first = state.worlds.worlds.front();
                return fs::is_regular_file(world_path("found")) &&
                       fs::is_regular_file(folder_ / "worlds" / "found.png") &&
                       drawn(tile_of(world_path("found")).c_str()) && first.name == "found" &&
                       first.has_picture;
            },
            "no file, no picture that can be read, or no tile at the front"));
        click_control("page/close");
        queue_frame(expect([this] { return drawn("world button") && !drawn("page"); },
                           "the page did not close"));
        phase_ = 2;
        return wait("the events");
    }
    if (phase_ == 2) {
        if (title(state) != "found") {
            return fail("the button says \"" + title(state) + "\"");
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
    const auto save_as_twice = [&state] {
        state.worlds.name = "twice";
        state.worlds.typed = true;
        return save_world(state);
    };
    if (phase_ == 0) {
        if (!save_as_twice()) {
            return fail(state.status);
        }
        kept_text_ = file_bytes(world_path("twice"));
        one_more_step();
        phase_ = 1;
    }
    if (!step_done()) {
        return wait("a step");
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
    switch (phase_) {
        case 0:
            one_more_step();
            phase_ = 1;
            [[fallthrough]];
        case 1:
            if (!step_done()) {
                return wait("a step");
            }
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
            baseline_steps_ = files_in(state.worlds_dir);
            state.worlds.name = "a/b";
            state.worlds.typed = true;
            expects_error_ = true;
            save_key(expect(
                [this, &state] {
                    return state.status == "Save failed: a name cannot have a / in it" &&
                           files_in(state.worlds_dir) == baseline_steps_ &&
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
                   state.worlds.question.ends_with(
                       " yr of seed " + std::to_string(state.map.world.seed) +
                       " are not saved.");
        },
        "a click on a tile replaced the world or did not ask"));
    click_control("worlds/cancel", expect(
        [this, &state] {
            return !state.worlds.waiting && state.open_page == Page::worlds && world_kept();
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
              return !state.worlds.waiting && state.open_page == Page::worlds;
          }, "Esc did not take back the question alone"));
    press(SDLK_ESCAPE, SDL_SCANCODE_ESCAPE, expect([this, &state] {
              return state.open_page == Page::none && world_kept();
          }, "a second Esc did not close the page"));
}

// Each round begins with a step, so that there is something to lose.
Smoke::Verdict Smoke::check_world_asked() {
    ControlsState& state = controls();
    const std::string tile = tile_of(world_path("found"));
    if (phase_ == 0) {
        if (const auto wrong = replaced_too_early()) {
            return fail(*wrong);
        }
    }
    switch (phase_) {
        case 0:
        case 3:
        case 6:
            one_more_step();
            ++phase_;
            [[fallthrough]];
        case 1:
        case 4:
        case 7:
            if (!step_done()) {
                return wait("a step");
            }
            break;
        default:
            if (phase_ != 8 && (state.run.status.busy || state.world_name != "found" ||
                                !world_saved(state) || state.open_page != Page::none)) {
                return wait("the other world, and the page to close");
            }
    }
    switch (phase_++) {
        case 1:
            open_worlds(state);
            ask_and_cancel(tile);
            click_control(tile.c_str());
            click_control("worlds/don't save");
            return wait("the clicks");
        case 4:
            kept_text_ = name_to_save(state);
            if (fs::exists(world_path(kept_text_))) {
                return fail(kept_text_ + " is there already; the script is void");
            }
            open_worlds(state);
            click_control(tile.c_str());
            click_control("worlds/save first");
            return wait("the clicks");
        case 5:
            if (!fs::is_regular_file(world_path(kept_text_))) {
                return fail("\"Save first\" did not save " + kept_text_);
            }
            return wait("the next round");
        case 7:
            pick_and_escape();
            return wait("the events");
        case 8: return pass("Cancel, \"Don't save\", \"Save first\", and a picked file");
        default: return wait("the next round");
    }
}

Smoke::Verdict Smoke::check_world_save_fails() {
    ControlsState& state = controls();
    if (phase_ == 0) {
        one_more_step();
        phase_ = 1;
    }
    if (phase_ == 1) {
        if (!step_done()) {
            return wait("a step");
        }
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
    state.worlds_dir = (folder_ / "worlds").string();
    end_expected_error();
    show_page(state, Page::none);
    return pass("the message, the question and the same world");
}

Smoke::Verdict Smoke::check_world_load_fails() {
    ControlsState& state = controls();
    if (phase_ == 0) {
        state.worlds.name = "kept";
        state.worlds.typed = true;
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
    if (!state.status.starts_with("Load failed: ") || !drawn("message") || !drawn("page")) {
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
    switch (phase_) {
        case 0:
            one_more_step();
            phase_ = 1;
            [[fallthrough]];
        case 1:
            if (!step_done()) {
                return wait("a step");
            }
            click_control("world button");
            click_control("worlds/new map", [&state] {
                state.new_map.config.terrain.seed = 11;
                return std::optional<std::string>();
            });
            click_control("page/create");
            queue_frame(expect(
                [this] { return drawn("worlds/question") && drawn("page/create") && world_kept(); },
                "Create replaced the world or did not ask"));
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
        const lm::WorldPoint west{extent.origin_x + 0.1 * extent.nx * extent.dx,
                                  state.pin->spot.y};
        state.pin = Pin{.spot = west, .cell = *lm::cell_at(extent, west)};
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
        one_more_step();
        phase_ = 1;
    }
    if (phase_ == 1) {
        if (!step_done()) {
            return wait("a step");
        }
        begin_sizes();
        open_worlds(state);
        replace_world(state, [] {});
        phase_ = 2;
    }
    if (const std::optional<Verdict> waiting = settle_at(check_size(window_size_))) {
        return *waiting;
    }
    if (window_size_ == window_size_count()) {
        end_expected_error();
        show_page(state, Page::none);
        return pass("at three sizes, with the question, a message and " +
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
