// The table "a run" of `landmotun --frame-times`: how fast a map plays in 3D, with the
// cells alone and with the ground between them, and how long the window stands still for
// each picture.
//
// The map is stepped and its pictures are shown by the app's own functions
// (run_controls.hpp), and each is drawn as in the other tables: offscreen, at 1920 x 1200
// pixels, until the GPU has finished, without the panel or the swap. A frame lasts at
// least 16 ms, as with vsync, so that the worker has the machine to itself between two.
#pragma once

#include "core/config.hpp"
#include "core/view2d.hpp"
#include "core/view3d.hpp"
#include "session/map_data.hpp"

// Plays data, made from settings, from its start for each camera and choice of detail.
void run_times(const lm::Config& settings, const lm::MapData& data, lm::ViewportPx picture,
               const lm::OrbitCamera& whole, const lm::OrbitCamera& closest_low);
