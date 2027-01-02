#include "smoke.hpp"

#include <cmath>
#include <cstdio>
#include <stdexcept>
#include <utility>

#include "message_box.hpp"
#include "run_controls.hpp"

namespace {

namespace fs = std::filesystem;

constexpr double check_timeout_s = 60.0;
constexpr int most_aim_frames = 60;
// Never SDL_TOUCH_MOUSEID, which Dear ImGui treats as a touch screen.
constexpr SDL_MouseID script_mouse = 1;

}  // namespace

std::string Smoke::num(double value) {
    char text[32];
    std::snprintf(text, sizeof text, "%.6g", value);
    return text;
}

std::string Smoke::cell_text(lm::CellIndex cell) {
    return "cell (" + std::to_string(cell.i) + ", " + std::to_string(cell.j) + ")";
}

Smoke::Smoke(const fs::path& folder, ControlsState& controls) : folder_(folder) {
    // remove_all below: only ever out/smoke.
    if (folder.filename() != "smoke" || folder.parent_path().filename() != "out") {
        throw std::invalid_argument("the smoke run's folder must be out/smoke: " +
                                    folder.string());
    }
    fs::remove_all(folder_);
    fs::create_directories(folder_);
    controls.worlds_dir = worlds_folder().string();
    controls.export_dir = (folder_ / "export").string();
    controls.screenshot_dir = (folder_ / "screenshots").string();
    controls.run.pace_yr_per_s = 0.0;
    controls.run.frame_share = small_share;
}

const std::vector<Smoke::Entry>& Smoke::entries() {
    static const std::vector<Entry> list = {
        {"generate", &Smoke::check_generate},
        {"play", &Smoke::check_play},
        {"pause", &Smoke::check_pause},
        {"step", &Smoke::check_step},
        {"a picture comes in parts, or in one", &Smoke::check_picture_in_parts},
        {"save", &Smoke::check_save},
        {"load", &Smoke::check_load},
        {"a file from the dialog is loaded", &Smoke::check_picked_file},
        {"export", &Smoke::check_export},
        {"clicking a folder in the path list", &Smoke::check_path_list},
        {"Tab completes the snapshot path", &Smoke::check_path_tab},
        {"uplift overlay draws", &Smoke::check_uplift_overlay},
        {"sediment overlay draws", &Smoke::check_sediment_overlay},
        {"rock hardness overlay draws", &Smoke::check_hardness_overlay},
        {"the help's search", &Smoke::check_help_search},
        {"the help's topics", &Smoke::check_help_topics},
        {"the bar's buttons play and pause", &Smoke::check_bar_play},
        {"Space plays and pauses", &Smoke::check_space},
        {"one step", &Smoke::check_one_step},
        {"the pace changes one place at a time", &Smoke::check_pace_places},
        {"the pace holds the run", &Smoke::check_pace_holds},
        {"a step size chosen while playing", &Smoke::check_step_size_playing},
        {"a step size typed in", &Smoke::check_step_size_typed},
        {"a step size that is refused", &Smoke::check_step_size_refused},
        {"a message goes", &Smoke::check_message_goes},
        {"a problem stays", &Smoke::check_problem_stays},
        {"Esc closes one thing at a time", &Smoke::check_escape},
        {"an open list lies over the message", &Smoke::check_list_in_front},
        {"one panel at a time", &Smoke::check_one_panel},
        {"a process changed beside a wrong value", &Smoke::check_process_beside_wrong_value},
        {"a process value that is refused", &Smoke::check_process_refused},
        {"reset", &Smoke::check_process_reset},
        {"uplift and rain while playing", &Smoke::check_forcing_playing},
        {"a click on a slider's stop", &Smoke::check_forcing_stop},
        {"a slider counts when let go", &Smoke::check_slider},
        {"what was typed is not lost", &Smoke::check_edits_kept},
        {"a change in the frame of Pause or Play", &Smoke::check_change_with_pause},
        {"F1 while hidden", &Smoke::check_help_while_hidden},
        {"a click pins the card in 2D", &Smoke::check_pin_2d},
        {"copy exact values", &Smoke::check_card_copy},
        {"Esc closes the card before the panel", &Smoke::check_card_closes},
        {"the card follows a run", &Smoke::check_card_during_run},
        {"F3 shows and hides the numbers", &Smoke::check_numbers_key},
        {"2D wheel zooms", &Smoke::check_wheel_2d},
        {"2D wheel zooms to the closest scale", &Smoke::check_closest_2d},
        {"2D drag pans", &Smoke::check_drag_2d},
        {"2D Home fits the map", &Smoke::check_home_2d},
        {"a switch from 2D keeps the place", &Smoke::check_place_kept_from_2d},
        {"a switch from 3D keeps the place", &Smoke::check_place_kept_from_3d},
        {"H hides the controls", &Smoke::check_hide},
        {"the groups keep clear", &Smoke::check_groups_clear},
        {"the groups keep clear with a panel open", &Smoke::check_groups_clear_with_panel},
        {"3D drag orbits", &Smoke::check_drag_3d},
        {"a click pins the card in 3D", &Smoke::check_pin_3d},
        {"a pin behind a hill", &Smoke::check_pin_behind_hill},
        {"3D wheel zooms to the mouse", &Smoke::check_wheel_3d},
        {"a drag after the wheel", &Smoke::check_drag_after_wheel},
        {"the wheel follows the mouse", &Smoke::check_wheel_follows_mouse},
        {"a turn after the wheel", &Smoke::check_turn_after_wheel},
        {"V and the heights after the wheel", &Smoke::check_middle_after_wheel},
        {"the card stays above the notice", &Smoke::check_card_over_notice},
        {"a pin that 3D leaves out", &Smoke::check_pin_in_cut},
        {"3D wheel zooms to the closest distance", &Smoke::check_closest_3d},
        {"detail reaches the finest level", &Smoke::check_detail_arrives},
        {"the eye stays above the ground", &Smoke::check_low_eye},
        {"the detail switch", &Smoke::check_detail_switch},
        {"the look switch", &Smoke::check_look_switch},
        {"a run is drawn with detail", &Smoke::check_detail_during_run},
        {"a new map drops the old tiles", &Smoke::check_detail_of_new_map},
        {"3D right-drag pans", &Smoke::check_right_drag_3d},
        {"3D Home fits the map", &Smoke::check_home_3d},
        {"the ground's colours in 3D", &Smoke::check_ground_colours_3d},
        {"right-drag against the map edge during a run", &Smoke::check_edge_drag_during_run},
        {"the target's height at a switch", &Smoke::check_target_level_at_switch},
        {"north up", &Smoke::check_north_up},
        {"whole map", &Smoke::check_whole_map},
        {"the corner's text", &Smoke::check_corner_text},
        {"the corner button", &Smoke::check_corner_button},
        {"a ground colour chosen", &Smoke::check_colour_chosen},
        {"rivers", &Smoke::check_rivers},
        {"water", &Smoke::check_water},
        {"a start of a flight given up", &Smoke::check_fly_given_up},
        {"a click on the sky starts no flight", &Smoke::check_fly_sky},
        {"a flight starts above the click", &Smoke::check_fly_start},
        {"a flight after a picture that failed", &Smoke::check_fly_after_failed_picture},
        {"steering in flight", &Smoke::check_fly_steering},
        {"the rudder and the motor in flight", &Smoke::check_fly_rudder_and_motor},
        {"the picture tilts, and a stall", &Smoke::check_fly_tilt},
        {"the screen in flight", &Smoke::check_fly_screen},
        {"a crash", &Smoke::check_fly_crash},
        {"a flight in the jet", &Smoke::check_fly_jet},
        {"a flight over the map's edge", &Smoke::check_fly_edge},
        {"a flight in a small window", &Smoke::check_fly_small_window},
        {"a page and a new map end a flight", &Smoke::check_fly_ended_by_others},
        {"the New map page opens, Esc keeps the world", &Smoke::check_page_keeps_world},
        {"keys on the New map page", &Smoke::check_page_keys},
        {"the preview follows", &Smoke::check_preview_follows},
        {"the edges of a new map", &Smoke::check_page_edges},
        {"a refused number of a new map", &Smoke::check_page_refused},
        {"the New map page's other buttons", &Smoke::check_page_buttons},
        {"a map that cannot be made", &Smoke::check_page_cannot_create},
        {"create", &Smoke::check_page_create},
        {"the page says what is not saved", &Smoke::check_page_not_saved},
        {"the New map page fits", &Smoke::check_page_fits},
        {"a saved world is found again", &Smoke::check_world_saved},
        {"no file is replaced", &Smoke::check_world_never_over},
        {"Ctrl+S saves", &Smoke::check_world_save_key},
        {"an unsaved world is asked about", &Smoke::check_world_asked},
        {"a save that fails loses nothing", &Smoke::check_world_save_fails},
        {"a file that cannot be loaded", &Smoke::check_world_load_fails},
        {"Create asks too", &Smoke::check_new_map_asks},
        {"the card, the numbers and the bar", &Smoke::check_card_and_numbers},
        {"the page of worlds fits", &Smoke::check_worlds_page_fits},
        {"the sea in the bar", &Smoke::check_sea_in_bar},
        {"a world without layers", &Smoke::check_world_without_layers},
        {"every key once", &Smoke::check_every_key},
    };
    return list;
}

// ---- the script ------------------------------------------------------------

std::optional<int> Smoke::after_frame(const SmokeFrame& frame) {
    f_ = &frame;
    const auto now = std::chrono::steady_clock::now();
    if (!started_) {
        started_ = true;
        check_start_ = now;
    }
    const Entry& entry = entries()[check_];
    const Verdict verdict = advance();
    switch (verdict.kind) {
        case Verdict::Kind::waiting:
            if (std::chrono::duration<double>(now - check_start_).count() > check_timeout_s) {
                std::fprintf(stderr, "smoke: FAILED %s: not done after %.0f s; waiting for %s\n",
                             entry.name, check_timeout_s, verdict.text.c_str());
                return 1;
            }
            return std::nullopt;
        case Verdict::Kind::failed:
            std::fprintf(stderr, "smoke: FAILED %s: %s\n", entry.name, verdict.text.c_str());
            return 1;
        case Verdict::Kind::passed:
            std::printf("smoke: ok  %-46s %s\n", entry.name, verdict.text.c_str());
            std::fflush(stdout);
            break;
    }
    ++check_;
    phase_ = 0;
    check_start_ = now;
    if (check_ == entries().size()) {
        std::printf("smoke: OK, %zu checks passed\n", entries().size());
        return 0;
    }
    return std::nullopt;
}

Smoke::Verdict Smoke::advance() {
    ControlsState& state = controls();
    if (state.status_is_error && !expects_error_) {
        return fail("the app reported an error: " + state.status);
    }
    // What is on screen is not the latest, and a run must not go on from a world that is about
    // to be replaced.
    if (state.run.arriving) {
        if (state.run.status.idle) {
            return fail("the app counted as idle while a picture or a map arrived");
        }
        if (state.run.arriving->new_map && !state.run.status.busy) {
            return fail("the app was not busy while a new map arrived");
        }
        frames_map_arriving_ += state.run.arriving->new_map ? 1 : 0;
    }
    if (awaiting_) {
        const Seen seen = std::move(awaiting_);
        awaiting_ = nullptr;
        if (const std::optional<std::string> why = seen()) {
            return fail(*why);
        }
    }
    if (!script_.empty() && !script_.front().control.empty()) {
        if (const std::optional<Verdict> verdict = find_control()) {
            return *verdict;
        }
    }
    if (!script_.empty()) {
        Step step = std::move(script_.front());
        script_.pop_front();
        if (!SDL_PushEvent(&step.event)) {
            return fail(std::string("SDL_PushEvent failed: ") + SDL_GetError());
        }
        awaiting_ = std::move(step.seen);
        return wait("the pushed event to be handled");
    }
    return (this->*entries()[check_].run)();
}

// ---- state helpers ---------------------------------------------------------

std::int64_t Smoke::shown_steps() const {
    return ::shown_steps(f_->controls.run);
}

bool Smoke::caught_up() const {
    const RunState& run = f_->controls.run;
    return !run.arriving && run.last && shown_steps() == run.status.steps;
}

bool Smoke::settled() const {
    const lm::SimStatus& status = f_->controls.run.status;
    return status.idle && !status.playing && caught_up();
}

ImVec2 Smoke::map_point() const {
    const ImVec2 size = window_size();
    return {0.75f * size.x, 0.5f * size.y};
}

lm::CellIndex Smoke::target_cell() const {
    const lm::vec3& target = f_->views.camera.target;
    return lm::anchor_cell(f_->map.extent(), {target.x, target.y});
}

double Smoke::ground_at_target() const {
    const lm::vec3& target = f_->views.camera.target;
    return level_at(f_->controls.map, finest_level(), {target.x, target.y});
}

double Smoke::filled_at(lm::CellIndex cell) const {
    return f_->controls.map.water->fill.filled.at(cell.i, cell.j);
}

int Smoke::finest_level() const {
    return lm::detail_finest_level(f_->map.extent().dx);
}

// ---- events ----------------------------------------------------------------

Smoke::Step Smoke::key_step(SDL_Keycode key, SDL_Scancode scancode, bool down, SDL_Keymod mod,
                            Seen seen) {
    SDL_Event event{};
    event.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
    event.key.timestamp = SDL_GetTicksNS();
    event.key.windowID = SDL_GetWindowID(f_->window);
    event.key.key = key;
    event.key.scancode = scancode;
    event.key.mod = mod;
    event.key.down = down;
    return {event, std::move(seen)};
}

void Smoke::press(SDL_Keycode key, SDL_Scancode scancode, Seen after_down, SDL_Keymod mod) {
    queue(key_step(key, scancode, true, mod, std::move(after_down)));
    queue(key_step(key, scancode, false, SDL_KMOD_NONE));
}

void Smoke::type(char character, Seen after_down) {
    Step down = typed_step(character, std::move(after_down));
    Step up = key_step(down.event.key.key, down.event.key.scancode, false, SDL_KMOD_NONE);
    queue(std::move(down));
    queue(std::move(up));
}

Smoke::Step Smoke::typed_step(char character, Seen after_down) {
    SDL_Keymod mod = SDL_KMOD_NONE;
    SDL_Scancode scancode =
        SDL_GetScancodeFromKey(static_cast<SDL_Keycode>(character), &mod);
    if (scancode == SDL_SCANCODE_UNKNOWN) {
        mod = SDL_KMOD_NONE;
        scancode = character == '+' ? SDL_SCANCODE_KP_PLUS : SDL_SCANCODE_KP_MINUS;
    }
    typed_with_ += std::string(typed_with_.empty() ? "" : ", ") + character + " as " +
                   ((mod & SDL_KMOD_SHIFT) != 0 ? "Shift and " : "") + "key \"" +
                   SDL_GetScancodeName(scancode) + "\"";
    // The key as SDL's own events name it.
    return key_step(SDL_GetKeyFromScancode(scancode, mod, true), scancode, true, mod,
                    std::move(after_down));
}

Smoke::Step Smoke::move_to(ImVec2 point, bool over_panel) {
    pointer_ = point;
    SDL_Event event{};
    event.type = SDL_EVENT_MOUSE_MOTION;
    event.motion.timestamp = SDL_GetTicksNS();
    event.motion.windowID = SDL_GetWindowID(f_->window);
    event.motion.which = script_mouse;
    event.motion.x = point.x;
    event.motion.y = point.y;
    // The pointer must be where it was put, on a panel or not as meant, or the real
    // pointer is being mixed in (Dear ImGui's backend reads it while the app has
    // focus and the pointer is outside the window).
    Seen seen = [this, point, over_panel]() -> std::optional<std::string> {
        const ImGuiIO& io = ImGui::GetIO();
        if (io.MousePos.x != point.x || io.MousePos.y != point.y) {
            return "the pointer is at (" + num(io.MousePos.x) + ", " + num(io.MousePos.y) +
                   "), not (" + num(point.x) + ", " + num(point.y) +
                   "): the real pointer is interfering; keep it out of the window";
        }
        if (io.WantCaptureMouse != over_panel) {
            return std::string(over_panel ? "no panel" : "a panel") + " is under the point (" +
                   num(point.x) + ", " + num(point.y) + ")";
        }
        return std::nullopt;
    };
    return {event, std::move(seen)};
}

Smoke::Step Smoke::move_by(float dx, float dy, Seen seen) {
    pointer_.x += dx;
    pointer_.y += dy;
    SDL_Event event{};
    event.type = SDL_EVENT_MOUSE_MOTION;
    event.motion.timestamp = SDL_GetTicksNS();
    event.motion.windowID = SDL_GetWindowID(f_->window);
    event.motion.which = script_mouse;
    event.motion.x = pointer_.x;
    event.motion.y = pointer_.y;
    event.motion.xrel = dx;
    event.motion.yrel = dy;
    return {event, std::move(seen)};
}

Smoke::Step Smoke::button_step(std::uint8_t button, bool down, Seen seen) {
    SDL_Event event{};
    event.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
    event.button.timestamp = SDL_GetTicksNS();
    event.button.windowID = SDL_GetWindowID(f_->window);
    event.button.which = script_mouse;
    event.button.button = button;
    event.button.down = down;
    event.button.clicks = 1;  // no place: Dear ImGui takes that from the moves
    return {event, std::move(seen)};
}

void Smoke::click(ImVec2 point, bool over_panel, Seen after_up) {
    // Dear ImGui keeps whole units, and move_to compares with what it kept.
    queue(move_to({std::floor(point.x), std::floor(point.y)}, over_panel));
    queue(button_step(SDL_BUTTON_LEFT, true));
    queue(button_step(SDL_BUTTON_LEFT, false, std::move(after_up)));
}

void Smoke::aim_at(const char* control) { queue({SDL_Event{}, {}, control}); }

void Smoke::click_control(const char* control, Seen after_up) {
    aim_at(control);
    queue(button_step(SDL_BUTTON_LEFT, true));
    queue(button_step(SDL_BUTTON_LEFT, false, std::move(after_up)));
}

void Smoke::click_then(const char* control, Seen seen) {
    click_control(control);
    queue_frame(std::move(seen));
}

void Smoke::queue_frames(int count) {
    for (int k = 0; k < count; ++k) {
        queue_frame();
    }
}

std::optional<Smoke::Verdict> Smoke::find_control() {
    const std::string& name = script_.front().control;
    const Places& places = controls().places;
    const auto last = places.last.find(name);
    const auto now = places.now.find(name);
    const auto same = [](ImVec2 a, ImVec2 b) { return a.x == b.x && a.y == b.y; };
    if (last == places.last.end() || now == places.now.end() ||
        !same(last->second.min, now->second.min) || !same(last->second.max, now->second.max)) {
        if (++aim_frames_ > most_aim_frames) {
            return fail("\"" + name + "\" is not drawn, or does not stand still");
        }
        return wait("\"" + name + "\" to be drawn");
    }
    aim_frames_ = 0;
    const Box& box = now->second;
    script_.front() = move_to({std::floor(0.5f * (box.min.x + box.max.x)),
                               std::floor(0.5f * (box.min.y + box.max.y))}, true);
    return std::nullopt;
}

bool Smoke::drawn(const char* name) const {
    return controls().places.now.contains(name);
}

Smoke::Seen Smoke::expect(std::function<bool()> holds, std::string otherwise) {
    return [holds = std::move(holds),
            otherwise = std::move(otherwise)]() -> std::optional<std::string> {
        return holds() ? std::nullopt : std::optional<std::string>(otherwise);
    };
}

void Smoke::show_expected_error(std::string text) {
    expects_error_ = true;
    report_error(controls(), std::move(text));
}

void Smoke::end_expected_error() {
    close_message(controls());
    expects_error_ = false;
}

Smoke::Step Smoke::text_step(const char* text, Seen seen) {
    SDL_Event event{};
    event.type = SDL_EVENT_TEXT_INPUT;
    event.text.timestamp = SDL_GetTicksNS();
    event.text.windowID = SDL_GetWindowID(f_->window);
    event.text.text = text;
    return {event, std::move(seen)};
}

bool Smoke::click_path_field(const std::string& path) {
    if (controls().open_page != Page::worlds) {
        open_worlds(controls());
        return false;
    }
    if (!drawn("page/foot")) {
        return false;
    }
    controls().snapshot_path = path;
    click_control("worlds/path");
    return true;
}

void Smoke::leave_field() { click_control("page/header"); }

Smoke::Seen Smoke::path_is(std::string expected, const char* after) {
    return [this, expected = std::move(expected), after]() -> std::optional<std::string> {
        const std::string& path = controls().snapshot_path;
        return path == expected ? std::nullopt
                                : std::optional<std::string>(std::string(after) + " left " + path);
    };
}

Smoke::Step Smoke::wheel_step(float y, Seen seen) {
    SDL_Event event{};
    event.type = SDL_EVENT_MOUSE_WHEEL;
    event.wheel.timestamp = SDL_GetTicksNS();
    event.wheel.windowID = SDL_GetWindowID(f_->window);
    event.wheel.which = script_mouse;
    event.wheel.y = y;
    event.wheel.direction = SDL_MOUSEWHEEL_NORMAL;
    event.wheel.mouse_x = pointer_.x;
    event.wheel.mouse_y = pointer_.y;
    return {event, std::move(seen)};
}

// What a motion frame does to the view once it is a drag, by the movement Dear ImGui saw.
Smoke::Seen Smoke::pan_flat_by_seen_motion() {
    return [this]() -> std::optional<std::string> {
        const ImGuiIO& io = ImGui::GetIO();
        const FrameSize& size = f_->size;
        lm::pan_by_pixels(shadow_flat_,
                          static_cast<double>(io.MouseDelta.x) * size.pixels_per_unit_x,
                          -static_cast<double>(io.MouseDelta.y) * size.pixels_per_unit_y);
        return std::nullopt;
    };
}

Smoke::Seen Smoke::orbit_by_seen_motion() {
    return [this]() -> std::optional<std::string> {
        const ImGuiIO& io = ImGui::GetIO();
        const FrameSize& size = f_->size;
        lm::orbit_by_pixels(shadow_camera_, size.viewport,
                            static_cast<double>(io.MouseDelta.x) * size.pixels_per_unit_x,
                            -static_cast<double>(io.MouseDelta.y) * size.pixels_per_unit_y);
        return std::nullopt;
    };
}

