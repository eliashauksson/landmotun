#include "core/plane_shape.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <span>
#include <utility>

namespace lm {
namespace {

constexpr Rgb white{0.93, 0.93, 0.90};
constexpr Rgb red{0.76, 0.17, 0.14};
constexpr Rgb dark_glass{0.13, 0.18, 0.24};

using Outline = std::vector<vec3>;

// Adds a triangle and its mirror image; none where two corners are one.
void add(std::vector<PlaneTriangle>& shape, vec3 a, vec3 b, vec3 c, const Rgb& colour) {
    if (a == b || b == c || c == a) {
        return;
    }
    const auto mirrored = [](vec3 v) { return vec3{-v.x, v.y, v.z}; };
    shape.push_back({{a, b, c}, colour});
    shape.push_back({{mirrored(a), mirrored(c), mirrored(b)}, colour});
}

// Closes an outline with a fan; the other way round where it faces back.
void add_end(std::vector<PlaneTriangle>& shape, const Outline& outline, bool back,
             const Rgb& colour) {
    for (std::size_t k = 1; k + 1 < outline.size(); ++k) {
        vec3 b = outline[k];
        vec3 c = outline[k + 1];
        if (back) {
            std::swap(b, c);
        }
        add(shape, outline[0], b, c, colour);
    }
}

// Adds the right half of a part and its mirror image. The surface runs from outline to outline,
// which have equally many points; cross(along an outline, to the next one) points outwards.
// colours are those between the outlines.
void add_part(std::vector<PlaneTriangle>& shape, std::span<const Outline> outlines,
              std::span<const Rgb> colours) {
    for (std::size_t s = 0; s + 1 < outlines.size(); ++s) {
        const Outline& from = outlines[s];
        const Outline& to = outlines[s + 1];
        for (std::size_t k = 0; k + 1 < from.size(); ++k) {
            add(shape, from[k], from[k + 1], to[k + 1], colours[s]);
            add(shape, from[k], to[k + 1], to[k], colours[s]);
        }
    }
}

// From the tail to the nose, half a hexagon each: from the top over the right side to the bottom.
void add_body(std::vector<PlaneTriangle>& shape) {
    const auto ring = [](double y, double half_width, double bottom, double top) {
        const double slant = 0.3 * (top - bottom);
        return Outline{{0.0, y, top},
                       {half_width, y, top - slant},
                       {half_width, y, bottom + slant},
                       {0.0, y, bottom}};
    };
    const std::array outlines{ring(-4.9, 0.07, 0.10, 0.36), ring(-1.6, 0.46, -0.45, 0.42),
                              ring(1.6, 0.54, -0.62, 0.42), ring(3.0, 0.38, -0.42, 0.24),
                              ring(3.4, 0.0, -0.08, -0.08)};
    add_end(shape, outlines.front(), true, white);
    add_part(shape, outlines, std::array{white, white, white, red});
}

// From the tail to the windscreen: its top, the wing's height at the middle, its side, and its
// foot inside the body.
void add_cabin(std::vector<PlaneTriangle>& shape) {
    const auto ring = [](double y, double top_half_width, double top) {
        return Outline{{0.0, y, top}, {top_half_width, y, top}, {0.45, y, 0.2}, {0.0, y, 0.2}};
    };
    const std::array outlines{ring(-2.3, 0.30, 0.38), ring(-0.7, 0.42, 1.0),
                              ring(0.9, 0.42, 1.0), ring(1.9, 0.38, 0.36)};
    add_end(shape, outlines.front(), true, dark_glass);
    add_part(shape, outlines, std::array{dark_glass, dark_glass, dark_glass});
    add_end(shape, outlines.back(), false, dark_glass);
}

// A wing's section: from its leading edge over the top to the trailing edge and back below.
Outline wing_section(double x, double leading, double trailing, double z, double half_thickness) {
    const double thickest = std::lerp(leading, trailing, 0.35);
    return {{x, leading, z},
            {x, thickest, z + half_thickness},
            {x, trailing, z},
            {x, thickest, z - half_thickness},
            {x, leading, z}};
}

void add_wings(std::vector<PlaneTriangle>& shape) {
    const std::array wing{wing_section(0.0, 1.15, -0.75, 1.02, 0.17),
                          wing_section(4.3, 1.00, -0.60, 1.17, 0.14),
                          wing_section(5.5, 0.75, -0.45, 1.21, 0.09)};
    add_part(shape, wing, std::array{white, red});
    add_end(shape, wing.back(), false, red);
    const std::array tail{wing_section(0.0, -3.75, -4.75, 0.26, 0.08),
                          wing_section(1.75, -4.00, -4.70, 0.26, 0.06)};
    add_part(shape, tail, std::array<Rgb, 1>{white});
    add_end(shape, tail.back(), false, white);
}

// Upwards: the trailing edge, the right side and the leading edge.
void add_fin(std::vector<PlaneTriangle>& shape) {
    const auto section = [](double z, double leading, double trailing, double half_thickness) {
        return Outline{{0.0, trailing, z},
                       {half_thickness, std::lerp(leading, trailing, 0.35), z},
                       {0.0, leading, z}};
    };
    const std::array outlines{section(0.2, -3.3, -4.85, 0.07), section(1.75, -4.3, -4.9, 0.05)};
    add_end(shape, outlines.front(), true, red);
    add_part(shape, outlines, std::array<Rgb, 1>{red});
    add_end(shape, outlines.back(), false, red);
}

std::vector<PlaneTriangle> make_shape() {
    std::vector<PlaneTriangle> shape;
    add_body(shape);
    add_cabin(shape);
    add_wings(shape);
    add_fin(shape);
    return shape;
}

std::array<float, 3> floats(double a, double b, double c) {
    return {static_cast<float>(a), static_cast<float>(b), static_cast<float>(c)};
}

}  // namespace

const std::vector<PlaneTriangle>& plane_shape() {
    static const std::vector<PlaneTriangle> shape = make_shape();
    return shape;
}

Rgb plane_colour(const Rgb& colour, vec3 normal, vec3 sun, double haze) {
    const double light =
        terrain_ambient + (1.0 - terrain_ambient) * std::max(dot(normal, sun), 0.0);
    Rgb seen;
    for (std::size_t c = 0; c < seen.size(); ++c) {
        seen[c] = std::lerp(light * colour[c], sky_horizon_colour[c], haze);
    }
    return seen;
}

std::vector<PlaneVertex> plane_vertices(const Flight& flight, double exaggeration,
                                        const EyeView& eye, vec3 sun, double sea_m) {
    const EyeView level(line_of_flight(flight, exaggeration));
    const double c = std::cos(flight.bank_rad);
    const double s = std::sin(flight.bank_rad);
    const vec3 right = c * level.basis.right - s * level.basis.up;
    const vec3 up = c * level.basis.up + s * level.basis.right;
    const vec3 from_eye = level.position - eye.position;
    const double eye_over_sea_m = eye.position.z - exaggeration * sea_m;
    std::vector<PlaneVertex> vertices;
    vertices.reserve(3 * plane_shape().size());
    for (const PlaneTriangle& triangle : plane_shape()) {
        std::array<vec3, 3> at;
        for (std::size_t k = 0; k < at.size(); ++k) {
            const vec3& corner = triangle.corners[k];
            at[k] = from_eye + corner.x * right + corner.y * level.basis.forward + corner.z * up;
        }
        const vec3 normal = normalize(cross(at[1] - at[0], at[2] - at[0]));
        for (const vec3& corner : at) {
            const double haze =
                haze_amount(length(corner), eye_over_sea_m, eye_over_sea_m + corner.z);
            const Rgb colour = plane_colour(triangle.colour, normal, sun, haze);
            vertices.push_back({floats(corner.x, corner.y, corner.z),
                                floats(colour[0], colour[1], colour[2])});
        }
    }
    return vertices;
}

}  // namespace lm
