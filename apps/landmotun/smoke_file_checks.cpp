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
        time_before_s_ = state.map.world.time_s;
        step_action(state);  // so that loading has something to undo
        phase_ = 1;
    }
    if (phase_ == 1) {
        if (!settled() || !(state.map.world.time_s > time_before_s_) || !click_path_field(typed)) {
            return wait("one more step, and the path field in view");
        }
        phase_ = 2;
        return wait("the click on the path field");
    }
    if (phase_ == 2) {
        pick_file("");
        phase_ = 3;
        return wait("a frame with the cancelled dialog");
    }
    if (phase_ == 3) {
        if (state.snapshot_path != typed) {
            return fail("cancel changed the path to \"" + state.snapshot_path + "\"");
        }
        pick_file(saved);
        click_control("worlds/don't save");
        phase_ = 4;
        return wait("the answer to the question");
    }
    if (phase_ == 4) {
        if (state.run.status.busy || lm::world_difference(saved_world_, state.map.world)) {
            return wait("the chosen file's world");
        }
        queue_frame(expect([this] { return !drawn("page"); }, "the page stayed open"));
        phase_ = 5;
        return wait("the events");
    }
    if (state.snapshot_path != saved) {
        return fail("the path field holds " + state.snapshot_path);
    }
    return pass("loaded, and its path stayed in the field");
}

// A folder clicked in the list becomes the path, and typing goes on after it.
Smoke::Verdict Smoke::check_path_list() {
    ControlsState& state = controls();
    const std::string folder = folder_.string() + "/export/";
    if (phase_ == 0) {
        if (!click_path_field(folder_.string() + "/exp")) {
            return wait("the page with the path field");
        }
        phase_ = 1;
        return wait("the click on the path field");
    }
    if (phase_ == 1) {
        if (state.snapshot_field.entry_centres.size() != 1) {
            return wait("the list with one folder");
        }
        // The list opens above the field, which stands at the window's lower edge.
        const float under = state.snapshot_field.entry_centres.front().y -
                            state.snapshot_field.centre.y;
        if (under > -0.5f * ImGui::GetFrameHeight() && under < 1.5f * ImGui::GetFrameHeight()) {
            return fail("the list covers the field");
        }
        click(state.snapshot_field.entry_centres.front(), true, path_is(folder, "the click"));
        phase_ = 2;
        return wait("the click on the entry");
    }
    if (phase_ == 2) {
        if (!ImGui::GetIO().WantTextInput) {
            return wait("the field to take the keys again");
        }
        queue(text_step("x", path_is(folder + "x", "typing after the click")));
        leave_field();
        phase_ = 3;
        return wait("the events");
    }
    return pass("took the folder, and typing went on after it");
}

Smoke::Verdict Smoke::check_path_tab() {
    if (phase_ == 0) {
        if (!click_path_field((folder_ / "worlds" / "wor").string())) {
            return wait("the page with the path field");
        }
        press(SDLK_TAB, SDL_SCANCODE_TAB,
              path_is(world_path("world").string(), "Tab"));
        leave_field();  // so that keys are keys again
        phase_ = 1;
        return wait("the events");
    }
    show_page(controls(), Page::none);
    return pass("completed to world.lmsnap");
}
