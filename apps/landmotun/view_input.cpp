#include "view_input.hpp"

#include <cmath>

#include <imgui_internal.h>  // ClearActiveID

#include "bar.hpp"
#include "core/view3d.hpp"
#include "message_box.hpp"
#include "panels.hpp"
#include "run_controls.hpp"

namespace {

// The mouse position in View2D's framebuffer pixels (y up), or nothing while
// the mouse is outside the window. ImGui reports it in window units with y
// down; the two units differ on a scaled display, by frame.pixels_per_unit.
struct PixelPoint {
    double x = 0.0;
    double y = 0.0;
};

std::optional<PixelPoint> mouse_pixel(const FrameSize& frame) {
    if (!ImGui::IsMousePosValid()) {
        return std::nullopt;
    }
    const ImVec2 mouse = ImGui::GetIO().MousePos;
    return PixelPoint{static_cast<double>(mouse.x) * frame.pixels_per_unit_x,
                      static_cast<double>(frame.viewport.height) -
                          static_cast<double>(mouse.y) * frame.pixels_per_unit_y};
}

// Whether a drag with button moves the view this frame. It starts on the map,
// not on a panel, and then carries on wherever the mouse goes. Also false on the
// first frame, whose movement came before the button went down.
bool update_drag(bool& dragging, ImGuiMouseButton button) {
    const bool pressed = ImGui::IsMouseClicked(button);
    if (pressed && !ImGui::GetIO().WantCaptureMouse) {
        dragging = true;
    }
    if (!ImGui::IsMouseDown(button)) {
        dragging = false;
    }
    return dragging && !pressed;
}

// The mouse on the 2D map.
void handle_map_input(lm::View2D& view, const lm::MapExtent& extent, const FrameSize& frame,
                      bool& dragging) {
    const ImGuiIO& io = ImGui::GetIO();
    if (update_drag(dragging, ImGuiMouseButton_Left)) {
        lm::pan_by_pixels(view, static_cast<double>(io.MouseDelta.x) * frame.pixels_per_unit_x,
                          -static_cast<double>(io.MouseDelta.y) * frame.pixels_per_unit_y);
    }
    if (!io.WantCaptureMouse && io.MouseWheel != 0.0f) {
        if (const auto mouse = mouse_pixel(frame)) {
            lm::zoom_about(view, extent, frame.viewport, mouse->x, mouse->y,
                           std::pow(wheel_zoom_ratio, static_cast<double>(io.MouseWheel)));
        }
    }
}

// The mouse on the 3D view.
void handle_orbit_input(ViewState& views, const ControlsState& state,
                        const lm::MapRenderer& map, const FrameSize& frame, ViewDrags& drags) {
    const lm::ViewportPx viewport = frame.viewport;
    const ImGuiIO& io = ImGui::GetIO();
    // In framebuffer pixels, y up.
    const double dx = static_cast<double>(io.MouseDelta.x) * frame.pixels_per_unit_x;
    const double dy = -static_cast<double>(io.MouseDelta.y) * frame.pixels_per_unit_y;
    if (update_drag(drags.orbit, ImGuiMouseButton_Left)) {
        lm::orbit_by_pixels(views.camera, viewport, dx, dy);
    }
    if (update_drag(drags.pan, ImGuiMouseButton_Right)) {
        const auto before = views.camera.target;
        lm::pan_orbit(views.camera, lm::shown_extent(map.extent()), viewport, dx, dy);
        // Not for a button held still or pushing against the map's edge, where
        // the target would follow a run.
        if (views.camera.target != before) {
            seat_target(views, state.map);
        }
    }
    if (!io.WantCaptureMouse && io.MouseWheel != 0.0f) {
        lm::zoom_orbit(views.camera, camera_limits(views, map, viewport),
                       std::pow(wheel_zoom_ratio, static_cast<double>(io.MouseWheel)));
    }
}

void handle_typed(ControlsState& state, const std::string& typed) {
    if (state.run.status.busy) {
        return;
    }
    for (const char character : typed) {
        if (character == '+') {
            set_pace(state, lm::faster_pace(state.run.pace_yr_per_s));
        } else if (character == '-') {
            set_pace(state, lm::slower_pace(state.run.pace_yr_per_s));
        } else {
            step_action(state);
        }
    }
}

// Closes one thing: a list, which Dear ImGui has done by now, else the message, else the open
// panel.
void handle_escape(ControlsState& state) {
    if (state.list_was_open) {
        return;
    }
    if (message_shown(state)) {
        close_message(state);
    } else if (!state.hidden) {
        state.open_panel = Panel::none;
    }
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

void note_typed_key(std::string& typed, const SDL_KeyboardEvent& key) {
    if (!key.down || key.repeat || (key.mod & (SDL_KMOD_CTRL | SDL_KMOD_ALT)) != 0 ||
        ImGui::GetIO().WantTextInput) {
        return;
    }
    const char character = typed_character(key);
    if (character == '+' || character == '-' || character == '.') {
        typed += character;
    }
}

void handle_keys(ControlsState& state, ViewState& views, ViewDrags& drags,
                 const lm::MapRenderer& map, lm::ViewportPx viewport, const std::string& typed) {
    // A shortcut takes the key from a button that has the keyboard's focus, which Space
    // would press too. In a text field it does not fire.
    if (ImGui::Shortcut(ImGuiKey_Space, ImGuiInputFlags_RouteGlobal)) {
        toggle_run(state);
    }
    if (ImGui::Shortcut(ImGuiKey_H, ImGuiInputFlags_RouteGlobal)) {
        state.hidden = !state.hidden;
    }
    handle_typed(state, typed);
    if (!ImGui::GetIO().WantTextInput && ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
        handle_escape(state);
    }
    if (!ImGui::GetIO().WantTextInput && ImGui::IsKeyPressed(ImGuiKey_V, false)) {
        switch_view(views,
                    views.mode == ViewMode::map_2d ? ViewMode::terrain_3d : ViewMode::map_2d,
                    state.map, map, viewport);
        drags = {};
    }
    if (!ImGui::GetIO().WantTextInput && ImGui::IsKeyPressed(ImGuiKey_N, false)) {
        north_up(views);
    }
    if (!ImGui::GetIO().WantTextInput && ImGui::IsKeyPressed(ImGuiKey_Home, false)) {
        whole_map(views, state.map, map, viewport);
    }
    if (!ImGui::GetIO().WantTextInput && ImGui::IsKeyPressed(ImGuiKey_F12, false)) {
        state.screenshot_requested = true;
    }
    // F1 types nothing, so it also works from the help's search box.
    if (ImGui::IsKeyPressed(ImGuiKey_F1, false)) {
        // A number being typed counts, as when its field is left in any other way: its panel
        // sees that once more before the help takes its place.
        ImGui::ClearActiveID();
        state.help_wanted = true;
    }
}

std::optional<lm::WorldPoint> handle_view_input(ViewState& views, ViewDrags& drags,
                                                const ControlsState& state,
                                                const lm::MapRenderer& map,
                                                const FrameSize& frame) {
    if (views.mode == ViewMode::map_2d) {
        drags.orbit = false;
        drags.pan = false;
        handle_map_input(views.flat, map.extent(), frame, drags.flat);
        // After the input, so the probe uses the view this frame is drawn with.
        if (!ImGui::GetIO().WantCaptureMouse) {
            if (const auto mouse = mouse_pixel(frame)) {
                return lm::pixel_to_world(views.flat, frame.viewport, mouse->x, mouse->y);
            }
        }
        return std::nullopt;
    }
    drags.flat = false;
    update_camera(views, state.map, map, frame.viewport);
    handle_orbit_input(views, state, map, frame, drags);
    return std::nullopt;
}
