#include "smoke.hpp"

#include <cmath>
#include <optional>
#include <string>

// The smoke run's checks of the 3D wheel, which zooms to the spot under the mouse, and of what
// follows a zoom, which can leave the target beside the ground.

namespace {

constexpr int notches = 10;

}  // namespace

// Each notch keeps the spot now under the mouse at the mouse's pixel.
Smoke::Verdict Smoke::turn_wheel(int count) {
    const std::optional<lm::vec3> spot = spot_under_pointer();
    if (!spot) {
        return fail("no ground is under the mouse; the script is void");
    }
    spot_ = *spot;
    for (int k = 0; k < count; ++k) {
        queue(wheel_step(1.0f, [this]() -> std::optional<std::string> {
            const lm::vec2 mouse = mouse_pixel(f_->size).value();
            const auto at = lm::pixel_of(views().camera, f_->size.viewport, spot_);
            if (!at || lm::length(*at - mouse) > 0.01) {
                return "the spot under the mouse moved " +
                       (at ? num(lm::length(*at - mouse)) + " pixels" : "behind the eye");
            }
            return std::nullopt;
        }));
    }
    return go_on(phase_ + 1, "the wheel");
}

Smoke::Verdict Smoke::check_wheel_3d() {
    if (phase_ == 0) {
        queue(move_to(land_point()));
        return go_on(1, "the pointer");
    }
    if (phase_ == 1) {
        start_camera_ = views().camera;
        return turn_wheel(notches);
    }
    const double before = lm::length(spot_ - lm::eye_position(start_camera_));
    const double now = lm::length(spot_ - lm::eye_position(views().camera));
    if (std::abs(before / now / std::pow(wheel_zoom_ratio, notches) - 1.0) > 1e-6) {
        return fail("ten notches brought the eye from " + num(before) + " to " + num(now) +
                    " m from the spot");
    }
    return pass("the spot from " + num(before / 1000.0) + " to " + num(now / 1000.0) +
                " km away, at its pixel");
}

std::optional<lm::vec3> Smoke::hang_target() {
    const lm::ViewportPx viewport = f_->size.viewport;
    const std::optional<lm::vec3> middle =
        spot_at(views(), controls().map, f_->map, viewport, 0.5 * viewport.width,
                0.5 * viewport.height);
    if (!middle || !views().zoomed) {
        return std::nullopt;
    }
    lm::OrbitCamera& camera = views().camera;
    lm::set_target_depth(camera, 0.9 * lm::length(*middle - lm::eye_position(camera)));
    views().target_level_m = camera.target.z / views().exaggeration;
    return middle;
}

// After the wheel's check: the target hangs beside the ground until the first drag. The wheel
// then zooms to what is under the mouse now.
Smoke::Verdict Smoke::check_drag_after_wheel() {
    if (phase_ == 0) {
        const lm::ViewportPx viewport = f_->size.viewport;
        spot_pixel_ = *lm::pixel_of(views().camera, viewport, spot_);
        // The drag first brings the target to the ground in the middle, and then pans it.
        const std::optional<lm::vec3> middle = hang_target();
        if (!middle) {
            return fail("no zoom came before, or no ground is in the middle; the script is void");
        }
        start_camera_ = views().camera;
        lm::set_target_depth(start_camera_,
                             lm::length(*middle - lm::eye_position(views().camera)));
        over_ground_m_ = middle->z / views().exaggeration -
                         level_at(controls().map, finest_level(), {middle->x, middle->y});
        lm::pan_orbit(start_camera_, lm::shown_extent(f_->map.extent()), viewport,
                      -short_drag_px * f_->size.pixels_per_unit_x, 0.0);
        queue(button_step(SDL_BUTTON_RIGHT, true));
        queue(move_by(-3.0f, 0.0f, expect([this] {
            const auto at = lm::pixel_of(views().camera, f_->size.viewport, spot_);
            return at && lm::length(*at - spot_pixel_) < 0.01;
        }, "the view moved before the mouse had moved 4 pixels")));
        queue(move_by(3.0f - short_drag_px, 0.0f, [this]() -> std::optional<std::string> {
            const auto at = lm::pixel_of(views().camera, f_->size.viewport, spot_);
            const double wanted = -short_drag_px * f_->size.pixels_per_unit_x;
            if (!at || std::abs(at->x - spot_pixel_.x - wanted) > 1.0 ||
                std::abs(at->y - spot_pixel_.y) > 1.0) {
                return "a drag of 5 pixels moved the spot by " +
                       (at ? num(at->x - spot_pixel_.x) + ", " + num(at->y - spot_pixel_.y)
                           : "too much");
            }
            const lm::vec3& target = views().camera.target;
            const double level = ground_at_target() + over_ground_m_;
            if (std::hypot(target.x - start_camera_.target.x,
                           target.y - start_camera_.target.y) > 0.01 ||
                std::abs(views().target_level_m - level) > 0.01) {
                return "the drag did not start from the ground in the middle: the target is at " +
                       num(target.x) + ", " + num(target.y) + ", " +
                       num(views().target_level_m) + ", not at " + num(start_camera_.target.x) +
                       ", " + num(start_camera_.target.y) + ", " + num(level);
            }
            return std::nullopt;
        }));
        queue(button_step(SDL_BUTTON_RIGHT, false));
        return go_on(1, "the drag");
    }
    if (phase_ == 1) {
        return turn_wheel(1);
    }
    return pass("the target was " + num(over_ground_m_) + " m over the ground");
}

// The wheel zooms to what is under the mouse now, also when since its last notch only the mouse
// has moved or the window has another width.
Smoke::Verdict Smoke::check_wheel_follows_mouse() {
    if (phase_ == 0) {
        queue(move_to(land_point()));
        return go_on(1, "the pointer");
    }
    if (phase_ == 1 || phase_ == 3) {
        return turn_wheel(1);
    }
    if (phase_ == 2) {
        queue(move_by(-60.0f, 30.0f));
        return go_on(3, "the pointer");
    }
    if (phase_ == 4 || phase_ == 6) {
        kept_width_ = window_size().x;
        const float by = phase_ == 4 ? -200.0f : 200.0f;
        if (!SDL_SetWindowSize(f_->window, static_cast<int>(kept_width_ + by),
                               static_cast<int>(window_size().y))) {
            return fail(std::string("SDL_SetWindowSize failed: ") + SDL_GetError());
        }
        return go_on(phase_ + 1, "the window's size");
    }
    if (window_size().x == kept_width_) {
        return wait("the window's size");
    }
    if (phase_ == 5) {
        return turn_wheel(1);
    }
    return pass("after a move of the mouse and in a narrower window");
}

// In the zoomed view of the checks above. A turn goes round the ground in the middle of the
// screen, also when the wheel has left the target beside it. The wheel then zooms to what is under
// the mouse now, though only the camera has moved.
Smoke::Verdict Smoke::check_turn_after_wheel() {
    if (phase_ == 0 || phase_ == 2 || phase_ == 4) {
        return turn_wheel(1);
    }
    if (phase_ == 1) {
        const std::optional<lm::vec3> middle = hang_target();
        if (!middle) {
            return fail("no zoom came before, or no ground is in the middle; the script is void");
        }
        queue(button_step(SDL_BUTTON_LEFT, true));
        queue(move_by(80.0f, -20.0f, [this, middle]() -> std::optional<std::string> {
            const lm::ViewportPx viewport = f_->size.viewport;
            const auto at = lm::pixel_of(views().camera, viewport, *middle);
            const lm::vec2 centre{0.5 * viewport.width, 0.5 * viewport.height};
            if (!at || lm::length(*at - centre) > 1.0) {
                return "the turn moved the ground in the middle by " +
                       (at ? num(lm::length(*at - centre)) + " pixels" : "too much");
            }
            return std::nullopt;
        }));
        queue(button_step(SDL_BUTTON_LEFT, false));
        return go_on(2, "the drag");
    }
    if (phase_ == 3) {
        const double azimuth = views().camera.azimuth_deg;
        press(SDLK_N, SDL_SCANCODE_N, expect([this, azimuth] {
                  return std::abs(views().camera.azimuth_deg - azimuth) > 1.0;
              }, "N did not turn the view; the script is void"));
        return go_on(4, "the key");
    }
    return pass("round the ground in the middle");
}

// While the target hangs, V shows the ground in the middle of the screen in 2D, and other heights
// leave it in the middle.
Smoke::Verdict Smoke::check_middle_after_wheel() {
    if (phase_ == 0 || phase_ == 2) {
        return turn_wheel(1);
    }
    if (phase_ == 4) {
        controls().open_panel = Panel::none;
        views().exaggeration = 2.0;
        return pass("the ground in the middle stayed there");
    }
    const std::optional<lm::vec3> middle = hang_target();
    if (!middle || views().exaggeration == 1.0) {
        return fail("no zoom came before, no ground is in the middle or the heights are true; "
                    "the script is void");
    }
    if (phase_ == 1) {
        press(SDLK_V, SDL_SCANCODE_V, expect([this, middle] {
                  return std::hypot(views().flat.centre_x - middle->x,
                                    views().flat.centre_y - middle->y) < 0.01;
              }, "V did not show the ground that was in the middle"));
        press(SDLK_V, SDL_SCANCODE_V);
        return go_on(2, "the keys");
    }
    controls().open_panel = Panel::look;
    click_control("look/true scale", [this, middle]() -> std::optional<std::string> {
        const lm::ViewportPx viewport = f_->size.viewport;
        const lm::vec3 now{middle->x, middle->y,
                           drawn_height(views(), controls().map, f_->map, viewport,
                                        {middle->x, middle->y})};
        const auto at = lm::pixel_of(views().camera, viewport, now);
        const lm::vec2 centre{0.5 * viewport.width, 0.5 * viewport.height};
        if (views().exaggeration != 1.0 || !at || lm::length(*at - centre) > 1.0) {
            return "true scale moved the ground in the middle by " +
                   (at ? num(lm::length(*at - centre)) + " pixels" : "too much");
        }
        return std::nullopt;
    });
    return go_on(4, "the click");
}
