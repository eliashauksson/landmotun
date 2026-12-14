#include "smoke.hpp"

#include "run_controls.hpp"

// The smoke run's checks of the ground between the cells, at the closest distance.

namespace {

constexpr int most_detail_frames = 300;
// A drag from the window's middle that ends at the lowest elevation, inside the window:
// with the pointer outside it, Dear ImGui would read the real one.
constexpr float to_lowest_px = -360.0f;

}  // namespace

Smoke::Verdict Smoke::wait_for_finest() {
    const lm::DrawStats& drawn = views().drawn;
    if (drawn.floor_level == finest_level()) {
        return pass("level " + std::to_string(drawn.floor_level) + " after " +
                    std::to_string(detail_frames_) + " frames, " +
                    std::to_string(drawn.tiles_needed) + " tiles in view");
    }
    if (++detail_frames_ > most_detail_frames) {
        return fail("still at level " + std::to_string(drawn.floor_level) + " after " +
                    std::to_string(most_detail_frames) + " frames, with " +
                    std::to_string(drawn.tiles_needed) + " tiles needed");
    }
    return wait("level " + std::to_string(finest_level()));
}

Smoke::Verdict Smoke::check_detail_arrives() {
    if (phase_ == 0) {
        detail_frames_ = 0;
        phase_ = 1;
    }
    const Verdict verdict = wait_for_finest();
    if (verdict.kind == Verdict::Kind::passed && views().drawn.tiles_needed == 0) {
        return fail("no tile was needed; the script is void");
    }
    return verdict;
}

Smoke::Verdict Smoke::check_low_eye() {
    if (phase_ == 0) {
        detail_frames_ = 0;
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
            if (drawn.floor_level != 0 || drawn.tiles_needed != 0 || drawn.tiles_made != 0) {
                return fail("detail is off, but the frame went to level " +
                            std::to_string(drawn.floor_level));
            }
            switch_detail(views(), controls(), true);
            detail_frames_ = 0;
            phase_ = 2;
            return wait("a frame with detail");
        default:
            return wait_for_finest();
    }
}

Smoke::Verdict Smoke::check_detail_during_run() {
    const lm::DrawStats& drawn = views().drawn;
    switch (phase_) {
        case 0:
            start_run(controls());
            baseline_steps_ = shown_steps();
            phase_ = 1;
            return wait("the run to start");
        case 1:
            if (!controls().run.status.playing) {
                return wait("the run to start");
            }
            if (drawn.floor_level != 0 || drawn.tiles_needed != 0) {
                return fail("a frame of the run went to level " +
                            std::to_string(drawn.floor_level));
            }
            if (shown_steps() < baseline_steps_ + 3) {
                return wait("3 steps shown while playing");
            }
            controls().sim.pause();
            phase_ = 2;
            return wait("the run to stop");
        case 2:
            if (!settled()) {
                return wait("the run to stop");
            }
            detail_frames_ = 0;
            phase_ = 3;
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
            if (drawn.tiles_made == 0 || drawn.tiles_cached != drawn.tiles_made) {
                return fail("the new map's first frame made " +
                            std::to_string(drawn.tiles_made) + " tiles and had " +
                            std::to_string(drawn.tiles_cached) + ": old ones were kept");
            }
            detail_frames_ = 0;
            phase_ = 2;
            return wait("its detail");
        default:
            return wait_for_finest();
    }
}
