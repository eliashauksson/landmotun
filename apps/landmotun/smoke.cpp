#include "smoke.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <stdexcept>
#include <utility>

#include "run_controls.hpp"

namespace {

namespace fs = std::filesystem;

constexpr double check_timeout_s = 60.0;
// Never SDL_TOUCH_MOUSEID, which Dear ImGui treats as a touch screen.
constexpr SDL_MouseID script_mouse = 1;

}  // namespace

std::string Smoke::num(double value) {
    char text[32];
    std::snprintf(text, sizeof text, "%.6g", value);
    return text;
}

Smoke::Smoke(const fs::path& folder, ControlsState& controls) : folder_(folder) {
    // remove_all below: only ever out/smoke.
    if (folder.filename() != "smoke" || folder.parent_path().filename() != "out") {
        throw std::invalid_argument("the smoke run's folder must be out/smoke: " +
                                    folder.string());
    }
    fs::remove_all(folder_);
    fs::create_directories(folder_);
    controls.snapshot_path = (folder_ / "world.lmsnap").string();
    controls.export_dir = (folder_ / "export").string();
    controls.screenshot_dir = (folder_ / "screenshots").string();
}

const std::vector<Smoke::Entry>& Smoke::entries() {
    static const std::vector<Entry> list = {
        {"generate", &Smoke::check_generate},
        {"play", &Smoke::check_play},
        {"pause", &Smoke::check_pause},
        {"step", &Smoke::check_step},
        {"save", &Smoke::check_save},
        {"load", &Smoke::check_load},
        {"a file from the dialog is loaded", &Smoke::check_picked_file},
        {"export", &Smoke::check_export},
        {"clicking a folder in the path list", &Smoke::check_path_list},
        {"Tab completes the snapshot path", &Smoke::check_path_tab},
        {"uplift overlay draws", &Smoke::check_uplift_overlay},
        {"sediment overlay draws", &Smoke::check_sediment_overlay},
        {"rock hardness overlay draws", &Smoke::check_hardness_overlay},
        {"F1 opens and closes the help", &Smoke::check_help_key},
        {"F12 takes a screenshot", &Smoke::check_screenshot_key},
        {"2D wheel zooms", &Smoke::check_wheel_2d},
        {"2D wheel zooms to the closest scale", &Smoke::check_closest_2d},
        {"2D drag pans", &Smoke::check_drag_2d},
        {"2D Home fits the map", &Smoke::check_home_2d},
        {"V switches to 3D", &Smoke::check_key_v_to_3d},
        {"3D drag orbits", &Smoke::check_drag_3d},
        {"3D wheel zooms", &Smoke::check_wheel_3d},
        {"3D wheel zooms to the closest distance", &Smoke::check_closest_3d},
        {"detail reaches the finest level", &Smoke::check_detail_arrives},
        {"the eye stays above the ground", &Smoke::check_low_eye},
        {"the detail switch", &Smoke::check_detail_switch},
        {"the look switch", &Smoke::check_look_switch},
        {"a run is drawn with detail", &Smoke::check_detail_during_run},
        {"a new map drops the old tiles", &Smoke::check_detail_of_new_map},
        {"3D right-drag pans", &Smoke::check_right_drag_3d},
        {"3D Home fits the map", &Smoke::check_home_3d},
        {"right-drag against the map edge during a run", &Smoke::check_edge_drag_during_run},
        {"V switches to 2D", &Smoke::check_key_v_to_2d},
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
    if (state.status_is_error) {
        return fail("the app reported an error: " + state.status);
    }
    if (awaiting_) {
        const Seen seen = std::move(awaiting_);
        awaiting_ = nullptr;
        if (const std::optional<std::string> why = seen()) {
            return fail(*why);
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
    const auto& last = f_->controls.run.last;
    return last ? last->steps : 0;
}

bool Smoke::settled() const {
    const lm::SimStatus& status = f_->controls.run.status;
    return status.idle && !status.playing && f_->controls.run.last &&
           shown_steps() == status.steps;
}

ImVec2 Smoke::map_point() const {
    int width = 0;
    int height = 0;
    SDL_GetWindowSize(f_->window, &width, &height);
    return {0.75f * static_cast<float>(width), 0.5f * static_cast<float>(height)};
}

lm::CellIndex Smoke::target_cell() const {
    const lm::vec3& target = f_->views.camera.target;
    return lm::anchor_cell(f_->map.extent(), {target.x, target.y});
}

double Smoke::filled_at(lm::CellIndex cell) const {
    return f_->controls.map.water->fill.filled.at(cell.i, cell.j);
}

int Smoke::finest_level() const {
    return lm::detail_finest_level(f_->map.extent().dx);
}

// ---- events ----------------------------------------------------------------

Smoke::Step Smoke::key_step(SDL_Keycode key, SDL_Scancode scancode, bool down, Seen seen) {
    SDL_Event event{};
    event.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
    event.key.timestamp = SDL_GetTicksNS();
    event.key.windowID = SDL_GetWindowID(f_->window);
    event.key.key = key;
    event.key.scancode = scancode;
    event.key.mod = SDL_KMOD_NONE;
    event.key.down = down;
    return {event, std::move(seen)};
}

void Smoke::press(SDL_Keycode key, SDL_Scancode scancode, Seen after_down) {
    queue(key_step(key, scancode, true, std::move(after_down)));
    queue(key_step(key, scancode, false));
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
    event.button.clicks = 1;
    event.button.x = pointer_.x;
    event.button.y = pointer_.y;
    return {event, std::move(seen)};
}

void Smoke::click(ImVec2 point, bool over_panel, Seen after_up) {
    // Dear ImGui keeps whole units, and move_to compares with what it kept.
    queue(move_to({std::floor(point.x), std::floor(point.y)}, over_panel));
    queue(button_step(SDL_BUTTON_LEFT, true));
    queue(button_step(SDL_BUTTON_LEFT, false, std::move(after_up)));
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
    int width = 0;
    int height = 0;
    SDL_GetWindowSize(f_->window, &width, &height);
    const ImVec2 centre = controls().snapshot_field.centre;
    const float margin = 40.0f;
    // Room for the buttons and a short list of matches below the field: with less,
    // the list opens above it.
    const float below = std::max(margin, 5.0f * ImGui::GetFrameHeight());
    if (centre.y > margin && centre.y < static_cast<float>(height) - below) {
        controls().snapshot_path = path;
        click(centre, true);
        return true;
    }
    queue(move_to({std::floor(centre.x), std::floor(0.5f * static_cast<float>(height))}, true));
    queue(wheel_step(centre.y > margin ? -1.0f : 1.0f, {}));
    return false;
}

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

// What a motion frame did to the view, worked out from the movement Dear ImGui
// saw, as handle_map_input and handle_orbit_input read it.
Smoke::Seen Smoke::pan_flat_by_seen_motion() {
    return [this]() -> std::optional<std::string> {
        const ImGuiIO& io = ImGui::GetIO();
        const FrameSize& size = f_->size;
        lm::pan_by_pixels(shadow_flat_, static_cast<double>(io.MouseDelta.x) * size.pixels_per_unit_x,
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

