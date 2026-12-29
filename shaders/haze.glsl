// THE HAZE, for the shaders of all that is drawn in 3D (#include, src/render/shader.hpp). The
// rule is haze_amount in src/core/view3d.hpp; change both together.

uniform float u_haze_distance;      // metres, along level ground at sea level
uniform float u_haze_scale_height;  // metres over which the air thins by 1/e
uniform vec3 u_haze_colour;         // the sky's horizon colour

// The share of a colour replaced by haze, over a way so long between two heights over the drawn
// sea, all in metres. The air thins with the height.
float haze_amount(float way, float height_a, float height_b) {
    float low = min(height_a, height_b);
    float x = abs(height_a - height_b) / u_haze_scale_height;
    // (1 - exp(-x)) / x loses its precision in float near 0.
    float mean = x > 1e-3 ? (1.0 - exp(-x)) / x : 1.0 - 0.5 * x;
    float depth = way / u_haze_distance * exp(-low / u_haze_scale_height) * mean;
    return 1.0 - exp(-depth);
}
