#include "view_input.hpp"

#include <cmath>

#include <imgui.h>

#include "core/view3d.hpp"

namespace {

// The mouse position in View2D's framebuffer pixels (y up), or nothing while
// the mouse is outside the window. ImGui reports it in window units with y
// down; the two units differ on a scaled display, by pixels_per_unit.
struct PixelPoint {
    double x = 0.0;
    double y = 0.0;
};

std::optional<PixelPoint> mouse_pixel(lm::ViewportPx viewport, double pixels_per_unit_x,
                                      double pixels_per_unit_y) {
    if (!ImGui::IsMousePosValid()) {
        return std::nullopt;
    }
    const ImVec2 mouse = ImGui::GetIO().MousePos;
    return PixelPoint{static_cast<double>(mouse.x) * pixels_per_unit_x,
                      static_cast<double>(viewport.height) -
                          static_cast<double>(mouse.y) * pixels_per_unit_y};
}

// Mouse and keyboard on the 2D map.
void handle_map_input(lm::View2D& view, const lm::MapExtent& extent, lm::ViewportPx viewport,
                      double pixels_per_unit_x, double pixels_per_unit_y, bool& dragging) {
    const ImGuiIO& io = ImGui::GetIO();
    // WantCaptureMouse: the mouse belongs to a panel. A drag that began on the
    // map carries on wherever the mouse goes.
    const bool pressed = ImGui::IsMouseClicked(ImGuiMouseButton_Left);
    if (pressed && !io.WantCaptureMouse) {
        dragging = true;
    }
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
        dragging = false;
    }
    // Not on the first frame: that movement came before the button went down.
    if (dragging && !pressed) {
        lm::pan_by_pixels(view, static_cast<double>(io.MouseDelta.x) * pixels_per_unit_x,
                          -static_cast<double>(io.MouseDelta.y) * pixels_per_unit_y);
    }
    if (!io.WantCaptureMouse && io.MouseWheel != 0.0f) {
        if (const auto mouse = mouse_pixel(viewport, pixels_per_unit_x, pixels_per_unit_y)) {
            // Each wheel step is the same ratio; a touchpad sends fractions.
            lm::zoom_about(view, extent, viewport, mouse->x, mouse->y,
                           std::pow(1.1, static_cast<double>(io.MouseWheel)));
        }
    }
    if (!io.WantTextInput && ImGui::IsKeyPressed(ImGuiKey_Home, false)) {
        view = lm::fit_view(extent, viewport);
    }
}

// Whether a drag with button is going on. As in 2D: it starts on the map, not on
// a panel, and then carries on wherever the mouse goes. Also false on the first
// frame, whose movement came before the button went down.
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

// Mouse and keyboard on the 3D view.
void handle_orbit_input(ViewState& views, const lm::Field2D<double>& surface,
                        const lm::MapRenderer& map, lm::ViewportPx viewport,
                        double pixels_per_unit_x, double pixels_per_unit_y, OrbitDrags& drags) {
    const ImGuiIO& io = ImGui::GetIO();
    // In framebuffer pixels, y up.
    const double dx = static_cast<double>(io.MouseDelta.x) * pixels_per_unit_x;
    const double dy = -static_cast<double>(io.MouseDelta.y) * pixels_per_unit_y;
    if (update_drag(drags.orbit, ImGuiMouseButton_Left)) {
        lm::orbit_by_pixels(views.camera, viewport, dx, dy);
    }
    if (update_drag(drags.pan, ImGuiMouseButton_Right)) {
        const auto before = views.camera.target;
        lm::pan_orbit(views.camera, map.extent(), viewport, dx, dy);
        // Not for a button held still or pushing against the map's edge, where
        // the target would follow a run.
        if (views.camera.target != before) {
            seat_target(views, surface, map.extent());
        }
    }
    if (!io.WantCaptureMouse && io.MouseWheel != 0.0f) {
        const double aspect = static_cast<double>(viewport.width) / viewport.height;
        const lm::OrbitLimits limits = lm::orbit_limits(
            map.extent(),
            lm::shown_heights({map.min_elevation_m(), map.max_elevation_m()}, views.exaggeration),
            aspect);
        lm::zoom_orbit(views.camera, limits,
                       std::pow(1.1, static_cast<double>(io.MouseWheel)));
    }
    if (!io.WantTextInput && ImGui::IsKeyPressed(ImGuiKey_Home, false)) {
        fit_camera(views, surface, map, viewport);
    }
}

}  // namespace

void handle_keys(ControlsState& state, ViewState& views, ViewDrags& drags) {
    if (views.has_depth && !ImGui::GetIO().WantTextInput &&
        ImGui::IsKeyPressed(ImGuiKey_V, false)) {
        views.mode = views.mode == ViewMode::map_2d ? ViewMode::terrain_3d : ViewMode::map_2d;
        drags = {};
    }
    if (!ImGui::GetIO().WantTextInput && ImGui::IsKeyPressed(ImGuiKey_F12, false)) {
        state.screenshot_requested = true;
    }
    // F1 types nothing, so it also works from the help's search box.
    if (ImGui::IsKeyPressed(ImGuiKey_F1, false)) {
        state.help.open = !state.help.open;
    }
}

std::optional<lm::WorldPoint> handle_view_input(ViewState& views, ViewDrags& drags,
                                                const lm::Field2D<double>& surface,
                                                const lm::MapRenderer& map,
                                                const FrameSize& frame) {
    if (views.mode == ViewMode::map_2d) {
        drags.orbit = {};
        handle_map_input(views.flat, map.extent(), frame.viewport, frame.pixels_per_unit_x,
                         frame.pixels_per_unit_y, drags.flat);
        // After the input, so the probe uses the view this frame is drawn with.
        if (!ImGui::GetIO().WantCaptureMouse) {
            if (const auto mouse = mouse_pixel(frame.viewport, frame.pixels_per_unit_x,
                                               frame.pixels_per_unit_y)) {
                return lm::pixel_to_world(views.flat, frame.viewport, mouse->x, mouse->y);
            }
        }
        return std::nullopt;
    }
    drags.flat = false;
    update_camera(views, surface, map, frame.viewport);
    handle_orbit_input(views, surface, map, frame.viewport, frame.pixels_per_unit_x,
                       frame.pixels_per_unit_y, drags.orbit);
    return std::nullopt;
}

void update_camera(ViewState& views, const lm::Field2D<double>& surface,
                   const lm::MapRenderer& map, lm::ViewportPx viewport) {
    if (views.mode != ViewMode::terrain_3d) {
        return;
    }
    if (!views.camera_fitted) {
        fit_camera(views, surface, map, viewport);
    }
    views.camera.target.z = lm::shown_height(views.target_level_m, views.exaggeration);
}
