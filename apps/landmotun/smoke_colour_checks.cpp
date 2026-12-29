#include "smoke.hpp"

#include <algorithm>
#include <cmath>
#include <format>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "colours.hpp"
#include "sim/geology.hpp"

// The smoke run's checks of the ground's colours: that each has its data, the button, its list and
// the legend.

namespace {

constexpr const char* button = "colours/button";
const std::vector<std::string> sediment_values{"1 cm", "10 cm", "1 m", "10 m", "100 m"};

}  // namespace

bool Smoke::drawn_for_one_frame(lm::GroundColour ground) {
    lm::MapRenderer& map = f_->map;
    if (phase_ == 0) {
        previous_ground_ = map.ground_colour();
        map.set_ground_colour(ground);  // colours the map again, then drawn by this frame
        phase_ = 1;
        return false;
    }
    map.set_ground_colour(previous_ground_);
    return true;
}

Smoke::Verdict Smoke::check_uplift_overlay() {
    const lm::World& world = controls().map.world;
    if (world.uplift_factor.empty()) {
        return fail("the generated world has no uplift map");
    }
    if (f_->map.ground_texture(lm::GroundColour::uplift) == 0) {
        return fail("the renderer holds no uplift map");
    }
    if (!drawn_for_one_frame(lm::GroundColour::uplift)) {
        return wait("a frame with the uplift overlay");
    }
    const auto [low, high] = std::minmax_element(world.uplift_factor.values().begin(),
                                                 world.uplift_factor.values().end());
    return pass("map from " + num(*low) + " to " + num(*high) + ", drawn for one frame");
}

Smoke::Verdict Smoke::check_sediment_overlay() {
    if (f_->map.ground_texture(lm::GroundColour::sediment) == 0) {
        return fail("the renderer holds no sediment");
    }
    if (!drawn_for_one_frame(lm::GroundColour::sediment)) {
        return wait("a frame with the sediment overlay");
    }
    const auto values = controls().map.world.sediment.values();
    const double most = *std::max_element(values.begin(), values.end());
    return pass("up to " + num(most) + " m of sediment, drawn for one frame");
}

Smoke::Verdict Smoke::check_hardness_overlay() {
    const lm::World& world = controls().map.world;
    const lm::Field2D<double> factor = lm::rock_k_factor(world.bedrock, world.geology);
    if (factor.empty()) {
        return fail("the generated world has uniform rock");
    }
    if (f_->map.ground_texture(lm::GroundColour::hardness) == 0) {
        return fail("the renderer holds no rock hardness");
    }
    if (!drawn_for_one_frame(lm::GroundColour::hardness)) {
        return wait("a frame with the rock hardness overlay");
    }
    const auto values = factor.values();
    const auto hard = std::count_if(values.begin(), values.end(), lm::is_hard_rock);
    return pass(std::to_string(hard) + " of " + std::to_string(values.size()) +
                " cells on hard rock, drawn for one frame");
}

void Smoke::choose_colour(lm::GroundColour colour, Seen after) {
    click_control(button, expect([this] { return controls().list_was_open; },
                                 "the button did not open its list"));
    click_control((std::string("colours/") + colour_key(colour)).c_str(), std::move(after));
}

Smoke::Seen Smoke::natural_shown(std::string otherwise) {
    return expect([this] {
        return f_->map.ground_colour() == lm::GroundColour::natural &&
               controls().colour_shown == "Natural";
    }, std::move(otherwise));
}

// From 2D, and back to it.
Smoke::Verdict Smoke::check_colour_chosen() {
    lm::MapRenderer& map = f_->map;
    if (phase_ == 1) {
        return pass("sediment by its entry, in 2D and in 3D");
    }
    if (map.ground_colour() != lm::GroundColour::natural || !map.show_rivers() ||
        !map.show_water()) {
        return fail("not natural ground with rivers and water; the script is void");
    }
    for (const ViewMode mode : {ViewMode::map_2d, ViewMode::terrain_3d}) {
        const std::string where = mode == ViewMode::map_2d ? " in 2D" : " in 3D";
        queue_frame([this, mode]() -> std::optional<std::string> {
            start_flat_ = views().flat;
            start_camera_ = views().camera;
            return views().mode == mode ? std::nullopt
                                        : std::optional<std::string>("V did not switch the view");
        });
        const auto sediment_shown = [this, mode, where]() -> std::optional<std::string> {
            const ControlsState& state = controls();
            const lm::MapRenderer& shown = f_->map;
            if (shown.ground_colour() != lm::GroundColour::sediment) {
                return "\"Sediment\" did not colour the ground" + where;
            }
            if (state.list_was_open) {
                return "a choice left the list open" + where;
            }
            if (state.colour_shown != "Sediment" || state.legend_shown != sediment_values) {
                return "the button or the legend is not the sediment's" + where;
            }
            if (!shown.show_rivers() || !shown.show_water()) {
                return "a choice switched rivers or water off" + where;
            }
            if (views().mode != mode || !same(views().flat, start_flat_) ||
                views().camera != start_camera_) {
                return "a choice changed the view" + where;
            }
            return std::nullopt;
        };
        choose_colour(lm::GroundColour::sediment, sediment_shown);
        choose_colour(lm::GroundColour::natural,
                      natural_shown("\"Natural\" did not bring the natural ground back" + where));
        press(SDLK_V, SDL_SCANCODE_V);
    }
    return go_on(1, "the clicks");
}

// In 2D. The boxes and the slider leave the list open.
Smoke::Verdict Smoke::check_rivers() {
    if (phase_ == 1) {
        f_->map.set_river_threshold_m2(kept_value_);
        return pass(counts_);
    }
    kept_value_ = f_->map.river_threshold_m2();
    const auto rivers_shown = [this](const char* otherwise) {
        return expect([this] { return f_->map.show_rivers(); }, otherwise);
    };
    click_control(button);
    click_control("colours/rivers", expect([this] {
                      return !f_->map.show_rivers() && !drawn("colours/smallest river");
                  }, "the box did not switch the rivers off, or the slider stays without them"));
    click_control("colours/rivers", rivers_shown("the box did not switch the rivers on"));
    // The slider lets go one frame after the mouse. Until then Esc is for it and not for the list.
    click_then("colours/smallest river", [this]() -> std::optional<std::string> {
        // The middle of a logarithmic scale is the geometric mean. Two digits are up to 5 % off,
        // and a pixel of about 225 is 5 % on a scale of five powers of ten.
        const double cell_m2 = f_->map.extent().dx * f_->map.extent().dx;
        const double middle = std::sqrt(cell_m2 * f_->map.max_drainage_area_m2());
        const double chosen = f_->map.river_threshold_m2();
        counts_ = "rivers from " + num(chosen / 1e6) + " km^2 by the slider's middle";
        return chosen != kept_value_ && std::abs(std::log(chosen / middle)) < 0.1
                   ? std::nullopt
                   : std::optional<std::string>("the slider's middle gave " + num(chosen) +
                                                " m^2, not about " + num(middle));
    });
    press(SDLK_ESCAPE, SDL_SCANCODE_ESCAPE);

    choose_colour(lm::GroundColour::area, expect([this] {
                      return f_->map.ground_colour() == lm::GroundColour::area;
                  }, "\"Drainage area\" did not colour the ground"));
    click_control(button);
    click_control("colours/rivers",
                  rivers_shown("the rivers' box is not grey over the drainage area"));
    press(SDLK_ESCAPE, SDL_SCANCODE_ESCAPE);
    choose_colour(lm::GroundColour::natural, {});
    return go_on(1, "the clicks");
}

// From 2D, and back to it.
Smoke::Verdict Smoke::check_water() {
    if (phase_ == 1) {
        return pass("hidden and shown in 2D, always shown in 3D");
    }
    // The colours start at the sea's lowest level (S63), and at the lowest ground without water.
    const bool moves = controls().map.world.sea.moves();
    const char* const start = moves ? "-120 m" : "0 m";
    const double lowest_m = f_->map.min_elevation_m();
    if (std::abs(lowest_m - (moves ? -120.0 : 0.0)) < 1.0) {
        return fail("the lowest ground is at the sea's lowest level; the script is void");
    }
    const std::string ground = std::format("{:.0f} m", lowest_m);
    const auto water_is = [this, start, ground](bool on, const char* otherwise) {
        return expect([this, on, start, ground] {
            return f_->map.show_water() == on &&
                   controls().legend_shown.front() == (on ? start : ground);
        }, otherwise);
    };
    click_control(button);
    click_control("colours/water",
                  water_is(false, "the box did not switch the water and the legend's sea off"));
    click_control("colours/water", water_is(true, "the box did not switch the water on"));
    press(SDLK_ESCAPE, SDL_SCANCODE_ESCAPE);

    press(SDLK_V, SDL_SCANCODE_V);
    click_control(button);
    click_control("colours/water", expect([this] {
                      return views().mode == ViewMode::terrain_3d && f_->map.show_water();
                  }, "the water's box is not grey in 3D"));
    press(SDLK_ESCAPE, SDL_SCANCODE_ESCAPE);
    press(SDLK_V, SDL_SCANCODE_V);
    // Hidden in 2D, water shows in 3D, whose heights start at sea level.
    click_control(button);
    click_control("colours/water", water_is(false, "the water was not hidden for 3D"));
    press(SDLK_ESCAPE, SDL_SCANCODE_ESCAPE);
    press(SDLK_V, SDL_SCANCODE_V);
    queue_frame(expect([this, start] {
        return views().mode == ViewMode::terrain_3d && !f_->map.show_water() &&
               controls().legend_shown.front() == start;
    }, "the legend does not start at the sea in 3D while 2D hides the water"));
    press(SDLK_V, SDL_SCANCODE_V);
    click_control(button);
    click_control("colours/water", water_is(true, "the water did not come back in 2D"));
    press(SDLK_ESCAPE, SDL_SCANCODE_ESCAPE);
    return go_on(1, "the clicks");
}

// It leaves a world without rock layers.
Smoke::Verdict Smoke::check_world_without_layers() {
    ControlsState& state = controls();
    switch (phase_) {
        case 0:
            choose_colour(lm::GroundColour::hardness, expect([this] {
                              return f_->map.ground_colour() == lm::GroundColour::hardness &&
                                     controls().legend_shown ==
                                         std::vector<std::string>{"hard", "soft"};
                          }, "\"Rock hardness\" did not colour the ground"));
            return go_on(1, "the clicks");
        case 1:
            state.settings.geology.hard_fraction = 0.0;
            generate_action(state);
            return go_on(2, "the new map");
        case 2: {
            if (!state.map.world.geology.uniform()) {
                return wait("the new map");
            }
            if (const auto wrong = natural_shown(
                    "the ground is not natural on a map without rock layers")()) {
                return fail(*wrong);
            }
            choose_colour(lm::GroundColour::hardness,
                          natural_shown("\"Rock hardness\" is not grey"));
            press(SDLK_ESCAPE, SDL_SCANCODE_ESCAPE);
            return go_on(3, "the clicks");
        }
        default: return pass("natural ground, and rock hardness is grey");
    }
}
