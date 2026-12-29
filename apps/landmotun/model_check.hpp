// The part of `landmotun --check-shading` for 3D models: draws a model with its real shaders
// offscreen and compares the pixels with the same picture worked out on the CPU from
// core/model.hpp and haze_amount.
//
// The CPU sends a ray through each pixel's centre to the nearest triangle, and shades it there.
// Pixels where another triangle lies within a 64th of a pixel are left out, as the GPU places
// corners on a grid of its own.
//
// WHAT THE VIEWS CATCH, each fault tried on purpose in the shaders alone: the ambient light, a
// normal that isn't turned with the model or not made 1 long, a part that doesn't turn, and in
// the view from afar, of the same model 1200 times as large, the haze's two lengths, its colour,
// and the sea's level left out.
#pragma once

#include "core/model.hpp"

// Prints the differences. False if a picture differs by more than its limit, or a view no longer
// shows enough of the model.
bool check_model(const lm::Model& model);
