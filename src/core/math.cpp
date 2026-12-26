#include "core/math.hpp"

#include <cmath>
#include <cstddef>
#include <numbers>
#include <stdexcept>

namespace lm {

vec2 operator+(vec2 a, vec2 b) { return {a.x + b.x, a.y + b.y}; }
vec2 operator-(vec2 a, vec2 b) { return {a.x - b.x, a.y - b.y}; }
vec2 operator*(vec2 v, double s) { return {v.x * s, v.y * s}; }
vec2 operator*(double s, vec2 v) { return v * s; }
vec2 operator/(vec2 v, double s) { return {v.x / s, v.y / s}; }

vec3 operator+(vec3 a, vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
vec3 operator-(vec3 a, vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
vec3 operator*(vec3 v, double s) { return {v.x * s, v.y * s, v.z * s}; }
vec3 operator*(double s, vec3 v) { return v * s; }
vec3 operator/(vec3 v, double s) { return {v.x / s, v.y / s, v.z / s}; }

vec4 operator+(vec4 a, vec4 b) { return {a.x + b.x, a.y + b.y, a.z + b.z, a.w + b.w}; }
vec4 operator-(vec4 a, vec4 b) { return {a.x - b.x, a.y - b.y, a.z - b.z, a.w - b.w}; }
vec4 operator*(vec4 v, double s) { return {v.x * s, v.y * s, v.z * s, v.w * s}; }
vec4 operator*(double s, vec4 v) { return v * s; }
vec4 operator/(vec4 v, double s) { return {v.x / s, v.y / s, v.z / s, v.w / s}; }

double dot(vec2 a, vec2 b) { return a.x * b.x + a.y * b.y; }
double dot(vec3 a, vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
double dot(vec4 a, vec4 b) { return a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w; }

vec3 cross(vec3 a, vec3 b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

// hypot rather than sqrt(dot(v, v)), whose squares overflow or underflow for
// very long or very short vectors.
double length(vec2 v) { return std::hypot(v.x, v.y); }
double length(vec3 v) { return std::hypot(v.x, v.y, v.z); }
double length(vec4 v) { return std::hypot(std::hypot(v.x, v.y), std::hypot(v.z, v.w)); }

namespace {

template <typename Vec>
Vec normalized(Vec v) {
    const double len = length(v);
    if (!(len > 0.0) || !std::isfinite(len)) {
        throw std::invalid_argument("normalize: the length must be positive and finite");
    }
    return v / len;
}

}  // namespace

vec2 normalize(vec2 v) { return normalized(v); }
vec3 normalize(vec3 v) { return normalized(v); }
vec4 normalize(vec4 v) { return normalized(v); }

mat4 identity() {
    mat4 result;
    for (int k = 0; k < 4; ++k) {
        result.at(k, k) = 1.0;
    }
    return result;
}

mat4 operator*(const mat4& a, const mat4& b) {
    mat4 result;
    for (int r = 0; r < 4; ++r) {
        for (int c = 0; c < 4; ++c) {
            double sum = 0.0;
            for (int k = 0; k < 4; ++k) {
                sum += a.at(r, k) * b.at(k, c);
            }
            result.at(r, c) = sum;
        }
    }
    return result;
}

vec4 operator*(const mat4& a, vec4 v) {
    const auto row = [&](int r) {
        return dot(vec4{a.at(r, 0), a.at(r, 1), a.at(r, 2), a.at(r, 3)}, v);
    };
    return {row(0), row(1), row(2), row(3)};
}

mat4 transpose(const mat4& a) {
    mat4 result;
    for (int r = 0; r < 4; ++r) {
        for (int c = 0; c < 4; ++c) {
            result.at(r, c) = a.at(c, r);
        }
    }
    return result;
}

namespace {

// (-1)^(row + col) times the determinant of the 3x3 matrix left after removing
// that row and column.
double cofactor(const mat4& a, int row, int col) {
    double s[3][3] = {};
    for (int r = 0, sr = 0; r < 4; ++r) {
        if (r == row) {
            continue;
        }
        for (int c = 0, sc = 0; c < 4; ++c) {
            if (c == col) {
                continue;
            }
            s[sr][sc] = a.at(r, c);
            ++sc;
        }
        ++sr;
    }
    const double det3 = s[0][0] * (s[1][1] * s[2][2] - s[1][2] * s[2][1]) -
                         s[0][1] * (s[1][0] * s[2][2] - s[1][2] * s[2][0]) +
                         s[0][2] * (s[1][0] * s[2][1] - s[1][1] * s[2][0]);
    return (row + col) % 2 == 0 ? det3 : -det3;
}

}  // namespace

mat4 inverse(const mat4& a) {
    // The inverse is the transposed matrix of cofactors over the determinant.
    mat4 cofactors;
    for (int r = 0; r < 4; ++r) {
        for (int c = 0; c < 4; ++c) {
            cofactors.at(r, c) = cofactor(a, r, c);
        }
    }

    double det = 0.0;
    for (int c = 0; c < 4; ++c) {
        det += a.at(0, c) * cofactors.at(0, c);
    }
    if (det == 0.0 || !std::isfinite(det)) {
        throw std::invalid_argument("inverse: the matrix is singular or not finite");
    }

    mat4 result;
    for (int r = 0; r < 4; ++r) {
        for (int c = 0; c < 4; ++c) {
            result.at(r, c) = cofactors.at(c, r) / det;
            if (!std::isfinite(result.at(r, c))) {
                throw std::invalid_argument("inverse: the result is not finite");
            }
        }
    }
    return result;
}

mat4 translation(vec3 t) {
    mat4 result = identity();
    result.at(0, 3) = t.x;
    result.at(1, 3) = t.y;
    result.at(2, 3) = t.z;
    return result;
}

mat4 perspective_reversed(double fovy_rad, double aspect, double near_dist) {
    // Written as negated conditions so that NaN fails them.
    if (!(fovy_rad > 0.0 && fovy_rad < std::numbers::pi)) {
        throw std::invalid_argument("perspective_reversed: fovy_rad must be between 0 and pi");
    }
    if (!(aspect > 0.0) || !std::isfinite(aspect)) {
        throw std::invalid_argument("perspective_reversed: aspect must be positive and finite");
    }
    if (!(near_dist > 0.0) || !std::isfinite(near_dist)) {
        throw std::invalid_argument(
            "perspective_reversed: near_dist must be positive and finite");
    }

    const double f = 1.0 / std::tan(fovy_rad / 2.0);
    mat4 result;
    result.at(0, 0) = f / aspect;
    result.at(1, 1) = f;
    result.at(2, 3) = near_dist;  // clip z, the same everywhere
    result.at(3, 2) = -1.0;       // clip w = -z_eye
    return result;
}

mat4 look_at(vec3 eye, vec3 target, vec3 up) {
    // The camera's axes in world coordinates. normalize throws for eye ==
    // target, a zero up and non-finite input.
    const vec3 forward = normalize(target - eye);
    const vec3 side = cross(forward, normalize(up));
    if (length(side) < 1e-9) {
        throw std::invalid_argument("look_at: up is parallel to the view direction");
    }
    const vec3 right = normalize(side);
    const vec3 true_up = cross(right, forward);  // unit length: both are, at right angles
    return view_from_axes(eye, forward, right, true_up);
}

mat4 view_from_axes(vec3 eye, vec3 forward, vec3 right, vec3 up) {
    // The rows are the eye axes x = right, y = up and z = -forward. The
    // last column moves the eye to the origin.
    const vec3 rows[3] = {right, up, forward * -1.0};
    mat4 result = identity();
    for (int r = 0; r < 3; ++r) {
        result.at(r, 0) = rows[r].x;
        result.at(r, 1) = rows[r].y;
        result.at(r, 2) = rows[r].z;
        result.at(r, 3) = -dot(rows[r], eye);
    }
    return result;
}

std::array<float, 16> to_float_array(const mat4& a) {
    std::array<float, 16> result{};
    for (std::size_t k = 0; k < result.size(); ++k) {
        result[k] = static_cast<float>(a.m[k]);
    }
    return result;
}

}  // namespace lm
