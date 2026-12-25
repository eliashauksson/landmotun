#include "colours.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <string>

#include <imgui.h>

#include "controls.hpp"
#include "core/colour_scales.hpp"
#include "core/number_text.hpp"
#include "help.hpp"
#include "places.hpp"
#include "render/map_view.hpp"
#include "session/legend.hpp"
#include "session/pace.hpp"
#include "view_camera.hpp"

namespace {

// In font sizes.
constexpr float sample_width = 1.2f;
constexpr float sample_height = 0.8f;
constexpr float sample_space = 0.5f;  // beside it
constexpr float reason_space = 1.0f;
constexpr float slider_width = 15.0f;
constexpr float legend_width = 15.0f;
constexpr float bar_height = 0.5f;
constexpr float legend_text = 0.85f;  // of the font

constexpr const char* no_room = "no room on the graphics card";

struct GroundChoice {
    lm::GroundColour colour;
    const char* name;
    const char* key;  // of its help entry; its place is "colours/<key>"
};
// In the list's order.
constexpr std::array choices{
    GroundChoice{lm::GroundColour::natural, "Natural", "natural"},
    GroundChoice{lm::GroundColour::sediment, "Sediment", "sediment"},
    GroundChoice{lm::GroundColour::hardness, "Rock hardness", "hardness"},
    GroundChoice{lm::GroundColour::uplift, "Uplift", "uplift"},
    GroundChoice{lm::GroundColour::area, "Drainage area", "area"},
};
static_assert(choices.size() == lm::ground_colours.size());

const GroundChoice& choice_of(lm::GroundColour colour) {
    return *std::ranges::find(choices, colour, &GroundChoice::colour);
}

float font_sizes(float count) { return count * ImGui::GetFontSize(); }

// Where a name begins, after its sample.
float name_at() { return font_sizes(sample_width + sample_space); }

float widest_name() {
    float width = 0.0f;
    for (const GroundChoice& choice : choices) {
        width = std::max(width, ImGui::CalcTextSize(choice.name).x);
    }
    return width;
}

ImU32 colour_u32(const lm::Rgb& colour) {
    return ImGui::GetColorU32(ImVec4(static_cast<float>(colour[0]), static_cast<float>(colour[1]),
                                     static_cast<float>(colour[2]), 1.0f));
}

void gradient(ImDrawList& draw, const Box& box, const std::array<lm::Rgb, 6>& stops) {
    const float step = (box.max.x - box.min.x) / static_cast<float>(stops.size() - 1);
    for (std::size_t k = 0; k + 1 < stops.size(); ++k) {
        const float left = box.min.x + step * static_cast<float>(k);
        const ImU32 from = colour_u32(stops[k]);
        const ImU32 to = colour_u32(stops[k + 1]);
        draw.AddRectFilledMultiColor(ImVec2(left, box.min.y), ImVec2(left + step, box.max.y),
                                     from, to, to, from);
    }
}

// Purple is hard to see on the group's dark ground without one.
void edge(ImDrawList& draw, const Box& box) {
    draw.AddRect(box.min, box.max, ImGui::GetColorU32(ImGuiCol_Border));
}

// A small picture of a ground colour's scale, in the middle of a line of this height.
void sample(ImDrawList& draw, lm::GroundColour colour, ImVec2 at, float line_height) {
    const float top = at.y + 0.5f * (line_height - font_sizes(sample_height));
    const Box box{{at.x, top},
                  {at.x + font_sizes(sample_width), top + font_sizes(sample_height)}};
    if (colour == lm::GroundColour::hardness) {
        const float middle = 0.5f * (box.min.x + box.max.x);
        draw.AddRectFilled(box.min, ImVec2(middle, box.max.y), colour_u32(lm::area_ramp.front()));
        draw.AddRectFilled(ImVec2(middle, box.min.y), box.max, colour_u32(lm::area_ramp.back()));
    } else {
        gradient(draw, box,
                 colour == lm::GroundColour::natural ? lm::height_ramp : lm::area_ramp);
    }
    edge(draw, box);
}

// Why this colour cannot be shown, or nullptr if it can.
const char* missing(const lm::MapRenderer& renderer, const lm::World& world,
                    lm::GroundColour colour) {
    if (colour == lm::GroundColour::uplift && world.uplift_factor.empty()) {
        return "this world has none";
    }
    if (colour == lm::GroundColour::hardness && world.geology.uniform()) {
        return "the rock is uniform";
    }
    return colour == lm::GroundColour::natural || renderer.ground_texture(colour) != 0 ? nullptr
                                                                                        : no_room;
}

// At the right end of the line of a control that is grey: why. If the list is too narrow for
// it, beside the control, which widens the list.
void reason(const char* text) {
    ImGui::SameLine(0.0f, font_sizes(reason_space));
    const float left = ImGui::GetContentRegionAvail().x - ImGui::CalcTextSize(text).x;
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(left, 0.0f));
    ImGui::TextDisabled("%s", text);
}

void ground_rows(ControlsState& state, lm::MapRenderer& renderer) {
    const float left = ImGui::GetCursorPosX();
    for (const GroundChoice& choice : choices) {
        const char* why_not = missing(renderer, state.map.world, choice.colour);
        const ImVec2 at = ImGui::GetCursorScreenPos();
        ImGui::BeginDisabled(why_not != nullptr);
        // The row is one entry; its sample and its name lie over it. A choice closes the list.
        if (ImGui::Selectable((std::string("##") + choice.key).c_str(),
                              choice.colour == renderer.ground_colour())) {
            renderer.set_ground_colour(choice.colour);
        }
        mark(state.places, (std::string("colours/") + choice.key).c_str());
        explain("view", choice.key);
        sample(*ImGui::GetWindowDrawList(), choice.colour, at, ImGui::GetFontSize());
        ImGui::SameLine(left + name_at());
        ImGui::TextUnformatted(choice.name);
        ImGui::EndDisabled();
        if (why_not != nullptr) {
            reason(why_not);
        }
    }
}

// The smallest area that counts as a river, on a logarithmic slider from one cell to the
// map's largest area, with the discharge that area has. Two digits, so that the text says
// what is drawn.
void smallest_river_rows(ControlsState& state, lm::MapRenderer& renderer) {
    const double cell_km2 = renderer.extent().dx * renderer.extent().dx / 1e6;
    const double largest_km2 = renderer.max_drainage_area_m2() / 1e6;
    double smallest_km2 = renderer.river_threshold_m2() / 1e6;
    ImGui::SetNextItemWidth(font_sizes(slider_width));
    if (ImGui::SliderScalar("##smallest river", ImGuiDataType_Double, &smallest_km2, &cell_km2,
                            &largest_km2, "",
                            ImGuiSliderFlags_Logarithmic | ImGuiSliderFlags_AlwaysClamp) &&
        smallest_km2 > 0.0) {
        // No more than the largest, or the right end could show no river.
        renderer.set_river_threshold_m2(
            std::min(lm::two_digits(smallest_km2), largest_km2) * 1e6);
    }
    mark(state.places, "colours/smallest river");
    explain("view", "rivers");
    const double area_m2 = renderer.river_threshold_m2();
    ImGui::Text("that drain at least %s km²",
                lm::years_text(lm::two_digits(area_m2 / 1e6)).c_str());
    ImGui::TextDisabled(
        "at least %s m³/s",
        lm::years_text(lm::two_digits(area_m2 * renderer.discharge_per_m2())).c_str());
}

void river_rows(ControlsState& state, lm::MapRenderer& renderer) {
    // Over the drainage area no rivers are drawn: they are the top end of its scale.
    const char* why_not = !renderer.has_drainage_overlay() ? no_room
                          : renderer.ground_colour() == lm::GroundColour::area
                              ? "in the colours"
                              : nullptr;
    ImGui::BeginDisabled(why_not != nullptr);
    bool rivers = renderer.show_rivers();
    if (ImGui::Checkbox("Rivers", &rivers)) {
        renderer.set_show_rivers(rivers);
    }
    mark(state.places, "colours/rivers");
    explain("view", "rivers");
    ImGui::EndDisabled();
    if (why_not != nullptr) {
        reason(why_not);
    }
    ImGui::BeginDisabled(why_not != nullptr);
    if (renderer.show_rivers()) {
        smallest_river_rows(state, renderer);
    }
    ImGui::EndDisabled();
}

void water_row(ControlsState& state, lm::MapRenderer& renderer, bool flat) {
    const char* why_not = !flat                          ? "always on"
                          : !renderer.has_water_overlay() ? no_room
                                                          : nullptr;
    ImGui::BeginDisabled(why_not != nullptr);
    bool water = !flat || renderer.show_water();
    if (ImGui::Checkbox("Sea and lakes", &water)) {
        renderer.set_show_water(water);
    }
    mark(state.places, "colours/water");
    explain("view", "sea and lakes");
    ImGui::EndDisabled();
    if (why_not != nullptr) {
        reason(why_not);
    }
}

void colour_button(ControlsState& state, lm::MapRenderer& renderer, bool flat) {
    ImDrawList& draw = *ImGui::GetWindowDrawList();
    const ImVec2 pad = ImGui::GetStyle().FramePadding;
    // As wide as the widest name, so that the legend stays where it is. The arrow is a square.
    const float width = pad.x + name_at() + widest_name() + pad.x + ImGui::GetFrameHeight();
    if (begin_list("##colours", "", width, ImGuiComboFlags_HeightLargest)) {
        ground_rows(state, renderer);
        ImGui::Separator();
        river_rows(state, renderer);
        water_row(state, renderer, flat);
        ImGui::EndCombo();
    }
    mark(state.places, "colours/button");
    // After the list, so that it shows a choice at once.
    const GroundChoice& chosen = choice_of(renderer.ground_colour());
    explain("view", chosen.key);
    const ImVec2 at(ImGui::GetItemRectMin().x + pad.x, ImGui::GetItemRectMin().y + pad.y);
    sample(draw, chosen.colour, at, ImGui::GetFontSize());
    draw.AddText(ImVec2(at.x + name_at(), at.y), ImGui::GetColorU32(ImGuiCol_Text), chosen.name);
    state.colour_shown = chosen.name;
}

lm::Legend shown_legend(const ControlsState& state, const lm::MapRenderer& renderer, bool flat) {
    const double dx = renderer.extent().dx;
    return lm::legend_of(renderer.ground_colour(),
                         {.heights_m = {renderer.min_elevation_m(), renderer.max_elevation_m()},
                          .from_sea_level = !flat || renderer.drawn_layers().water,
                          .areas_m2 = {dx * dx, renderer.max_drainage_area_m2()},
                          .uplift_m_per_yr = state.map.world.forcing.uplift_m_per_yr});
}

// A square of each colour with its name.
void two_kinds(ImDrawList& draw, const Box& box, const lm::Legend& legend) {
    const std::array colours{lm::area_ramp.back(), lm::area_ramp.front()};
    const float side = font_sizes(sample_height);
    const float middle = 0.5f * (box.min.y + box.max.y);
    for (std::size_t k = 0; k < colours.size(); ++k) {
        const float left =
            box.min.x + 0.5f * static_cast<float>(k) * (box.max.x - box.min.x);
        const Box square{{left, middle - 0.5f * side}, {left + side, middle + 0.5f * side}};
        draw.AddRectFilled(square.min, square.max, colour_u32(colours[k]));
        edge(draw, square);
        draw.AddText(ImVec2(left + side + font_sizes(sample_space),
                            middle - 0.5f * ImGui::GetFontSize()),
                     ImGui::GetColorU32(ImGuiCol_Text), legend.labels.at(k).c_str());
    }
}

// The bar, and each value below its place on it.
void bar_with_values(ImDrawList& draw, const Box& box, const lm::Legend& legend) {
    const Box bar{box.min, ImVec2(box.max.x, box.min.y + font_sizes(bar_height))};
    gradient(draw, bar, legend.height ? lm::height_ramp : lm::area_ramp);
    edge(draw, bar);
    ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * legend_text);
    const float width = box.max.x - box.min.x;
    for (std::size_t k = 0; k < legend.labels.size(); ++k) {
        const char* label = legend.labels[k].c_str();
        const float text = ImGui::CalcTextSize(label).x;
        const float at =
            width * static_cast<float>(k) / static_cast<float>(legend.labels.size() - 1);
        const float left = std::clamp(at - 0.5f * text, 0.0f, std::max(width - text, 0.0f));
        draw.AddText(ImVec2(std::round(box.min.x + left), box.max.y - ImGui::GetFontSize()),
                     ImGui::GetColorU32(ImGuiCol_Text), label);
    }
    ImGui::PopFont();
}

}  // namespace

void colour_group(ControlsState& state, lm::MapRenderer& renderer, const ViewState& views) {
    const bool flat = views.mode == ViewMode::map_2d;
    const ImVec2 corner = ImGui::GetMainViewport()->WorkPos;
    const ImVec2 at(corner.x + place_gap(), corner.y + place_gap());
    begin_place("colours", at, ImVec2(0.0f, 0.0f));
    colour_button(state, renderer, flat);
    end_place(state.places, "colours");

    const lm::Legend legend = shown_legend(state, renderer, flat);
    const std::optional<Box> button = last_box(state.places, "colours");
    const ImVec2 beside(button ? button->max.x + place_gap() : at.x, at.y);
    begin_place("legend",
                narrow_window() ? ImVec2(at.x, edge_below(state.places, "colours")) : beside,
                ImVec2(0.0f, 0.0f));
    // As high as the button.
    ImGui::Dummy(ImVec2(font_sizes(legend_width), ImGui::GetFrameHeight()));
    const Box box{ImGui::GetItemRectMin(), ImGui::GetItemRectMax()};
    ImDrawList& draw = *ImGui::GetWindowDrawList();
    if (legend.two_kinds) {
        two_kinds(draw, box, legend);
    } else {
        bar_with_values(draw, box, legend);
    }
    explain("view", choice_of(renderer.ground_colour()).key);
    end_place(state.places, "legend");
    state.legend_shown = legend.labels;
}
