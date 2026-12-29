#pragma once

// A 3D model, such as the plane that is seen in flight: what it holds, and how it is placed, lit
// and hazed. It is made by a script in models/ (tools/model.sh), read by io/model_file.hpp and
// drawn by render/model_view.hpp.
//
// ITS AXES: x to the right, y forwards, z up, in metres. The place it is drawn at is at 0.
//
// AS DRAWN. A model keeps its proportions whatever the exaggeration of the heights: only its
// place is a drawn one. A corner p of a part is drawn at
//   place.at + q.x * right + q.y * forward + q.z * up     with the axes of place.axes,
// where q is p, or, for a part that turns, p turned about the part's axis by the angle asked for,
// counter-clockwise seen from where the axis points to.
//
// THE LIGHT is the ground's (LOOK, core/view3d.hpp), without its shadows, as it has none:
//   share  = terrain_ambient + (1 - terrain_ambient) * max(normal . sun, 0)
//   colour = the haze's share (haze_amount) of sky_horizon_colour, the rest share * its own
// shaders/model.vert repeats AS DRAWN and shaders/model.frag THE LIGHT; `landmotun
// --check-shading` compares them with the functions here.

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "core/colour_scales.hpp"
#include "core/math.hpp"
#include "core/view3d.hpp"

namespace lm {

struct ModelVertex {
    vec3 at;
    vec3 normal;  // of length 1, outwards
    Rgb colour;
};

struct ModelAxis {
    vec3 at;
    vec3 way;  // of length 1
};

struct ModelPart {
    std::string name;
    std::vector<ModelVertex> vertices;
    // Counter-clockwise seen from outside.
    std::vector<std::array<std::uint32_t, 3>> triangles;
    std::optional<ModelAxis> turns;
};

struct Model {
    std::uint64_t made_from = 0;  // the hash of its scripts (models/make.py)
    std::vector<ModelPart> parts;
};

struct ModelPlace {
    vec3 at;  // z is a drawn height
    CameraBasis axes;
    double turned_rad = 0.0;  // by how much the parts that turn have
};

// How a part's corners and normals become drawn ones: p at offset + p.x * x + p.y * y + p.z * z,
// a normal without the offset.
struct PartAxes {
    vec3 x, y, z;
    vec3 offset;  // from place.at

    vec3 turned(vec3 v) const { return v.x * x + v.y * y + v.z * z; }
};
// turns is the part's.
PartAxes part_axes(const std::optional<ModelAxis>& turns, const ModelPlace& place);

// No corner is ever drawn further than this from place.at, however the parts are turned.
double model_radius_m(const Model& model);

// The colour of a surface that faces normal, with sun the direction to the sun, both of
// length 1, and haze from 0 to 1.
Rgb model_colour(const Rgb& colour, vec3 normal, vec3 sun, double haze);

}  // namespace lm
