#include "smoke.hpp"

#include <thread>
#include <utility>

#include "run_controls.hpp"

// The smoke run's checks of the file dialog and the snapshot path field.

void Smoke::pick_file(const std::string& path) {
    const std::jthread dialog([picked = controls().picked, path] {
        const char* const list[] = {path.c_str(), nullptr};
        file_dialog_done(new std::shared_ptr<PickedFile>(picked), list, -1);
    });
}

// The file arrives while the path field is being typed in, and cancel (as SDL's
// zenity backend gives it) changes nothing.
Smoke::Verdict Smoke::check_picked_file() {
    ControlsState& state = controls();
    const std::string saved = world_path("world").string();
    const std::string typed = (folder_ / "not-picked").string();
    if (phase_ == 0) {
        one_more_step();  // so that loading has something to undo
        phase_ = 1;
    }
    if (phase_ == 1) {
        if (!step_done() || !click_path_field(typed)) {
            return wait("one more step, and the path field in view");
        }
        return go_on(2, "the click on the path field");
    }
    if (phase_ == 2) {
        pick_file("");
        return go_on(3, "a frame with the cancelled dialog");
    }
    if (phase_ == 3) {
        if (state.snapshot_path != typed) {
            return fail("cancel changed the path to \"" + state.snapshot_path + "\"");
        }
        pick_file(saved);
        click_control("worlds/don't save");
        return go_on(4, "the answer to the question");
    }
    if (phase_ == 4) {
        if (state.run.status.busy || lm::world_difference(saved_world_, state.map.world)) {
            return wait("the chosen file's world");
        }
        queue_frame(expect([this] { return !drawn("page"); }, "the page stayed open"));
        return go_on(5, "the events");
    }
    if (state.snapshot_path != saved) {
        return fail("the path field holds " + state.snapshot_path);
    }
    return pass("loaded, and its path stayed in the field");
}

// A folder clicked in the list becomes the path, and typing goes on after it.
Smoke::Verdict Smoke::check_path_list() {
    const std::string folder = folder_.string() + "/export/";
    if (phase_ == 0) {
        if (!click_path_field(folder_.string() + "/exp")) {
            return wait("the page with the path field");
        }
        return go_on(1, "the click on the path field");
    }
    if (phase_ == 1) {
        if (!drawn("worlds/match/0") || drawn("worlds/match/1")) {
            return wait("the list with one folder");
        }
        const Places& places = controls().places;
        if (places.now.at("worlds/match/0").max.y > places.now.at("worlds/path").min.y) {
            return fail("the list is not above the field");
        }
        click_control("worlds/match/0", path_is(folder, "the click"));
        return go_on(2, "the click on the entry");
    }
    if (phase_ == 2) {
        if (!ImGui::GetIO().WantTextInput) {
            return wait("the field to take the keys again");
        }
        queue(text_step("x", path_is(folder + "x", "typing after the click")));
        leave_field();
        return go_on(3, "the events");
    }
    return pass("took the folder, and typing went on after it");
}

Smoke::Verdict Smoke::check_path_tab() {
    if (phase_ == 0) {
        if (!click_path_field((worlds_folder() / "wor").string())) {
            return wait("the page with the path field");
        }
        press(SDLK_TAB, SDL_SCANCODE_TAB,
              path_is(world_path("world").string(), "Tab"));
        leave_field();  // so that keys are keys again
        return go_on(1, "the events");
    }
    show_page(controls(), Page::none);
    return pass("completed to world.lmsnap");
}
