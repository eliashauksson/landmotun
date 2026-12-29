#include "flight_view.hpp"

#include <algorithm>
#include <cmath>
#include <format>
#include <optional>

#include <imgui.h>

#include "bar.hpp"
#include "controls.hpp"
#include "page.hpp"
#include "places.hpp"
#include "run_controls.hpp"
#include "view_camera.hpp"
#include "view_group.hpp"

namespace {

constexpr double crash_message_s = 1.5;
constexpr double longest_frame_s = 0.1;  // a longer one does not throw the plane
constexpr double km_h_per_m_s = 3.6;
constexpr float between_parts = 1.6f;  // font sizes, of the line
constexpr float crash_height = 0.4f;   // of the window's, from the top

void set_phase(ControlsState& state, ViewState& views, FlightPhase phase) {
    views.flight.phase = phase;
    state.run.held = phase == FlightPhase::waiting || in_flight(views);
    if (phase != FlightPhase::flying) {
        views.flight.ahead.reset();
    }
}

// The camera raised as far as its eye needs to stay over the ground.
lm::FreeCamera seated(lm::FreeCamera camera, const ViewState& views, const lm::MapData& map,
                      const lm::MapRenderer& renderer) {
    if (const auto ground = ground_shown(views, map, renderer, {camera.eye.x, camera.eye.y})) {
        camera.eye.z += lm::eye_lift(camera, views.exaggeration * *ground);
    }
    return camera;
}

// Behind the plane, now and a little later.
void place_eye(ViewState& views, const lm::MapData& map, const lm::MapRenderer& renderer) {
    FlightView& flight = views.flight;
    flight.camera =
        seated(lm::chase_camera(flight.plane, views.exaggeration), views, map, renderer);
    flight.ahead = seated(lm::camera_ahead(flight.plane, flight.keys, views.exaggeration), views,
                          map, renderer);
}

// Level over a place, at cruising speed, in the plane that was chosen.
void take_off(ControlsState& state, ViewState& views, const lm::MapRenderer& map,
              lm::WorldPoint place, double heading_rad) {
    FlightView& flight = views.flight;
    flight.ground_m = ground_shown(views, state.map, map, place);
    flight.plane = lm::start_flight(
        {place.x, place.y, flight.ground_m.value_or(0.0) + flight.chosen->start_over_ground_m},
        heading_rad, *flight.chosen);
    flight.paused = false;
    set_phase(state, views, FlightPhase::flying);
    place_eye(views, state.map, map);
}

// One frame in the air, or of the message.
void move_plane(ControlsState& state, ViewState& views, const lm::MapRenderer& map) {
    FlightView& flight = views.flight;
    const double frame_s = ImGui::GetIO().DeltaTime;
    if (flight.phase == FlightPhase::crashed) {
        flight.message_left_s -= frame_s;
        if (flight.message_left_s <= 0.0) {
            const lm::Flight& plane = flight.plane;
            take_off(state, views, map, {plane.at.x, plane.at.y}, lm::heading_rad(plane));
        }
        return;
    }
    const double flown_s = std::min(frame_s, longest_frame_s);
    flight.propeller_rad = lm::propeller_after(flight.propeller_rad, flight.plane.motor, flown_s);
    const bool crashed =
        lm::fly(flight.plane, flight.keys, flown_s,
                [&](lm::WorldPoint place) {
                    return flight.ground_m = ground_shown(views, state.map, map, place);
                });
    place_eye(views, state.map, map);
    if (crashed) {
        flight.message_left_s = crash_message_s;
        set_phase(state, views, FlightPhase::crashed);
    }
}

void crash_message(ControlsState& state) {
    const ImGuiViewport* window = ImGui::GetMainViewport();
    begin_place("crash",
                ImVec2(window->WorkPos.x + 0.5f * window->WorkSize.x,
                       window->WorkPos.y + crash_height * window->WorkSize.y),
                ImVec2(0.5f, 0.5f), 0.0f, 0.0f, ImGuiWindowFlags_NoInputs);
    ImGui::TextUnformatted("Crashed. Back in the air in a moment");
    end_place(state.places, "crash");
}

}  // namespace

bool in_flight(const ViewState& views) {
    return views.flight.phase == FlightPhase::flying ||
           views.flight.phase == FlightPhase::crashed;
}

bool before_flight(const ViewState& views) {
    return views.flight.phase == FlightPhase::choosing ||
           views.flight.phase == FlightPhase::waiting;
}

void toggle_flight_choice(ControlsState& state, ViewState& views) {
    if (views.flight.phase == FlightPhase::off) {
        set_phase(state, views, FlightPhase::choosing);
    } else {
        give_up_start(state, views);
    }
}

void give_up_start(ControlsState& state, ViewState& views) {
    if (!in_flight(views)) {
        set_phase(state, views, FlightPhase::off);
    }
}

void choose_start(ControlsState& state, ViewState& views, const lm::MapRenderer& map,
                  lm::WorldPoint place) {
    if (views.flight.phase != FlightPhase::choosing ||
        !ground_shown(views, state.map, map, place)) {
        return;
    }
    views.flight.start = place;
    views.flight.start_heading_rad = views.mode == ViewMode::terrain_3d
                                         ? views.camera.azimuth_deg * lm::radians_per_degree
                                         : 0.0;
    pause_run(state);
    set_phase(state, views, FlightPhase::waiting);
}

void leave_flight(ControlsState& state, ViewState& views, const lm::MapRenderer& map,
                  lm::ViewportPx viewport) {
    if (in_flight(views)) {
        const lm::Flight& plane = views.flight.plane;
        show_place(views, state.map, map, viewport,
                   lm::place_ahead(plane, lm::shown_extent(map.extent())),
                   lm::heading_rad(plane) / lm::radians_per_degree);
        views.flight.keys = {};
    }
    set_phase(state, views, FlightPhase::off);
}

void fly_on(ControlsState& state, ViewState& views, const lm::MapRenderer& map,
            lm::ViewportPx viewport, SDL_Window* window) {
    FlightView& flight = views.flight;
    if (state.open_page != Page::none) {
        leave_flight(state, views, map, viewport);
    }
    if (flight.phase == FlightPhase::waiting) {
        // By then its last picture is on screen. The steps shown can still be fewer than those
        // made, for good, if that picture failed.
        if (state.run.status.idle) {
            switch_view(views, ViewMode::terrain_3d, state.map, map, viewport);
            take_off(state, views, map, flight.start, flight.start_heading_rad);
        }
    } else if (in_flight(views)) {
        flight.paused = (SDL_GetWindowFlags(window) & SDL_WINDOW_INPUT_FOCUS) == 0;
        if (flight.paused) {
            flight.ahead.reset();
        } else {
            move_plane(state, views, map);
        }
    }
}

void flight_line(ControlsState& state, ViewState& views) {
    FlightView& flight = views.flight;
    // Falling over after a steep climb takes the angle past the stall for a moment without S too.
    const bool let_go = lm::stalled(flight.plane) && flight.keys.up;
    flight.line = std::format("{}{}motor {:3.0f} %   speed {:3.0f} km/h   above ground {:>6}",
                              flight.paused ? "paused   " : "",
                              let_go ? "stalled: let go of S   " : "",
                              100.0 * flight.plane.motor,
                              km_h_per_m_s * flight.plane.speed_m_s,
                              flight.ground_m
                                  ? std::format("{:.0f} m", flight.plane.at.z - *flight.ground_m)
                                  : "-");
    begin_bar(ImGuiWindowFlags_NoInputs);
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(flight.line.c_str());
    ImGui::SameLine(0.0f, font_sizes(between_parts));
    const float size = ImGui::GetFrameHeight();
    const ImVec2 low = ImGui::GetCursorScreenPos();
    compass_needle(ImGui::GetWindowDrawList(),
                   ImVec2(low.x + 0.5f * size, low.y + 0.5f * size), 0.5f * size,
                   lm::heading_rad(flight.plane) / lm::radians_per_degree);
    ImGui::Dummy(ImVec2(size, size));
    ImGui::SameLine(0.0f, font_sizes(between_parts));
    ImGui::TextUnformatted("Esc ends the flight");
    end_place(state.places, "bar");
    if (flight.phase == FlightPhase::crashed) {
        crash_message(state);
    }
}

std::string plane_text(const lm::PlaneKind& kind) {
    return &kind == &lm::jet_plane ? "the jet" : "the small plane";
}

std::string speed_text(const lm::PlaneKind& kind) {
    return std::format("{:.0f} km/h",
                       10.0 * std::round(km_h_per_m_s * kind.cruise_speed_m_s / 10.0));
}

void flight_tooltip(const ViewState& views) {
    if (ImGui::GetIO().WantCaptureMouse || !ImGui::IsMousePosValid()) {
        return;
    }
    if (views.flight.phase == FlightPhase::choosing) {
        ImGui::SetTooltip("click the land to start in %s", plane_text(*views.flight.chosen).c_str());
    } else if (views.flight.phase == FlightPhase::waiting) {
        ImGui::SetTooltip("waiting for the time step to finish");
    }
}
