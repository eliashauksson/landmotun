#include "smoke.hpp"

#include <cmath>
#include <optional>
#include <string>
#include <utility>
#include <vector>

// The smoke run's checks of the button for the ground's colours, its list and the legend.

namespace {

constexpr const char* button = "colours/button";
const std::vector<std::string> sediment_values{"1 cm", "10 cm", "1 m", "10 m", "100 m"};

}  // namespace

void Smoke::choose_colour(const char* control, Seen after) {
    click_control(button);
    queue_frame(expect([this] { return controls().list_was_open; },
                       "the button did not open its list"));
    click_control(control);
    queue_frame(std::move(after));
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
        choose_colour("colours/sediment", [this, mode, where]() -> std::optional<std::string> {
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
                !same(views().camera, start_camera_)) {
                return "a choice changed the view" + where;
            }
            return std::nullopt;
        });
        choose_colour("colours/natural", expect([this] {
                          return f_->map.ground_colour() == lm::GroundColour::natural &&
                                 controls().colour_shown == "Natural";
                      }, "\"Natural\" did not bring the natural ground back" + where));
        press(SDLK_V, SDL_SCANCODE_V);
    }
    phase_ = 1;
    return wait("the clicks");
}

// From 2D, and back to it. The boxes and the slider leave the list open.
Smoke::Verdict Smoke::check_rivers_and_water() {
    lm::MapRenderer& map = f_->map;
    if (phase_ == 1) {
        map.set_river_threshold_m2(kept_value_);
        return pass(counts_);
    }
    kept_value_ = map.river_threshold_m2();
    const auto click_and_wait = [this](const char* control, Seen after) {
        click_control(control);
        queue_frame(std::move(after));
    };
    const auto rivers_are = [this](bool on, const char* otherwise) {
        return expect([this, on] { return f_->map.show_rivers() == on; }, otherwise);
    };
    click_control(button);
    click_and_wait("colours/rivers", rivers_are(false, "the box did not switch the rivers off"));
    queue_frame(expect([this] { return !drawn("colours/smallest river"); },
                       "the slider stays without rivers"));
    click_and_wait("colours/rivers", rivers_are(true, "the box did not switch the rivers on"));
    click_and_wait("colours/smallest river", [this]() -> std::optional<std::string> {
        // The middle of a logarithmic scale is the geometric mean, to the width of a pixel or two.
        const double cell_m2 = f_->map.extent().dx * f_->map.extent().dx;
        const double middle = std::sqrt(cell_m2 * f_->map.max_drainage_area_m2());
        const double chosen = f_->map.river_threshold_m2();
        counts_ = "rivers from " + num(chosen / 1e6) + " km^2 by the slider's middle";
        return chosen != kept_value_ && std::abs(std::log(chosen / middle)) < 0.2
                   ? std::nullopt
                   : std::optional<std::string>("the slider's middle gave " + num(chosen) +
                                                " m^2, not about " + num(middle));
    });
    const auto water_is = [this](bool on, const char* otherwise) {
        return expect([this, on] {
            const bool from_sea = controls().legend_shown.front() == "0 m";
            return f_->map.show_water() == on && from_sea == on;
        }, otherwise);
    };
    queue_frame(expect([this] { return std::abs(f_->map.min_elevation_m()) >= 1.0; },
                       "the lowest ground is at sea level; the script is void"));
    click_and_wait("colours/water",
                   water_is(false, "the box did not switch the water and the legend's 0 m off"));
    click_and_wait("colours/water", water_is(true, "the box did not switch the water on"));
    press(SDLK_ESCAPE, SDL_SCANCODE_ESCAPE);

    choose_colour("colours/area", expect([this] {
                      return f_->map.ground_colour() == lm::GroundColour::area;
                  }, "\"Drainage area\" did not colour the ground"));
    click_control(button);
    click_and_wait("colours/rivers",
                   rivers_are(true, "the rivers' box is not grey over the drainage area"));
    press(SDLK_ESCAPE, SDL_SCANCODE_ESCAPE);
    choose_colour("colours/natural", {});

    press(SDLK_V, SDL_SCANCODE_V);
    click_control(button);
    click_and_wait("colours/water", expect([this] {
                       return views().mode == ViewMode::terrain_3d && f_->map.show_water();
                   }, "the water's box is not grey in 3D"));
    press(SDLK_ESCAPE, SDL_SCANCODE_ESCAPE);
    press(SDLK_V, SDL_SCANCODE_V);
    phase_ = 1;
    return wait("the clicks");
}

// The last check: it leaves a world without rock layers.
Smoke::Verdict Smoke::check_world_without_layers() {
    ControlsState& state = controls();
    switch (phase_) {
        case 0:
            choose_colour("colours/hardness", expect([this] {
                              return f_->map.ground_colour() == lm::GroundColour::hardness &&
                                     controls().legend_shown ==
                                         std::vector<std::string>{"hard", "soft"};
                          }, "\"Rock hardness\" did not colour the ground"));
            phase_ = 1;
            return wait("the clicks");
        case 1:
            if (state.map.world.geology.uniform()) {
                return fail("the rock is uniform already; the script is void");
            }
            state.settings.geology.hard_fraction = 0.0;
            generate_action(state);
            phase_ = 2;
            return wait("the new map");
        case 2: {
            if (!state.map.world.geology.uniform()) {
                return wait("the new map");
            }
            const auto natural = [this](const char* otherwise) {
                return expect([this] {
                    return f_->map.ground_colour() == lm::GroundColour::natural &&
                           controls().colour_shown == "Natural";
                }, otherwise);
            };
            queue_frame(natural("the ground is not natural on a map without rock layers"));
            choose_colour("colours/hardness", natural("\"Rock hardness\" is not grey"));
            press(SDLK_ESCAPE, SDL_SCANCODE_ESCAPE);
            phase_ = 3;
            return wait("the clicks");
        }
        default: return pass("natural ground, and rock hardness is grey");
    }
}
