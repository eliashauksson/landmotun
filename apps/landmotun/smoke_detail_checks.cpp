#include "smoke.hpp"

#include <optional>
#include <utility>

#include "run_controls.hpp"

// The smoke run's checks of the ground between the cells, at the closest distance.

namespace {

constexpr int most_detail_frames = 300;
// A drag from the window's middle that ends at the lowest elevation, inside the window:
// with the pointer outside it, Dear ImGui would read the real one.
constexpr float to_lowest_px = -360.0f;
// From there to a steep look down.
constexpr float to_look_down_px = 200.0f;

}  // namespace

Smoke::Verdict Smoke::wait_for_finest() {
    const lm::DrawStats& drawn = views().drawn;
    const std::string tiles = std::to_string(drawn.detail.missing) + " of " +
                              std::to_string(drawn.detail.needed) + " tiles missing";
    if (drawn.detail.settled() && drawn.detail.near_level == finest_level()) {
        return pass("level " + std::to_string(drawn.detail.near_level) + " after " +
                    std::to_string(std::exchange(detail_frames_, 0)) + " frames, " + tiles);
    }
    if (++detail_frames_ > most_detail_frames) {
        return fail("still at level " + std::to_string(drawn.detail.near_level) + " after " +
                    std::to_string(most_detail_frames) + " frames, with " + tiles);
    }
    return wait("level " + std::to_string(finest_level()));
}

Smoke::Verdict Smoke::check_detail_arrives() {
    const Verdict verdict = wait_for_finest();
    if (verdict.kind == Verdict::Kind::passed && views().drawn.detail.needed == 0) {
        return fail("no tile was needed; the script is void");
    }
    return verdict;
}

Smoke::Verdict Smoke::check_low_eye() {
    if (phase_ == 0) {
        queue(move_to(map_point()));
        queue(button_step(SDL_BUTTON_LEFT, true));
        queue(move_by(0.0f, to_lowest_px));
        queue(button_step(SDL_BUTTON_LEFT, false));
        phase_ = 1;
        return wait("the events");
    }
    if (views().camera.elevation_deg != lm::orbit_min_elevation_deg) {
        return fail("the drag left the camera at " + num(views().camera.elevation_deg) +
                    " degrees; the script is void");
    }
    // Once the finest level is drawn, for another frame: the camera goes by the last one's.
    if (phase_ == 1) {
        const Verdict verdict = wait_for_finest();
        phase_ = verdict.kind == Verdict::Kind::passed ? 2 : 1;
        return phase_ == 2 ? wait("one more frame") : verdict;
    }
    const lm::vec3 eye = lm::eye_position(views().camera);
    const double ground = views().exaggeration * level_at(controls().map, finest_level(),
                                                          {eye.x, eye.y});
    const double above = eye.z - ground;
    // Less the rounding of adding the lift to the target's height.
    return above >= lm::eye_clearance_m - 1e-6
               ? pass("the eye is " + num(above) + " m above it, " +
                      num(views().camera.target.z -
                          views().exaggeration * views().target_level_m) +
                      " m of that by lifting the camera")
               : fail("the eye is " + num(above) + " m above the ground");
}

Smoke::Verdict Smoke::check_detail_switch() {
    const lm::DrawStats& drawn = views().drawn;
    switch (phase_) {
        case 0:
            switch_detail(views(), controls(), false);
            phase_ = 1;
            return wait("a frame without detail");
        case 1:
            if (drawn.detail.near_level < 0 || drawn.detail.needed != 0 || drawn.detail.made != 0) {
                return fail("detail is off, but the frame went to level " +
                            std::to_string(drawn.detail.near_level));
            }
            switch_detail(views(), controls(), true);
            phase_ = 2;
            return wait("a frame with detail");
        default:
            return wait_for_finest();
    }
}

Smoke::Verdict Smoke::check_look_switch() {
    lm::MapRenderer& map = f_->map;
    const std::optional<lm::Look>& rivers = views().drawn.rivers;
    switch (phase_++) {
        case 0:
            previous_overlay_ = map.overlay();
            map.set_overlay(lm::Overlay::rivers);
            views().look = lm::Look::accurate;
            return wait("a frame in the accurate look");
        case 1:
            if (rivers != lm::Look::accurate) {
                return fail("the accurate look was chosen, but rivers were not drawn in it");
            }
            views().look = lm::Look::scenic;
            return wait("a frame in the scenic look");
        case 2:
            if (rivers != lm::Look::scenic) {
                return fail("the scenic look was chosen, but rivers were not drawn in it");
            }
            map.set_overlay(lm::Overlay::off);
            return wait("a frame without rivers");
        default:
            map.set_overlay(previous_overlay_);
            return rivers ? fail("the overlay is off, but rivers were drawn")
                          : pass("accurate, scenic, then no rivers");
    }
}

// At the closest distance, where the finest level is drawn. The land moves by metres from
// picture to picture, so the eye is raised over some of them (lm::lifted).
Smoke::Verdict Smoke::check_detail_during_run() {
    const lm::DetailStats& detail = views().drawn.detail;
    const auto& last = controls().run.last;
    const bool new_picture =
        std::exchange(detail_generation_, f_->map.generation()) != f_->map.generation();
    const std::string picture = "picture " + std::to_string(detail_pictures_ + 1);
    switch (phase_) {
        case 0:
            queue(move_to(map_point()));
            queue(button_step(SDL_BUTTON_LEFT, true));
            queue(move_by(0.0f, to_look_down_px));
            queue(button_step(SDL_BUTTON_LEFT, false));
            phase_ = 1;
            return wait("the events");
        case 1: {
            if (views().camera.elevation_deg < 30.0) {
                return fail("the drag left the camera at " + num(views().camera.elevation_deg) +
                            " degrees; the script is void");
            }
            const Verdict verdict = wait_for_finest();
            if (verdict.kind != Verdict::Kind::passed) {
                return verdict;
            }
            start_run(controls());
            detail_pictures_ = 0;
            phase_ = 2;
            return wait("the run's pictures");
        }
        case 2:
            if (!new_picture) {
                return wait(picture);
            }
            // The first one may have been begun before this view was wanted.
            if (detail_pictures_ > 0 &&
                (!detail.settled() || detail.made != 0 || detail.near_level != finest_level())) {
                return fail("the first frame of " + picture + " went to level " +
                            std::to_string(detail.near_level) + ", made " +
                            std::to_string(detail.made) + " tiles and missed " +
                            std::to_string(detail.missing) + " of " +
                            std::to_string(detail.needed));
            }
            if (++detail_pictures_ <= 3) {
                return wait(picture);
            }
            switch_detail(views(), controls(), false);
            detail_pictures_ = 0;
            phase_ = 3;
            return wait("a picture without tiles");
        case 3:
            if (detail.near_level < 0 || detail.needed != 0 || detail.made != 0) {
                return fail("detail is off, but a frame of the run went to level " +
                            std::to_string(detail.near_level));
            }
            if (!new_picture) {
                return wait("a picture without tiles");
            }
            // Two can have been begun before the worker heard of the switch.
            if (last->tiles != 0) {
                return ++detail_pictures_ <= 2
                           ? wait("a picture without tiles")
                           : fail("detail is off, but " + picture + " since then brought " +
                                  std::to_string(last->tiles) + " tiles");
            }
            switch_detail(views(), controls(), true);
            controls().sim.pause();
            phase_ = 4;
            return wait("the run to stop");
        case 4:
            if (!settled()) {
                return wait("the run to stop");
            }
            phase_ = 5;
            return wait("detail to return");
        default:
            return wait_for_finest();
    }
}

Smoke::Verdict Smoke::check_detail_of_new_map() {
    const lm::DrawStats& drawn = views().drawn;
    switch (phase_) {
        case 0:
            detail_generation_ = f_->map.generation();
            generate_action(controls());
            phase_ = 1;
            return wait("the new map");
        case 1:
            if (f_->map.generation() == detail_generation_) {
                return wait("the new map");
            }
            // The first frame of the new map.
            if (drawn.detail.made == 0 || drawn.tiles_cached != drawn.detail.made) {
                return fail("the new map's first frame made " +
                            std::to_string(drawn.detail.made) + " tiles and had " +
                            std::to_string(drawn.tiles_cached) + ": old ones were kept");
            }
            phase_ = 2;
            return wait("its detail");
        default:
            return wait_for_finest();
    }
}
