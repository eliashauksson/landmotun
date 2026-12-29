#include "model_check.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <numbers>
#include <vector>

#include "core/math.hpp"
#include "core/view2d.hpp"
#include "core/view3d.hpp"
#include "render/gl_context.hpp"
#include "render/model_view.hpp"
#include "sim/hillshade.hpp"

namespace {

constexpr lm::ViewportPx viewport{400, 300};
constexpr int pixels = viewport.width * viewport.height;
// As for the ground's scenes (shading_check.cpp): float against double.
constexpr int channel_limit = 1;
constexpr double grid_px = 1.0 / 64.0;
constexpr int fewest_compared = 4000;
constexpr int fewest_between = 100;  // pixels on the outline
constexpr double exaggeration = 2.0;
constexpr double sea_m = -60.0;

struct View {
    const char* name;
    double scale;       // of the model
    lm::vec3 from;      // the eye from the model, in the model's own size
    double turned_rad;  // the parts that turn
};
constexpr std::array views{View{"from behind", 1.0, {5.0, -14.0, 6.0}, 0.0},
                           View{"from the front", 1.0, {-4.0, 11.0, -2.0}, 0.7},
                           View{"from afar", 1200.0, {-9.0, 14.0, 1.0}, 2.0}};

// A triangle as drawn, from the eye.
struct Triangle {
    std::array<lm::vec3, 3> at;
    std::array<lm::vec3, 3> normal;
    std::array<lm::Rgb, 3> colour;
};

// A bend and a bank, so that no axis of the model is one of the world.
lm::CameraBasis tilted_axes() {
    const lm::CameraBasis level = lm::level_axes(130.0, 20.0);
    const double bank = 0.6;
    const lm::vec3 right = std::cos(bank) * level.right - std::sin(bank) * level.up;
    return {.forward = level.forward, .right = right, .up = lm::cross(right, level.forward)};
}

lm::Model scaled(lm::Model model, double scale) {
    for (lm::ModelPart& part : model.parts) {
        for (lm::ModelVertex& vertex : part.vertices) {
            vertex.at = scale * vertex.at;
        }
        if (part.turns) {
            part.turns->at = scale * part.turns->at;
        }
    }
    return model;
}

std::vector<Triangle> drawn_triangles(const lm::Model& model, const lm::ModelPlace& place,
                                      lm::vec3 eye) {
    std::vector<Triangle> triangles;
    for (const lm::ModelPart& part : model.parts) {
        const lm::PartAxes axes = lm::part_axes(part.turns, place);
        for (const auto& corners : part.triangles) {
            Triangle& triangle = triangles.emplace_back();
            for (std::size_t c = 0; c < 3; ++c) {
                const lm::ModelVertex& vertex = part.vertices[corners[c]];
                triangle.at[c] = place.at - eye + axes.offset + axes.turned(vertex.at);
                triangle.normal[c] = axes.turned(vertex.normal);
                triangle.colour[c] = vertex.colour;
            }
        }
    }
    return triangles;
}

// What a ray from the eye meets first.
struct Hit {
    int triangle = -1;
    double along = 0.0;  // in lengths of the ray
    std::array<double, 3> weights{};  // of its corners
};

// Takes the triangle if the ray meets it, nearer than hit.
void meet(const lm::vec3& ray, const std::vector<Triangle>& triangles, int k, Hit& hit) {
    const auto& [a, b, c] = triangles[static_cast<std::size_t>(k)].at;
    const lm::vec3 normal = lm::cross(b - a, c - a);
    const double towards = lm::dot(normal, ray);
    if (towards == 0.0) {
        return;
    }
    const double along = lm::dot(normal, a) / towards;
    if (along <= 0.0 || (hit.triangle >= 0 && along >= hit.along)) {
        return;
    }
    const lm::vec3 at = along * ray;
    const double whole = lm::dot(normal, normal);
    const std::array<double, 3> weights{lm::dot(lm::cross(c - b, at - b), normal) / whole,
                                        lm::dot(lm::cross(a - c, at - c), normal) / whole,
                                        lm::dot(lm::cross(b - a, at - a), normal) / whole};
    if (std::ranges::min(weights) >= 0.0) {
        hit = {.triangle = k, .along = along, .weights = weights};
    }
}

// The pixel's centre, and the points a grid_px to its four sides.
constexpr std::array<lm::vec2, 5> places_in_pixel{
    lm::vec2{0.5, 0.5}, {0.5 - grid_px, 0.5}, {0.5 + grid_px, 0.5}, {0.5, 0.5 - grid_px},
    {0.5, 0.5 + grid_px}};
using PixelHits = std::array<Hit, places_in_pixel.size()>;

// Of every pixel, bottom row first.
std::vector<PixelHits> hits_of(const std::vector<Triangle>& triangles,
                               const lm::CameraBasis& basis) {
    const double half_height = std::tan(lm::orbit_fovy_deg * std::numbers::pi / 360.0);
    const double px = 2.0 * half_height / viewport.height;  // at distance 1
    std::vector<PixelHits> hits(static_cast<std::size_t>(pixels));
    for (int k = 0; k < static_cast<int>(triangles.size()); ++k) {
        // The pixels around it. Every corner is in front of the eye.
        lm::vec2 low{1e9, 1e9};
        lm::vec2 high{-1e9, -1e9};
        for (const lm::vec3& at : triangles[static_cast<std::size_t>(k)].at) {
            const double depth = lm::dot(at, basis.forward);
            const lm::vec2 seen{lm::dot(at, basis.right) / depth / px + 0.5 * viewport.width,
                                lm::dot(at, basis.up) / depth / px + 0.5 * viewport.height};
            low = {std::min(low.x, seen.x), std::min(low.y, seen.y)};
            high = {std::max(high.x, seen.x), std::max(high.y, seen.y)};
        }
        const auto pixel = [](double at, int size) {
            return static_cast<int>(std::clamp(std::floor(at), 0.0, size - 1.0));
        };
        for (int y = pixel(low.y - 1.0, viewport.height); y <= pixel(high.y + 1.0, viewport.height);
             ++y) {
            for (int x = pixel(low.x - 1.0, viewport.width);
                 x <= pixel(high.x + 1.0, viewport.width); ++x) {
                PixelHits& of_pixel = hits[static_cast<std::size_t>(y * viewport.width + x)];
                for (std::size_t p = 0; p < places_in_pixel.size(); ++p) {
                    const lm::vec3 ray =
                        basis.forward +
                        (px * (x + places_in_pixel[p].x - 0.5 * viewport.width)) * basis.right +
                        (px * (y + places_in_pixel[p].y - 0.5 * viewport.height)) * basis.up;
                    meet(ray, triangles, k, of_pixel[p]);
                }
            }
        }
    }
    return hits;
}

lm::Rgb shade(const Triangle& triangle, const std::array<double, 3>& weights, double eye_over_sea) {
    lm::vec3 at;
    lm::vec3 normal;
    lm::Rgb colour{};
    for (std::size_t c = 0; c < 3; ++c) {
        for (std::size_t channel = 0; channel < colour.size(); ++channel) {
            colour[channel] += weights[c] * triangle.colour[c][channel];
        }
        at = at + weights[c] * triangle.at[c];
        normal = normal + weights[c] * triangle.normal[c];
    }
    const lm::SunDirection sun = lm::sun_direction(lm::hillshade_default_azimuth_deg,
                                                   lm::hillshade_default_altitude_deg);
    return lm::model_colour(colour, lm::normalize(normal), {sun.east, sun.north, sun.up},
                            lm::haze_amount(lm::length(at), eye_over_sea, eye_over_sea + at.z));
}

// The same picture with smooth edges must be as plain away from the model's outline, all there,
// and in between on the outline.
bool smooth_edges_fit(const char* name, const lm::OffscreenImage& plain,
                      const std::function<void(lm::SmoothEdges&)>& draw) {
    lm::SmoothEdges edges;
    const lm::OffscreenImage smooth =
        lm::draw_offscreen(viewport.width, viewport.height, true, [&] {
            lm::clear_framebuffer(viewport.width, viewport.height, 0.0f, 0.0f, 0.0f);
            lm::clear_reversed_depth();
            draw(edges);
        });
    // The model's colours are never so dark, and the ground's here is 0.
    const auto light = [](const lm::OffscreenImage& image, std::size_t k) {
        return image.rgb[3 * k] + image.rgb[3 * k + 1] + image.rgb[3 * k + 2];
    };
    int wrong = 0;
    int between = 0;
    for (int y = 1; y < viewport.height - 1; ++y) {
        for (int x = 1; x < viewport.width - 1; ++x) {
            const auto k = static_cast<std::size_t>(y * viewport.width + x);
            int of_model = 0;
            for (int near = 0; near < 9; ++near) {
                const auto beside =
                    k + static_cast<std::size_t>((near / 3) * viewport.width + near % 3) -
                    static_cast<std::size_t>(viewport.width + 1);
                of_model += plain.depth[beside] > 0.0f ? 1 : 0;
            }
            wrong += of_model == 0 && light(smooth, k) > 0 ? 1 : 0;
            wrong += of_model == 9 && light(smooth, k) == 0 ? 1 : 0;
            between += of_model > 0 && of_model < 9 && light(smooth, k) > 0 &&
                               light(smooth, k) < 3 * light(plain, k) / 4
                           ? 1
                           : 0;
        }
    }
    const bool passed = wrong == 0 && between >= fewest_between;
    std::printf("  %-22s smooth edges: %d pixels in between, %d wrong  %s\n", name, between, wrong,
                passed ? "OK" : "FAILED");
    return passed;
}

// Behind the same model at half the way a smooth one must not show.
bool smooth_edges_hidden(const char* name, const std::function<void()>& draw_nearer,
                         const std::function<void(lm::SmoothEdges&)>& draw) {
    lm::SmoothEdges edges;
    const auto picture = [&](bool both) {
        return lm::draw_offscreen(viewport.width, viewport.height, true, [&] {
            lm::clear_framebuffer(viewport.width, viewport.height, 0.0f, 0.0f, 0.0f);
            lm::clear_reversed_depth();
            draw_nearer();
            if (both) {
                draw(edges);
            }
        });
    };
    const lm::OffscreenImage alone = picture(false);
    const lm::OffscreenImage both = picture(true);
    int wrong = 0;
    int changed = 0;
    for (std::size_t k = 0; k < alone.depth.size(); ++k) {
        const bool same = std::equal(alone.rgb.begin() + static_cast<std::ptrdiff_t>(3 * k),
                                     alone.rgb.begin() + static_cast<std::ptrdiff_t>(3 * k + 3),
                                     both.rgb.begin() + static_cast<std::ptrdiff_t>(3 * k));
        wrong += alone.depth[k] > 0.0f && !same ? 1 : 0;
        changed += same ? 0 : 1;
    }
    const bool passed = wrong == 0 && changed >= fewest_between;
    std::printf("  %-22s smooth and partly hidden: %d pixels seen, %d wrong  %s\n", name, changed,
                wrong, passed ? "OK" : "FAILED");
    return passed;
}

bool check_view(const lm::Model& of_true_size, const View& view) {
    const lm::Model model = scaled(of_true_size, view.scale);
    // So high that the largest model reaches down to the sea, where the haze is thick.
    const lm::ModelPlace place{.at = {3000.0, -2000.0, 900.0 + view.scale},
                               .axes = tilted_axes(),
                               .turned_rad = view.turned_rad};
    // The eye looks at the model, upright.
    const lm::vec3 off = view.scale * view.from;
    const lm::vec3 forward = lm::normalize(-1.0 * off);
    const lm::vec3 right = lm::normalize(lm::cross(forward, {0.0, 0.0, 1.0}));
    const lm::EyeView eye(lm::FreeCamera{
        .eye = place.at + off,
        .axes = {.forward = forward, .right = right, .up = lm::cross(right, forward)}});

    const lm::ModelRenderer renderer(LM_SHADER_DIR, model);
    const lm::OffscreenImage gpu =
        lm::draw_offscreen(viewport.width, viewport.height, true, [&] {
            lm::clear_framebuffer(viewport.width, viewport.height, 0.0f, 0.0f, 0.0f);
            lm::clear_reversed_depth();
            renderer.draw(place, eye, viewport, exaggeration, sea_m);
        });

    const std::vector<Triangle> triangles = drawn_triangles(model, place, eye.position);
    const std::vector<PixelHits> hits = hits_of(triangles, eye.basis);
    int compared = 0;
    int left_out = 0;
    int stray = 0;
    int over = 0;
    int largest = 0;
    for (std::size_t k = 0; k < hits.size(); ++k) {
        const Hit& hit = hits[k].front();
        if (std::ranges::any_of(hits[k],
                                [&](const Hit& h) { return h.triangle != hit.triangle; })) {
            ++left_out;
            continue;
        }
        if ((gpu.depth[k] > 0.0f) != (hit.triangle >= 0)) {
            ++stray;
            continue;
        }
        if (hit.triangle < 0) {
            continue;
        }
        const lm::Rgb cpu = shade(triangles[static_cast<std::size_t>(hit.triangle)], hit.weights,
                                  eye.position.z - exaggeration * sea_m);
        int worst = 0;
        for (std::size_t c = 0; c < 3; ++c) {
            const int expected = static_cast<int>(std::lround(255.0 * cpu[c]));
            worst = std::max(worst, std::abs(expected - int{gpu.rgb[3 * k + c]}));
        }
        ++compared;
        largest = std::max(largest, worst);
        over += worst > channel_limit ? 1 : 0;
    }
    const auto draw_smooth = [&](lm::SmoothEdges& edges) {
        renderer.draw_smooth(edges, place, eye, viewport, exaggeration, sea_m);
    };
    lm::ModelPlace nearer = place;
    nearer.at = place.at - 0.5 * (place.at - eye.position);
    const bool smooth_passed =
        smooth_edges_fit(view.name, gpu, draw_smooth) &&
        smooth_edges_hidden(
            view.name, [&] { renderer.draw(nearer, eye, viewport, exaggeration, sea_m); },
            draw_smooth);
    const bool passed =
        smooth_passed && over == 0 && stray == 0 && compared >= fewest_compared;
    std::printf("  %-22s largest %3d (limit %d), over it: %d of %d, left out %d, stray %d  %s\n",
                view.name, largest, channel_limit, over, compared, left_out, stray,
                passed ? "OK" : "FAILED");
    return passed;
}

}  // namespace

bool check_model(const lm::Model& model) {
    std::printf("shading check, 3D model, shader against CPU (bytes, 0..255):\n");
    bool passed = true;
    for (const View& view : views) {
        passed = check_view(model, view) && passed;
    }
    return passed;
}
