// `landmotun --frame-times`: how long the 3D view of the loaded map takes to draw,
// from fixed cameras and in flight, so that two versions of the renderer can be compared.
//
// It measures drawing the sky and the terrain into an offscreen picture of 1920 x
// 1200 pixels with the app's samples, whatever the window's size, and the mean of the samples
// into a second one in the window's place, until the GPU has finished. Not in it: Dear ImGui,
// the swap and vsync, so the app's own frame takes longer. Needs a GPU; compare figures of a release build only.
//
// Each fixed camera is measured in both looks (lm::Look), with the cells alone and with the
// ground between them, whose tiles are made anew for it. Then what those tiles cost: the time
// of a frame's, and how turning and the wheel keep up.
//
// "In flight": the same for the free camera, in the scenic look with the app's own number of tiles
// a frame, those of the reserve for the eye 1.5 s later included (lm::reserve_ahead_s): how long
// each frame takes, and how much of it is drawn coarser than wanted. It moves on by 1/30 s a
// frame, however long the frame took. On four movements of 10 s it goes over the land by itself,
// 100 m (drawn) over the highest ground of the next 600 m of its way. On two flights of 14 s it is
// behind a plane that flies by the rules of core/flight.hpp as if there were no ground: "loop", S
// held from 300 m above the ground, and "roll, pull", D and then S from 700 m. On all six
// the plane is drawn, as far ahead of the eye as in the app.
//
// Last, how fast the map plays (run_times.hpp).
#pragma once

#include <vector>

#include "core/config.hpp"
#include "render/map_view.hpp"
#include "render/model_view.hpp"
#include "session/map_data.hpp"

// The middle one of these, at least one; sorts them.
double median(std::vector<double>& values);

// map and data are the same map, made from settings. Prints a table, one line a camera,
// then the others, and returns the exit status, 0.
int frame_times(const lm::MapRenderer& map, const lm::MapData& data,
                const lm::Config& settings, const lm::ModelRenderer& plane_model);
