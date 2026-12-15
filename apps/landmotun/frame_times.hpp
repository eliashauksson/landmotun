// `landmotun --frame-times`: how long the 3D view of the loaded map takes to draw,
// from fixed cameras, so that two versions of the renderer can be compared.
//
// It measures drawing the sky and the terrain into an offscreen picture of 1920 x
// 1200 pixels, whatever the window's size, until the GPU has finished. Not in it:
// the copy to the window, Dear ImGui, the swap and vsync, so the app's own frame
// takes longer. Needs a GPU; compare figures of a release build only.
//
// Each camera is measured in both looks (lm::Look), with the cells alone and with the
// ground between them, whose tiles are made anew for it. Then what those tiles cost: the time of a frame's, and
// how turning and the wheel keep up. Last, how fast the map plays (run_times.hpp).
#pragma once

#include <vector>

#include "core/config.hpp"
#include "render/map_view.hpp"
#include "session/map_data.hpp"

// The middle one of these, at least one; sorts them.
double median(std::vector<double>& values);

// map and data are the same map, made from settings. Prints a table, one line a camera,
// then the others, and returns the exit status, 0.
int frame_times(const lm::MapRenderer& map, const lm::MapData& data,
                const lm::Config& settings);
