#include "smoke.hpp"

#include <thread>
#include <utility>

#include "run_controls.hpp"

// The smoke run's checks of the file dialog and the snapshot path field.

// The file arrives while the path field is being typed in, and cancel (as SDL's
// zenity backend gives it) changes nothing.
Smoke::Verdict Smoke::check_picked_file() {
    ControlsState& state = controls();
    const std::string saved = (folder_ / "world.lmsnap").string();
    const std::string typed = (folder_ / "not-picked").string();
    const auto answer = [&state](std::string chosen) {
        const std::jthread dialog([picked = state.picked, chosen = std::move(chosen)] {
            const char* const list[] = {chosen.c_str(), nullptr};
            file_dialog_done(new std::shared_ptr<PickedFile>(picked), list, -1);
        });
    };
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
        answer("");
        phase_ = 3;
        return wait("a frame with the cancelled dialog");
    }
    if (phase_ == 3) {
        if (state.snapshot_path != typed) {
            return fail("cancel changed the path to \"" + state.snapshot_path + "\"");
        }
        answer(saved);
        phase_ = 4;
    }
    if (phase_ == 4) {
        if (state.run.status.busy || lm::world_difference(saved_world_, state.map.world)) {
            return wait("the chosen file's world");
        }
        click(map_point(), false);  // leaves the field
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
            return wait("the path field to be scrolled into view");
        }
        phase_ = 1;
        return wait("the click on the path field");
    }
    if (phase_ == 1) {
        if (state.snapshot_field.entry_centres.size() != 1) {
            return wait("the list with one folder");
        }
        // The row under the field holds Save, Load and Browse. The list opens above
        // the field where there is no room under them.
        const float under = state.snapshot_field.entry_centres.front().y -
                            state.snapshot_field.centre.y;
        if (under > -0.5f * ImGui::GetFrameHeight() && under < 1.5f * ImGui::GetFrameHeight()) {
            return fail("the list covers the field or the buttons under it");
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
        click(map_point(), false);  // leaves the field
        phase_ = 3;
        return wait("the events");
    }
    return pass("took the folder, and typing went on after it");
}

Smoke::Verdict Smoke::check_path_tab() {
    if (phase_ == 0) {
        if (!click_path_field((folder_ / "wor").string())) {
            return wait("the path field to be scrolled into view");
        }
        press(SDLK_TAB, SDL_SCANCODE_TAB,
              path_is((folder_ / "world.lmsnap").string(), "Tab"));
        click(map_point(), false);  // leaves the field, so that keys are keys again
        phase_ = 1;
        return wait("the events");
    }
    return pass("completed to world.lmsnap");
}
