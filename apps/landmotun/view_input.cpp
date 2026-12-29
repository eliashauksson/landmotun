#include "view_input.hpp"

#include <cmath>

#include <imgui_internal.h>  // ClearActiveID

#include "bar.hpp"
#include "core/view3d.hpp"
#include "flight_view.hpp"
#include "message_box.hpp"
#include "page.hpp"
#include "panels.hpp"
#include "run_controls.hpp"
#include "worlds_page.hpp"

namespace {

// What a press came to in this frame.
struct Followed {
    // How far a drag moves the view, in framebuffer pixels with y up.
    double dx = 0.0;
    double dy = 0.0;
    bool clicked = false;

    bool dragged() const { return dx != 0.0 || dy != 0.0; }
};

// A press counts if it starts on the map, not on a panel, and then wherever the mouse goes. The
// view stands still until the mouse has moved by drag_starts_px, and then follows all of the
// movement since the press.
Followed follow(Press& press, ImGuiMouseButton button, const FrameSize& frame) {
    const ImGuiIO& io = ImGui::GetIO();
    if (ImGui::IsMouseClicked(button) && !io.WantCaptureMouse && ImGui::IsMousePosValid()) {
        press = {.down = true, .moved = false, .followed = io.MousePos};
    }
    if (!press.down) {
        return {};
    }
    Followed result;
    // Before the release: its frame can also have the last of the movement.
    if (ImGui::IsMousePosValid()) {
        const float dx = io.MousePos.x - press.followed.x;
        const float dy = io.MousePos.y - press.followed.y;
        press.moved = press.moved || std::hypot(dx, dy) >= drag_starts_px;
        if (press.moved) {
            press.followed = io.MousePos;
            result.dx = static_cast<double>(dx) * frame.pixels_per_unit_x;
            result.dy = -static_cast<double>(dy) * frame.pixels_per_unit_y;
        }
    }
    if (!ImGui::IsMouseDown(button)) {
        press.down = false;
        result.clicked = !press.moved;
    }
    return result;
}

// Pins the card to a place; one beside the map changes nothing.
void pin(ControlsState& state, const lm::MapExtent& extent, lm::WorldPoint spot) {
    if (const std::optional<lm::CellIndex> cell = lm::cell_at(extent, spot)) {
        state.pin = Pin{.spot = spot, .cell = *cell};
    }
}

// A click on the ground: where a flight starts while that is being chosen, else the card's place.
void click_ground(ControlsState& state, ViewState& views, const lm::MapRenderer& map,
                  lm::WorldPoint spot) {
    if (views.flight.phase == FlightPhase::off) {
        pin(state, map.extent(), spot);
    } else {
        choose_start(state, views, map, spot);
    }
}

bool pressed_outside_text(ImGuiKey key) {
    return !ImGui::GetIO().WantTextInput && ImGui::IsKeyPressed(key, false);
}

// The mouse on the 2D map.
void handle_map_input(ViewState& views, ControlsState& state, const lm::MapRenderer& map,
                      const FrameSize& frame, Press& press) {
    lm::View2D& view = views.flat;
    const ImGuiIO& io = ImGui::GetIO();
    const Followed left = follow(press, ImGuiMouseButton_Left, frame);
    if (left.dragged()) {
        lm::pan_by_pixels(view, left.dx, left.dy);
    }
    const std::optional<lm::vec2> mouse = mouse_pixel(frame);
    if (left.clicked && !state.hidden && mouse) {
        click_ground(state, views, map,
                     lm::pixel_to_world(view, frame.viewport, mouse->x, mouse->y));
    }
    if (!io.WantCaptureMouse && io.MouseWheel != 0.0f && mouse) {
        lm::zoom_about(view, map.extent(), frame.viewport, mouse->x, mouse->y,
                       std::pow(wheel_zoom_ratio, static_cast<double>(io.MouseWheel)));
    }
}

// Zooms to the spot under the mouse, which stays at its pixel; where there is only sky, to the
// camera's target.
void turn_wheel(ViewState& views, const lm::MapData& data, const lm::MapRenderer& map,
                lm::ViewportPx viewport, lm::vec2 mouse, float steps,
                std::optional<WheelSpot>& wheel) {
    if (!wheel || wheel->mouse != mouse || wheel->viewport != viewport ||
        wheel->camera != seated_camera(views)) {
        wheel = WheelSpot{.spot = spot_at(views, data, map, viewport, mouse.x, mouse.y),
                          .mouse = mouse,
                          .viewport = viewport,
                          .camera = {}};
    }
    zoom_view(views, data, map, viewport,
              std::pow(wheel_zoom_ratio, static_cast<double>(steps)), wheel->spot);
    wheel->camera = seated_camera(views);
}

// The mouse on the 3D view.
void handle_orbit_input(ViewState& views, ControlsState& state, const lm::MapRenderer& map,
                        const FrameSize& frame, ViewDrags& drags) {
    const lm::ViewportPx viewport = frame.viewport;
    const ImGuiIO& io = ImGui::GetIO();
    const Followed left = follow(drags.orbit, ImGuiMouseButton_Left, frame);
    const Followed right = follow(drags.pan, ImGuiMouseButton_Right, frame);
    if (left.dragged()) {
        turn_view(views, state.map, map, viewport, left.dx, left.dy);
    }
    if (right.dragged()) {
        pan_view(views, state.map, map, viewport, right.dx, right.dy);
    }
    const std::optional<lm::vec2> mouse = mouse_pixel(frame);
    if (left.clicked && !state.hidden && mouse) {
        if (const auto spot = spot_at(views, state.map, map, viewport, mouse->x, mouse->y)) {
            click_ground(state, views, map, {spot->x, spot->y});
        }
    }
    if (!io.WantCaptureMouse && io.MouseWheel != 0.0f && mouse) {
        turn_wheel(views, state.map, map, viewport, *mouse, io.MouseWheel, drags.wheel);
    }
}

void handle_typed(ControlsState& state, ViewState& views, const std::string& typed) {
    for (const char character : typed) {
        if (before_flight(views) && character == '1') {
            views.flight.chosen = &lm::small_plane;
        } else if (before_flight(views) && character == '2') {
            views.flight.chosen = &lm::jet_plane;
        }
    }
    if (state.run.status.busy) {
        return;
    }
    for (const char character : typed) {
        if (character == '+') {
            set_pace(state, lm::faster_pace(state.run.pace_yr_per_s));
        } else if (character == '-') {
            set_pace(state, lm::slower_pace(state.run.pace_yr_per_s));
        } else if (character == '.') {
            step_action(state);
        }
    }
}

// Closes one thing: a list, which Dear ImGui has done by now, else the choice of a flight's
// start, else the message, else the pinned card, else the open panel; on a page the help, else the
// question, else the page. A card that gives way to the panel (probe_card.hpp) comes after it.
void handle_escape(ControlsState& state, ViewState& views) {
    if (state.list_was_open) {
        return;
    }
    if (views.flight.phase != FlightPhase::off) {
        give_up_start(state, views);
        return;
    }
    const bool page = state.open_page != Page::none;
    if (message_shown(state)) {
        close_message(state);
    } else if (last_box(state.places, "card") && !page) {  // or just opened over it
        state.pin.reset();
    } else if (page && state.open_panel == Panel::none) {
        if (state.question.waiting) {
            state.question.waiting = nullptr;
        } else {
            show_page(state, Page::none);
        }
    } else if (!state.hidden) {
        state.open_panel = Panel::none;
    }
}

void handle_flight_keys(ControlsState& state, ViewState& views, const lm::MapRenderer& map,
                        lm::ViewportPx viewport) {
    if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
        leave_flight(state, views, map, viewport);
        return;
    }
    if (ImGui::IsKeyPressed(ImGuiKey_F12, false)) {
        state.screenshot_requested = true;
    }
    views.flight.keys = {.left = ImGui::IsKeyDown(ImGuiKey_A),
                         .right = ImGui::IsKeyDown(ImGuiKey_D),
                         .down = ImGui::IsKeyDown(ImGuiKey_W),
                         .up = ImGui::IsKeyDown(ImGuiKey_S),
                         .more = ImGui::IsKeyDown(ImGuiKey_UpArrow),
                         .less = ImGui::IsKeyDown(ImGuiKey_DownArrow),
                         .nose_left = ImGui::IsKeyDown(ImGuiKey_Q),
                         .nose_right = ImGui::IsKeyDown(ImGuiKey_E)};
}

// The character that a key press types on the user's keyboard, such as '+', which Dear
// ImGui's names for keys do not give: it is Shift+1 on a Swiss keyboard. The number pad's +
// and - count too. 0 for a key without one.
char typed_character(const SDL_KeyboardEvent& key) {
    const SDL_Keycode typed = SDL_GetKeyFromScancode(key.scancode, key.mod, false);
    if (typed == SDLK_KP_PLUS) {
        return '+';
    }
    if (typed == SDLK_KP_MINUS) {
        return '-';
    }
    return typed < 128 ? static_cast<char>(typed) : '\0';
}

}  // namespace

std::optional<lm::vec2> mouse_pixel(const FrameSize& frame) {
    if (!ImGui::IsMousePosValid()) {
        return std::nullopt;
    }
    const ImVec2 mouse = ImGui::GetIO().MousePos;
    return lm::vec2{static_cast<double>(mouse.x) * frame.pixels_per_unit_x,
                    static_cast<double>(frame.viewport.height) -
                        static_cast<double>(mouse.y) * frame.pixels_per_unit_y};
}

void note_typed_key(std::string& typed, const SDL_KeyboardEvent& key) {
    if (!key.down || key.repeat || (key.mod & (SDL_KMOD_CTRL | SDL_KMOD_ALT)) != 0 ||
        ImGui::GetIO().WantTextInput) {
        return;
    }
    const char character = typed_character(key);
    if (character == '+' || character == '-' || character == '.' || character == '1' ||
        character == '2') {
        typed += character;
    }
}

void handle_keys(ControlsState& state, ViewState& views, const lm::MapRenderer& map,
                 lm::ViewportPx viewport, const std::string& typed) {
    if (in_flight(views)) {
        handle_flight_keys(state, views, map, viewport);
        return;
    }
    if (pressed_outside_text(ImGuiKey_Escape)) {
        handle_escape(state, views);
    }
    // F1, F3 and F12 type nothing, so they also work from a text field.
    if (ImGui::IsKeyPressed(ImGuiKey_F1, false)) {
        // A number being typed counts, as when its field is left in any other way: its panel
        // sees that once more before the help takes its place.
        ImGui::ClearActiveID();
        state.help_wanted = true;
    }
    if (state.open_page == Page::new_map) {
        return;
    }
    // On the page of worlds these act too, Ctrl+S also while a name is typed.
    if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_S)) {
        save_world(state);
    }
    if (ImGui::IsKeyPressed(ImGuiKey_F12, false)) {
        state.screenshot_requested = true;
    }
    if (state.open_page == Page::worlds) {
        return;
    }
    // A shortcut takes the key from a button that has the keyboard's focus, which Space
    // would press too. In a text field it does not fire.
    if (ImGui::Shortcut(ImGuiKey_Space, ImGuiInputFlags_RouteGlobal)) {
        toggle_run(state);
    }
    if (ImGui::Shortcut(ImGuiKey_H, ImGuiInputFlags_RouteGlobal)) {
        state.hidden = !state.hidden;
        give_up_start(state, views);
    }
    // Before what was typed: a 1 or 2 of the same frame chooses the plane.
    if (!state.hidden && pressed_outside_text(ImGuiKey_F)) {
        toggle_flight_choice(state, views);
    }
    handle_typed(state, views, typed);
    if (pressed_outside_text(ImGuiKey_V)) {
        switch_view(views,
                    views.mode == ViewMode::map_2d ? ViewMode::terrain_3d : ViewMode::map_2d,
                    state.map, map, viewport);
    }
    if (pressed_outside_text(ImGuiKey_N)) {
        north_up(views, state.map, map, viewport);
    }
    if (pressed_outside_text(ImGuiKey_Home)) {
        whole_map(views, state.map, map, viewport);
    }
    if (ImGui::IsKeyPressed(ImGuiKey_F3, false)) {
        state.show_numbers = !state.show_numbers;
    }
}

void handle_view_input(ViewState& views, ViewDrags& drags, ControlsState& state,
                       const lm::MapRenderer& map, const FrameSize& frame) {
    if (state.open_page != Page::none) {
        drags = {};
        return;
    }
    if (in_flight(views)) {
        drags = {};
        // Over the picture; the message of a problem has a button.
        if (!ImGui::GetIO().WantCaptureMouse) {
            ImGui::SetMouseCursor(ImGuiMouseCursor_None);
        }
        return;
    }
    if (views.mode == ViewMode::map_2d) {
        drags.orbit = {};
        drags.pan = {};
        handle_map_input(views, state, map, frame, drags.flat);
        return;
    }
    drags.flat = {};
    update_camera(views, state.map, map, frame.viewport);
    handle_orbit_input(views, state, map, frame, drags);
}
