#include "core/model.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace lm {
namespace {

// v turned about a way of length 1 (Rodrigues).
vec3 turned_about(vec3 v, vec3 way, double angle_rad) {
    const double c = std::cos(angle_rad);
    return c * v + std::sin(angle_rad) * cross(way, v) + ((1.0 - c) * dot(way, v)) * way;
}

}  // namespace

PartAxes part_axes(const std::optional<ModelAxis>& turns, const ModelPlace& place) {
    const CameraBasis& axes = place.axes;
    const auto drawn = [&axes](vec3 v) {
        return v.x * axes.right + v.y * axes.forward + v.z * axes.up;
    };
    if (!turns) {
        return {.x = axes.right, .y = axes.forward, .z = axes.up, .offset = {}};
    }
    const ModelAxis& axis = *turns;
    const auto turned = [&](vec3 v) { return turned_about(v, axis.way, place.turned_rad); };
    return {.x = drawn(turned({1.0, 0.0, 0.0})),
            .y = drawn(turned({0.0, 1.0, 0.0})),
            .z = drawn(turned({0.0, 0.0, 1.0})),
            .offset = drawn(axis.at - turned(axis.at))};
}

double model_radius_m(const Model& model) {
    double radius = 0.0;
    for (const ModelPart& part : model.parts) {
        const vec3 middle = part.turns ? part.turns->at : vec3{};
        for (const ModelVertex& vertex : part.vertices) {
            radius = std::max(radius, length(middle) + length(vertex.at - middle));
        }
    }
    return radius;
}

Rgb model_colour(const Rgb& colour, vec3 normal, vec3 sun, double haze) {
    const double light =
        terrain_ambient + (1.0 - terrain_ambient) * std::max(dot(normal, sun), 0.0);
    Rgb seen;
    for (std::size_t c = 0; c < seen.size(); ++c) {
        seen[c] = std::lerp(light * colour[c], sky_horizon_colour[c], haze);
    }
    return seen;
}

}  // namespace lm
