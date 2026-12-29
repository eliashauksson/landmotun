#include "plane_choice.hpp"

#include <algorithm>
#include <cmath>
#include <format>
#include <optional>
#include <string>

#include <imgui.h>

#include "controls.hpp"
#include "core/view3d.hpp"
#include "flight_view.hpp"
#include "help.hpp"
#include "io/screenshot.hpp"
#include "panels.hpp"
#include "pictures.hpp"
#include "places.hpp"
#include "plane_models.hpp"
#include "render/gl_context.hpp"
#include "view_camera.hpp"

namespace {

constexpr ImVec2 picture_size(9.0f, 5.0f);  // font sizes
constexpr ImVec4 picture_back = rgb(98, 128, 158);
constexpr int finer = 3;  // drawn this many times larger, for smooth edges

struct PlaneCard {
    const char* place;
    const char* name;
    const lm::PlaneKind& kind;
    double eye_m;  // how far the picture's eye is from the plane, so that it fills the picture
};
constexpr PlaneCard cards[] = {
    {"planes/small plane", "small plane", lm::small_plane, 9.5},
    {"planes/jet", "jet", lm::jet_plane, 14.0},
};

// The plane heading north, seen from ahead on its left and from above, on the side of the sun.
void draw_picture(const PlaneCard& card, const lm::ModelRenderer& model, Pictures& pictures,
                  ImVec2 size) {
    const lm::ViewportPx pixels{std::max(static_cast<int>(std::lround(size.x)), 1),
                                std::max(static_cast<int>(std::lround(size.y)), 1)};
    const lm::ViewportPx drawn{finer * pixels.width, finer * pixels.height};
    lm::FreeCamera camera;
    camera.axes = lm::level_axes(140.0, -22.0);
    camera.eye = -card.eye_m * camera.axes.forward;
    const lm::OffscreenImage image = lm::draw_offscreen(drawn.width, drawn.height, true, [&] {
        lm::clear_framebuffer(drawn.width, drawn.height, picture_back.x, picture_back.y,
                              picture_back.z);
        lm::clear_reversed_depth();
        model.draw({.at = {}, .axes = lm::level_axes(0.0, 0.0)}, camera, drawn, 1.0, 0.0);
    });
    pictures.set(card.place, pixels.width, pixels.height,
                 lm::shrunk(lm::flip_rows(image.rgb, drawn.width, drawn.height, 3), drawn.width,
                            drawn.height, finer));
}

void centred_line(ImDrawList* draw, const std::string& text, float middle, float y,
                  ImGuiCol colour) {
    draw->AddText(ImVec2(middle - 0.5f * ImGui::CalcTextSize(text.c_str()).x, y),
                  ImGui::GetColorU32(colour), text.c_str());
}

// A button that holds the picture with the name and the speed below it.
bool card_button(const PlaneCard& card, bool lit, ImTextureID picture, ImVec2 size) {
    const float edge = ImGui::GetStyle().FramePadding.y;
    const float line = ImGui::GetTextLineHeight();
    const bool pressed = ImGui::InvisibleButton(
        card.place, ImVec2(size.x + 2.0f * edge, size.y + 2.0f * line + 4.0f * edge));
    const ImVec2 low = ImGui::GetItemRectMin();
    const ImVec2 high = ImGui::GetItemRectMax();
    const float round = ImGui::GetStyle().FrameRounding;
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(low, high,
                        ImGui::GetColorU32(lit                      ? ImGuiCol_ButtonActive
                                           : ImGui::IsItemHovered() ? ImGuiCol_ButtonHovered
                                                                    : ImGuiCol_Button),
                        round);
    draw->AddRect(low, high, ImGui::GetColorU32(ImGuiCol_Border), round);
    const ImVec2 at(low.x + edge, low.y + edge);
    draw->AddImage(picture, at, ImVec2(at.x + size.x, at.y + size.y));
    const float middle = 0.5f * (low.x + high.x);
    const float text = at.y + size.y + edge;
    centred_line(draw, card.name, middle, text, ImGuiCol_Text);
    centred_line(draw, speed_text(card.kind), middle, text + line,
                 lit ? ImGuiCol_Text : ImGuiCol_TextDisabled);
    return pressed;
}

}  // namespace

void plane_choice(ControlsState& state, ViewState& views, const PlaneModels& planes,
                  Pictures& pictures) {
    const std::optional<Box> fly = last_box(state.places, "view/fly");
    if (!before_flight(views) || !fly) {
        return;
    }
    const ImVec2 size(std::round(font_sizes(picture_size.x)),
                      std::round(font_sizes(picture_size.y)));
    // Beside "Fly", or beside the open panel, over which it lies where there is too little room.
    const std::optional<Box> before = last_box(state.places, "planes");
    const float width = before ? before->max.x - before->min.x : 0.0f;
    begin_place("planes",
                ImVec2(std::max(free_right(state), left_edge() + width),
                       fly->min.y - ImGui::GetStyle().WindowPadding.y),
                ImVec2(1.0f, 0.0f));
    ImGui::TextUnformatted("Choose a plane, then click the land");
    for (const PlaneCard& card : cards) {
        if (pictures.get(card.place) == ImTextureID_Invalid) {
            draw_picture(card, planes.of(card.kind), pictures, size);
        }
        if (&card != cards) {
            ImGui::SameLine();
        }
        if (card_button(card, views.flight.chosen == &card.kind, pictures.get(card.place), size)) {
            views.flight.chosen = &card.kind;
        }
        mark_explained(state.places, card.place, "view", "planes");
    }
    end_place(state.places, "planes");
}
