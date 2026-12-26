#pragma once

// Vectors and 4x4 matrices for the 3D view. Doubles throughout (PLAN.md D10);
// to_float_array makes the float copy that is uploaded to the GPU.
//
// MATRICES multiply column vectors: M * v, and (A * B) * v applies B first.
// Storage is column-major, as OpenGL expects: the element in row r, column c is
// m[c * 4 + r]. Each column is four consecutive values, so the translation of
// an affine matrix is m[12], m[13], m[14].
//
// WORLD coordinates are metres with x east and y north, as in core/view2d.hpp,
// and z up (elevation). A camera therefore passes up = {0, 0, 1} to look_at.
//
// EYE coordinates are right-handed, as in OpenGL: the camera is at the origin
// and looks along -z, with x to the right and y up.
//
// NDC: x and y run from -1 to 1 inside the view. The depth is REVERSED: z is 1 on
// the near plane and falls towards 0 with distance, with no far plane. Far
// distances crowd together near 0, which is where floats are finest, so the two
// even out: a float depth buffer tells apart distances that differ by about 1e-7
// of themselves, near and far alike. OpenGL has to be told (perspective_reversed).
//
// Functions that cannot give a meaningful result throw std::invalid_argument.
// The arithmetic operators, dot, cross, length, transpose and translation never
// throw and do not check their input.

#include <array>
#include <numbers>

namespace lm {

inline constexpr double radians_per_degree = std::numbers::pi / 180.0;

struct vec2 {
    double x = 0.0;
    double y = 0.0;

    bool operator==(const vec2&) const = default;
};

struct vec3 {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;

    bool operator==(const vec3&) const = default;
};

struct vec4 {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
    double w = 0.0;

    bool operator==(const vec4&) const = default;
};

vec2 operator+(vec2 a, vec2 b);
vec2 operator-(vec2 a, vec2 b);
vec2 operator*(vec2 v, double s);
vec2 operator*(double s, vec2 v);
vec2 operator/(vec2 v, double s);

vec3 operator+(vec3 a, vec3 b);
vec3 operator-(vec3 a, vec3 b);
vec3 operator*(vec3 v, double s);
vec3 operator*(double s, vec3 v);
vec3 operator/(vec3 v, double s);

vec4 operator+(vec4 a, vec4 b);
vec4 operator-(vec4 a, vec4 b);
vec4 operator*(vec4 v, double s);
vec4 operator*(double s, vec4 v);
vec4 operator/(vec4 v, double s);

double dot(vec2 a, vec2 b);
double dot(vec3 a, vec3 b);
double dot(vec4 a, vec4 b);

// Right-handed: cross(x axis, y axis) is the z axis.
vec3 cross(vec3 a, vec3 b);

double length(vec2 v);
double length(vec3 v);
double length(vec4 v);

// v scaled to length 1. Throws if the length is 0 or not finite.
vec2 normalize(vec2 v);
vec3 normalize(vec3 v);
vec4 normalize(vec4 v);

struct mat4 {
    double m[16] = {};  // column-major; all zeros by default

    // Row r, column c, both in 0..3.
    double& at(int r, int c) { return m[c * 4 + r]; }
    double at(int r, int c) const { return m[c * 4 + r]; }

    bool operator==(const mat4&) const = default;
};

mat4 identity();

mat4 operator*(const mat4& a, const mat4& b);
vec4 operator*(const mat4& a, vec4 v);

mat4 transpose(const mat4& a);

// By cofactors. Throws if the determinant is exactly 0 or the result would not
// be finite. A matrix that is singular only up to rounding is NOT detected and
// gives a meaningless result.
mat4 inverse(const mat4& a);

// Moves points (w = 1) by t and leaves directions (w = 0) unchanged.
mat4 translation(vec3 t);

// Eye coordinates to clip coordinates, with reversed depth (NDC above) and no far
// plane. fovy_rad is the full vertical field of view in radians, aspect is width
// / height, and near_dist is the distance of the near plane in front of the
// camera. A point in front of the camera gets clip w > 0, equal to its distance
// along the view direction, and NDC z = near_dist / w: 1 on the near plane, above
// 1 nearer than it. Needs glClipControl(GL_LOWER_LEFT, GL_ZERO_TO_ONE), a depth
// compare of "greater", a depth cleared to 0 and a float depth buffer. Throws
// unless 0 < fovy_rad < pi and aspect and near_dist are positive and finite.
mat4 perspective_reversed(double fovy_rad, double aspect, double near_dist);

// The matrix of gluLookAt: world coordinates to eye coordinates, for a camera
// at eye looking at target. up sets which way is up on screen; it need not be
// a unit vector or perpendicular to the view direction. Throws if eye equals
// target, if up is zero, if the sine of the angle between up and the view
// direction is below 1e-9 (looking straight down with up = {0, 0, 1}), or if an
// argument is not finite.
mat4 look_at(vec3 eye, vec3 target, vec3 up);

// The same matrix for a camera at eye with these axes, which must be unit vectors at right
// angles to one another, with cross(right, forward) = up. Never throws.
mat4 view_from_axes(vec3 eye, vec3 forward, vec3 right, vec3 up);

// The same 16 values in the same order, as floats for glUniformMatrix4fv with
// transpose = GL_FALSE. Combine matrices in double first and convert the
// product: world coordinates reach 1e5 m, where floats are 8 mm apart.
std::array<float, 16> to_float_array(const mat4& a);

}  // namespace lm
