#include "numbers.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <optional>
#include <string>

#include <imgui.h>

#include "controls.hpp"
#include "core/number_text.hpp"
#include "core/terrain_lod.hpp"
#include "help.hpp"
#include "places.hpp"
#include "probe_card.hpp"

namespace {

// In font sizes.
constexpr float width = 24.0f;
constexpr float names_width = 5.5f;
constexpr float least_height = 4.0f;  // in a window too low for them

std::string distance_text(double metres) {
    return metres < 1000.0 ? std::format("{:.0f} m", metres) : std::format("{:.4g} km", metres / 1000.0);
}

// How far 3D draws every cell.
std::string cells_text(const lm::LodView& lod, const lm::MapExtent& extent) {
    if (lod.top_level == 0) {
        return "every cell";
    }
    const int of_cells = lm::finest_level(lod, extent);
    // Beyond it, vertices slide to the next level's, every second cell.
    return of_cells == 0
               ? "every cell within " + distance_text(lm::slide_start * lod.range0_m)
               : "every " + std::to_string(1 << of_cells) + " cells at its finest";
}

// How fine 3D draws the ground between them.
std::string detail_text(const ViewState& views, lm::LodView lod, const lm::MapExtent& extent) {
    if (!views.detail) {
        return "cells only: detail is off";
    }
    // The finest level that this view asks for.
    lod.floor_level = lm::detail_finest_level(extent.dx);
    const int wanted = lm::finest_level(lod, extent);
    if (wanted >= 0) {
        return lod.floor_level == 0 ? "cells only: they are already as fine as detail gets"
                                    : "cells only at this distance";
    }
    if (views.drawn.no_room_on_gpu) {
        return "cells only: graphics card memory is full";
    }
    // While tiles are missing, what is drawn nearest to the eye.
    const lm::DetailStats& detail = views.drawn.detail;
    const int shown = detail.settled() ? wanted : std::max(wanted, detail.near_level);
    if (shown >= 0) {
        return detail.full() ? "cells only here: no room for detail in this view"
                             : "cells only, detail coming";
    }
    const double spacing_m = std::ldexp(extent.dx, shown);
    const int decimals = spacing_m < 1.0 ? 2 : spacing_m < 10.0 ? 1 : 0;
    return std::format("detail to {:.{}f} m", spacing_m, decimals) +
           (detail.settled() ? ", made up between the cells"
            : detail.full()  ? " here: no room for more in this view"
                             : " here, more coming");
}

std::string ground_text(const ViewState& views, const lm::MapRenderer& renderer,
                        lm::ViewportPx viewport) {
    const lm::MapExtent& extent = renderer.extent();
    const lm::LodView lod = lod_of(views, renderer, viewport);
    return cells_text(lod, extent) + "; " + detail_text(views, lod, extent);
}

std::string lakes_text(const lm::LakeSummary& lakes) {
    return lakes.cells == 0
               ? "none"
               : lm::grouped_text(static_cast<double>(lakes.cells)) +
                     std::format(" cells, {:.4g} km²\nup to {:.1f} m deep", lakes.area_m2 / 1e6,
                                 lakes.max_depth_m);
}

// Where the camera looks: "north-east (35°), 30° down".
std::string looks_text(const lm::OrbitCamera& camera) {
    // FlowDirection goes round from the north, its 1.
    const auto nearest =
        static_cast<lm::FlowDirection>(1 + std::lround(camera.azimuth_deg / 45.0) % 8);
    return lm::flow_direction_name(nearest) +
           std::format(" ({:.0f}°), {:.0f}° down", camera.azimuth_deg, camera.elevation_deg);
}

void view_rows(const ControlsState& state, const ViewState& views,
               const lm::MapRenderer& renderer, lm::ViewportPx viewport) {
    const double fps = static_cast<double>(ImGui::GetIO().Framerate);  // of recent frames
    value_row("speed", std::format("{:.0f} fps, {:.1f} ms a frame", fps, fps > 0.0 ? 1000.0 / fps : 0.0));
    if (views.mode == ViewMode::map_2d) {
        value_row("pixel", std::format("{:.4g} m wide", views.flat.metres_per_pixel));
    } else {
        value_row("ground", ground_text(views, renderer, viewport));
        value_row("looks", looks_text(views.camera));
        value_row("distance", distance_text(views.camera.distance_m));
    }
    value_row("lakes", lakes_text(state.map.lakes));
}

// How long the last step and its picture took.
void run_rows(const RunState& run) {
    if (!run.last) {
        value_row("steps", "none yet");
        return;
    }
    const LastPicture& last = *run.last;
    const double upload_s = last.texels_s + last.upload_s;
    value_row("steps", lm::grouped_text(static_cast<double>(last.steps)));
    value_row("step", std::format("{:.0f} ms", 1000.0 * last.step_s));
    value_row("picture",
              std::format("{:.0f} ms: copy {:.0f}, water {:.0f}, detail {:.0f} ({} tiles), "
                          "upload {:.0f}",
                   1000.0 * (last.copy_s + last.water_s + last.detail_s + upload_s),
                   1000.0 * last.copy_s, 1000.0 * last.water_s, 1000.0 * last.detail_s,
                   last.tiles, 1000.0 * upload_s));
}

void map_rows(const lm::MapRenderer& renderer) {
    const lm::MapExtent& extent = renderer.extent();
    value_row("cells", std::format("{} x {}, ", extent.nx, extent.ny) + lm::number_text(extent.dx) +
                           " m each");
    value_row("heights", std::format("{:.1f} to {:.1f} m", renderer.min_elevation_m(),
                              renderer.max_elevation_m()));
}

// Whether there is room left of the open panel, also for a pinned card that would have it
// without the numbers.
bool have_room(const ControlsState& state) {
    const float left = left_edge();
    const float right = left + font_sizes(width);
    const float limit = free_right(state);
    if (right > limit) {
        return false;
    }
    if (!state.pin) {
        return true;
    }
    return right + place_gap() + least_card_width() <= limit ||
           left + least_card_width() > limit;
}

}  // namespace

void numbers(ControlsState& state, const ViewState& views, const lm::MapRenderer& renderer,
             lm::ViewportPx viewport) {
    if (!state.show_numbers || !have_room(state)) {
        return;
    }
    // They end above the bar; long messages make them scroll.
    const float top = edge_below(state.places, "legend");
    begin_place("numbers", ImVec2(left_edge(), top), ImVec2(0.0f, 0.0f), font_sizes(width),
                std::max(edge_above(state.places, "bar") - top, font_sizes(least_height)));
    ImGui::BeginGroup();
    if (begin_rows("view", names_width)) {
        view_rows(state, views, renderer, viewport);
        end_rows();
    }
    ImGui::Separator();
    if (begin_rows("run", names_width)) {
        run_rows(state.run);
        end_rows();
    }
    ImGui::Separator();
    if (begin_rows("map", names_width)) {
        map_rows(renderer);
        end_rows();
    }
    if (!state.messages.empty()) {
        ImGui::Separator();
        if (begin_rows("messages", names_width)) {
            for (const std::string& message : state.messages) {
                value_row(&message == &state.messages.front() ? "messages" : "", message);
            }
            end_rows();
        }
    }
    ImGui::EndGroup();
    explain("view", "numbers");
    end_place(state.places, "numbers");
}
