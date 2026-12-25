#include "numbers.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <optional>
#include <string>

#include <imgui.h>

#include "controls.hpp"
#include "core/number_text.hpp"
#include "core/terrain_lod.hpp"
#include "help.hpp"
#include "places.hpp"
#include "probe_card.hpp"
#include "session/pace.hpp"

namespace {

// In font sizes.
constexpr float width = 24.0f;
constexpr float names_width = 5.5f;

template <typename... Values>
std::string text(const char* format, Values... values) {
    char shown[160];
    std::snprintf(shown, sizeof shown, format, values...);
    return shown;
}

std::string distance_text(double metres) {
    return metres < 1000.0 ? text("%.0f m", metres) : text("%.4g km", metres / 1000.0);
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
        return lod.floor_level == 0 ? "cells only: they are as fine as detail gets"
                                    : "cells only at this distance";
    }
    if (views.drawn.no_room_on_gpu) {
        return "cells only: the GPU could not hold detail";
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
    return text("detail to %.*f m", decimals, spacing_m) +
           (detail.settled() ? ", made up between the cells"
            : detail.full()  ? " here: no room for more in this view"
                             : " here, more coming");
}

std::string ground_text(const ViewState& views, const lm::MapRenderer& renderer,
                        lm::ViewportPx viewport) {
    const lm::MapExtent& extent = renderer.extent();
    const lm::LodView lod = lm::lod_view(
        views.camera, extent, lm::drawn_heights(renderer, views.exaggeration), viewport);
    return cells_text(lod, extent) + "; " + detail_text(views, lod, extent);
}

std::string lakes_text(const lm::LakeSummary& lakes) {
    return lakes.cells == 0
               ? "none"
               : lm::years_text(static_cast<double>(lakes.cells)) +
                     text(" cells, %.4g km²\nup to %.1f m deep", lakes.area_m2 / 1e6,
                          lakes.max_depth_m);
}

// Where the camera looks: "north-east (35°), 30° down".
std::string looks_text(const lm::OrbitCamera& camera) {
    constexpr std::array directions{"north", "north-east", "east", "south-east",
                                    "south", "south-west", "west", "north-west"};
    const auto nearest =
        static_cast<std::size_t>(std::lround(camera.azimuth_deg / 45.0)) % directions.size();
    return std::string(directions[nearest]) +
           text(" (%.0f°), %.0f° down", camera.azimuth_deg, camera.elevation_deg);
}

void view_rows(const ControlsState& state, const ViewState& views,
               const lm::MapRenderer& renderer, lm::ViewportPx viewport) {
    const double fps = static_cast<double>(ImGui::GetIO().Framerate);  // of recent frames
    value_row("speed", text("%.0f fps, %.1f ms a frame", fps, fps > 0.0 ? 1000.0 / fps : 0.0));
    if (views.mode == ViewMode::map_2d) {
        value_row("pixel", text("%.4g m wide", views.flat.metres_per_pixel));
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
    value_row("steps", lm::years_text(static_cast<double>(last.steps)));
    value_row("step", text("%.0f ms", 1000.0 * last.step_s));
    value_row("picture",
              text("%.0f ms: copy %.0f, water %.0f, detail %.0f (%zu tiles), upload %.0f",
                   1000.0 * (last.copy_s + last.water_s + last.detail_s + last.upload_s),
                   1000.0 * last.copy_s, 1000.0 * last.water_s, 1000.0 * last.detail_s,
                   last.tiles, 1000.0 * last.upload_s));
}

void map_rows(const lm::MapRenderer& renderer) {
    const lm::MapExtent& extent = renderer.extent();
    value_row("cells", text("%d x %d, ", extent.nx, extent.ny) + lm::number_text(extent.dx) +
                           " m each");
    value_row("heights", text("%.1f to %.1f m", renderer.min_elevation_m(),
                              renderer.max_elevation_m()));
}

// Whether there is room left of the open panel, also for a pinned card that would have it
// without the numbers.
bool have_room(const ControlsState& state) {
    const float left = ImGui::GetMainViewport()->WorkPos.x + place_gap();
    const float right = left + font_sizes(width);
    const float limit = free_right(state);
    if (right > limit) {
        return false;
    }
    if (!state.pin) {
        return true;
    }
    const std::optional<Box> panel = last_box(state.places, "panel");
    const float without = panel ? panel->max.x + place_gap() : left;
    const float with = std::max(without, right + place_gap());
    return with + least_card_width() <= limit || without + least_card_width() > limit;
}

}  // namespace

void numbers(ControlsState& state, const ViewState& views, const lm::MapRenderer& renderer,
             lm::ViewportPx viewport) {
    if (!state.show_numbers || !have_room(state)) {
        return;
    }
    begin_place("numbers",
                ImVec2(ImGui::GetMainViewport()->WorkPos.x + place_gap(),
                       edge_below(state.places, "legend")),
                ImVec2(0.0f, 0.0f), font_sizes(width));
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
    explain("view", "numbers", "F3");
    end_place(state.places, "numbers");
}
