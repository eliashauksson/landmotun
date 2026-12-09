#include "shading_check.hpp"

#include <algorithm>
#include <array>
#include <bitset>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <optional>
#include <vector>

#include "core/view3d.hpp"
#include "io/preview.hpp"
#include "render/gl_context.hpp"
#include "shading_scenes.hpp"
#include "sim/hillshade.hpp"

namespace {

// The largest difference allowed in a channel, in bytes. The shaders work in
// float and the CPU in double, so a channel may round to the neighbouring byte;
// anything more is a real difference. Every picture measured has stayed within
// it (the 2D map and the 3D scenes, on Intel Iris Xe).
constexpr int channel_limit = 1;

// A pixel whose water depth is this close to 0 beside a wet corner is not
// compared: float and double may disagree about which side of the shore it is.
constexpr double shore_margin_m = 1e-3;

// A pixel whose centre is this close to an edge of the front-most triangle is not
// compared. A rasteriser snaps vertices to a grid of subpixels, so on the
// outline of a ridge it can show the surface behind where the CPU shows the
// ridge, or the other way round.
constexpr double edge_margin_px = 1.0 / 128.0;

constexpr std::size_t branch_count = static_cast<std::size_t>(Branch::count);
constexpr std::array<const char*, branch_count> branch_names = {
    "land", "water", "rock", "unlit", "river", "river capped", "last band", "sand", "part sand"};

using Branches = std::array<std::size_t, branch_count>;
using Shows = std::bitset<branch_count>;  // what one pixel shows
using Rgb = std::array<double, 3>;

void mark(Shows& shows, Branch branch) {
    shows.set(static_cast<std::size_t>(branch));
}

// The largest difference between the channels of two RGB pixels.
int channel_difference(const std::uint8_t* a, const std::uint8_t* b) {
    int worst = 0;
    for (std::size_t c = 0; c < 3; ++c) {
        worst = std::max(worst, std::abs(int{a[c]} - int{b[c]}));
    }
    return worst;
}

// Renders the map with one pixel per cell and compares it with colour.png's
// pixels.
bool check_map(const lm::MapRenderer& map, const lm::Field2D<double>& z) {
    const std::vector<std::uint8_t> cpu = lm::colour_pixels(z, lm::hillshade(z));
    const std::vector<std::uint8_t> gpu = map.render_one_pixel_per_cell();
    if (cpu.size() != gpu.size()) {
        std::fprintf(stderr, "landmotun: shading check: image sizes differ\n");
        return false;
    }
    int largest = 0;
    std::size_t differing = 0;
    std::size_t too_different = 0;
    for (std::size_t pixel = 0; pixel < cpu.size() / 3; ++pixel) {
        const int worst = channel_difference(&cpu[3 * pixel], &gpu[3 * pixel]);
        largest = std::max(largest, worst);
        differing += worst > 0 ? 1u : 0u;
        too_different += worst > channel_limit ? 1u : 0u;
    }
    const bool passed = largest <= channel_limit;
    std::printf("shading check, 2D map, %d x %d cells, shader against CPU (bytes, 0..255):\n",
                z.nx(), z.ny());
    std::printf("  largest channel difference: %d\n", largest);
    std::printf("  pixels differing at all:    %zu of %zu\n", differing, cpu.size() / 3);
    std::printf("  pixels over the limit:      %zu\n", too_different);
    std::printf("%s\n", passed ? "OK" : "FAILED");
    return passed;
}

// What the vertex shader gives one mesh vertex, and where it lands.
struct Vertex {
    lm::vec4 clip;
    lm::vec3 position;  // as drawn, relative to the anchor
    double elevation = 0.0;
    double water_depth = 0.0;
    double slope_x = 0.0;  // true dz/dx
    double slope_y = 0.0;
    double sand = 0.0;  // share of the sediment tint
};

// One view of one scene on the CPU: the mesh and what the shading reads.
class Reference {
public:
    Reference(const Scene& scene, const SceneView& view, const lm::MapRenderer& map);

    struct Pixel {
        bool covered = false;  // by the mesh; else sky
        bool on_shore = false;  // too close to a shoreline to compare
        bool on_edge = false;   // too close to a triangle's edge to compare
        std::array<std::uint8_t, 3> rgb{};
        Shows shows;
    };
    // Every pixel, bottom row first.
    std::vector<Pixel> picture() const;

private:
    struct Triangle {
        std::array<std::size_t, 3> corner;
        bool last_band = false;
    };
    using Weights = std::array<double, 3>;
    struct Box {
        int x0, x1, y0, y1;  // pixels, inclusive
    };

    void add_vertices(const lm::MapExtent& extent, const lm::mat4& mvp);
    // The weights of the triangle's corners, for perspective-correct values, at
    // pixel position (px, py) of its plane. Nothing where that is not defined.
    std::optional<Weights> weights(const Triangle& triangle, double px, double py) const;
    // The pixels the triangle can cover.
    Box screen_box(const Triangle& triangle) const;
    // At each pixel's centre: the nearest triangle, if any, and whether an edge
    // of it, or of one that would be nearer, passes within edge_margin_px.
    struct Seen {
        std::optional<std::size_t> triangle;
        double depth = std::numeric_limits<double>::infinity();
        double edge_depth = std::numeric_limits<double>::infinity();
        bool on_edge() const {
            return edge_depth < std::numeric_limits<double>::infinity() && edge_depth <= depth;
        }
    };
    std::vector<Seen> visible() const;
    // Whether (px, py) is inside the triangle, and its depth there in NDC.
    std::optional<double> depth_at(const Triangle& triangle, double px, double py) const;
    template <typename Get>
    double mix(const Triangle& triangle, const Weights& w, Get get) const;
    // The drawn position, relative to the anchor.
    lm::vec3 position_at(const Triangle& triangle, const Weights& w) const;
    // The position in cells from the anchor cell's centre.
    lm::vec2 cells_at(const Triangle& triangle, double px, double py) const;
    Pixel shade(const Triangle& triangle, int x, int y) const;
    double river_share(const Triangle& triangle, int x, int y, Shows& shows) const;

    const Scene& scene_;
    SceneView view_;
    double dx_;
    int stride_;
    lm::CellIndex anchor_;
    lm::vec3 eye_;  // relative to the anchor
    double inverse_land_height_ = 0.0;
    lm::Field2D<double> water_;       // water values
    lm::Field2D<std::uint8_t> links_;  // river link bytes
    std::vector<Vertex> vertices_;
    std::vector<Triangle> triangles_;
};

Reference::Reference(const Scene& scene, const SceneView& view, const lm::MapRenderer& map)
    : scene_(scene),
      view_(view),
      dx_(map.extent().dx),
      stride_(lm::mesh_stride(map.extent().nx, map.extent().ny)),
      anchor_(lm::anchor_cell(map.extent(), {view.camera.target.x, view.camera.target.y})),
      water_(scene.z),
      links_(map.extent().nx, map.extent().ny, map.extent().dx) {
    const lm::MapExtent& extent = map.extent();
    const lm::vec3 anchor = lm::anchor_position(extent, anchor_);
    eye_ = lm::eye_position(view.camera) - anchor;
    if (map.max_elevation_m() > lm::sea_level_m) {
        inverse_land_height_ = 1.0 / (map.max_elevation_m() - lm::sea_level_m);
    }
    for (std::size_t k = 0; k < water_.size(); ++k) {
        water_.values()[k] = lm::drawn_water(scene.fill.lake_depth.values()[k],
                                             scene.fill.sea.values()[k] != 0);
    }
    const int nx = extent.nx;
    for (std::size_t k = 0; k < links_.size(); ++k) {
        const int r = static_cast<int>(scene.receiver.values()[k]);
        const int at = static_cast<int>(k);
        links_.values()[k] =
            lm::river_link_byte(r % nx - at % nx, r / nx - at / nx, water_.values()[k],
                                water_.values()[static_cast<std::size_t>(r)]);
    }
    const double aspect = static_cast<double>(view.viewport.width) /
                          static_cast<double>(view.viewport.height);
    const lm::HeightRange heights = lm::shown_heights(
        {map.min_elevation_m(), map.max_elevation_m()}, view.exaggeration);
    add_vertices(extent, lm::view_projection(view.camera, aspect, extent, heights, anchor));
}

void Reference::add_vertices(const lm::MapExtent& extent, const lm::mat4& mvp) {
    const int columns = lm::mesh_vertices(extent.nx, stride_);
    const int rows = lm::mesh_vertices(extent.ny, stride_);
    for (int row = 0; row < rows; ++row) {
        for (int column = 0; column < columns; ++column) {
            const int i = lm::mesh_vertex_cell(column, extent.nx, stride_);
            const int j = lm::mesh_vertex_cell(row, extent.ny, stride_);
            Vertex v;
            v.elevation = scene_.z(i, j);
            v.sand = std::clamp(scene_.sediment(i, j) / lm::sand_full_m, 0.0, 1.0);
            v.water_depth = lm::vertex_water_depth(scene_.z, water_, column, row, stride_);
            // The normal is (-p, -q, 1) normalised.
            const lm::vec3 n = lm::mesh_normal(scene_.z, i, j, stride_, 1.0);
            v.slope_x = -n.x / n.z;
            v.slope_y = -n.y / n.z;
            v.position = {(i - anchor_.i) * dx_, (j - anchor_.j) * dx_,
                          lm::drawn_level(v.elevation, water_(i, j)) * view_.exaggeration};
            v.clip = mvp * lm::vec4{v.position.x, v.position.y, v.position.z, 1.0};
            vertices_.push_back(v);
        }
    }
    const auto width = static_cast<std::size_t>(columns);
    for (int row = 0; row + 1 < rows; ++row) {
        for (int column = 0; column + 1 < columns; ++column) {
            const std::size_t south_west =
                static_cast<std::size_t>(row) * width + static_cast<std::size_t>(column);
            const std::size_t north_west = south_west + width;
            const bool last = column + 2 == columns;
            // The strip's two triangles share the north-west to south-east edge.
            triangles_.push_back({{south_west, north_west, south_west + 1}, last});
            triangles_.push_back({{north_west, south_west + 1, north_west + 1}, last});
        }
    }
}

std::optional<Reference::Weights> Reference::weights(const Triangle& triangle, double px,
                                                     double py) const {
    const double x = 2.0 * px / view_.viewport.width - 1.0;
    const double y = 2.0 * py / view_.viewport.height - 1.0;
    // The weights b with sum 1 for which sum(b * clip.xy) / sum(b * clip.w) is
    // (x, y). Solved in clip space, so corners behind the eye need no clipping.
    std::array<lm::vec2, 3> r;
    for (std::size_t k = 0; k < 3; ++k) {
        const lm::vec4& c = vertices_[triangle.corner[k]].clip;
        r[k] = {c.x - x * c.w, c.y - y * c.w};
    }
    const auto cross = [](lm::vec2 a, lm::vec2 b) { return a.x * b.y - a.y * b.x; };
    Weights b{cross(r[1], r[2]), cross(r[2], r[0]), cross(r[0], r[1])};
    const double sum = b[0] + b[1] + b[2];
    if (sum == 0.0) {
        return std::nullopt;
    }
    for (double& weight : b) {
        weight /= sum;
    }
    return b;
}

template <typename Get>
double Reference::mix(const Triangle& triangle, const Weights& w, Get get) const {
    double result = 0.0;
    for (std::size_t k = 0; k < 3; ++k) {
        result += w[k] * get(vertices_[triangle.corner[k]]);
    }
    return result;
}

Reference::Box Reference::screen_box(const Triangle& triangle) const {
    const int width = view_.viewport.width;
    const int height = view_.viewport.height;
    double left = width, right = -1.0, bottom = height, top = -1.0;
    const auto add = [&](const lm::vec4& c) {
        const double px = (c.x / c.w + 1.0) * 0.5 * width;
        const double py = (c.y / c.w + 1.0) * 0.5 * height;
        left = std::min(left, px);
        right = std::max(right, px);
        bottom = std::min(bottom, py);
        top = std::max(top, py);
    };
    // The part in front of the near plane, where z + w >= 0: its corners are the
    // triangle's own and the points where edges cross the plane.
    for (std::size_t k = 0; k < 3; ++k) {
        const lm::vec4& a = vertices_[triangle.corner[k]].clip;
        const lm::vec4& b = vertices_[triangle.corner[(k + 1) % 3]].clip;
        const double in_a = a.z + a.w;
        const double in_b = b.z + b.w;
        if (in_a >= 0.0) {
            add(a);
        }
        if ((in_a >= 0.0) != (in_b >= 0.0)) {
            add(a + (b - a) * (in_a / (in_a - in_b)));
        }
    }
    // Empty (first > last) where it is wholly off screen or behind.
    const auto first = [](double p, int n) {
        return static_cast<int>(std::clamp(std::floor(p), 0.0, static_cast<double>(n)));
    };
    const auto last = [](double p, int n) {
        return static_cast<int>(std::clamp(std::floor(p), -1.0, static_cast<double>(n - 1)));
    };
    return {first(left, width), last(right, width), first(bottom, height), last(top, height)};
}

std::optional<double> Reference::depth_at(const Triangle& triangle, double px,
                                          double py) const {
    const auto b = weights(triangle, px, py);
    if (!b || (*b)[0] < 0.0 || (*b)[1] < 0.0 || (*b)[2] < 0.0) {
        return std::nullopt;
    }
    const double w = mix(triangle, *b, [](const Vertex& v) { return v.clip.w; });
    const double z = mix(triangle, *b, [](const Vertex& v) { return v.clip.z; });
    if (!(w > 0.0 && std::abs(z) <= w)) {
        return std::nullopt;
    }
    return z / w;
}

std::vector<Reference::Seen> Reference::visible() const {
    const auto width = static_cast<std::size_t>(view_.viewport.width);
    std::vector<Seen> seen(width * static_cast<std::size_t>(view_.viewport.height));
    for (std::size_t t = 0; t < triangles_.size(); ++t) {
        const Triangle& triangle = triangles_[t];
        const Box box = screen_box(triangle);
        for (int y = box.y0; y <= box.y1; ++y) {
            for (int x = box.x0; x <= box.x1; ++x) {
                Seen& pixel = seen[static_cast<std::size_t>(y) * width +
                                   static_cast<std::size_t>(x)];
                const std::optional<double> centre = depth_at(triangle, x + 0.5, y + 0.5);
                if (centre && *centre < pixel.depth) {
                    pixel.depth = *centre;
                    pixel.triangle = t;
                }
                // An edge is near where a point a margin away disagrees with the
                // centre about being inside.
                for (const double dx : {-edge_margin_px, edge_margin_px}) {
                    for (const double dy : {-edge_margin_px, edge_margin_px}) {
                        const auto beside = depth_at(triangle, x + 0.5 + dx, y + 0.5 + dy);
                        if (beside.has_value() != centre.has_value()) {
                            pixel.edge_depth = std::min(pixel.edge_depth,
                                                        centre ? *centre : *beside);
                        }
                    }
                }
            }
        }
    }
    return seen;
}

lm::vec3 Reference::position_at(const Triangle& triangle, const Weights& w) const {
    return {mix(triangle, w, [](const Vertex& v) { return v.position.x; }),
            mix(triangle, w, [](const Vertex& v) { return v.position.y; }),
            mix(triangle, w, [](const Vertex& v) { return v.position.z; })};
}

lm::vec2 Reference::cells_at(const Triangle& triangle, double px, double py) const {
    // These are at most a pixel from one inside the triangle. weights() fails
    // only where the plane's horizon passes exactly through the point; the
    // check would then end with an exception.
    const Weights b = weights(triangle, px, py).value();
    const lm::vec3 position = position_at(triangle, b);
    return {position.x / dx_, position.y / dx_};
}

double Reference::river_share(const Triangle& triangle, int x, int y, Shows& shows) const {
    if (!scene_.rivers) {
        return 0.0;
    }
    // As dFdx and dFdy: differences within the pixel's 2 x 2 block.
    const int left = x - x % 2;
    const int low = y - y % 2;
    const lm::vec2 at = cells_at(triangle, x + 0.5, y + 0.5);
    const lm::vec2 across = cells_at(triangle, left + 1.5, y + 0.5) -
                            cells_at(triangle, left + 0.5, y + 0.5);
    const lm::vec2 up =
        cells_at(triangle, x + 0.5, low + 1.5) - cells_at(triangle, x + 0.5, low + 0.5);
    const double covered = lm::river_coverage(links_, scene_.area_m2, scene_river_threshold_m2,
                                              at + lm::vec2{1.0 * anchor_.i, 1.0 * anchor_.j},
                                              across, up);
    if (covered > 0.0) {
        mark(shows, Branch::river);
        // Both, so that the cap applies whichever way a segment's edge faces.
        if (std::min(lm::length(across), lm::length(up)) > lm::river_max_cells_per_pixel) {
            mark(shows, Branch::river_capped);
        }
    }
    return covered;
}

Reference::Pixel Reference::shade(const Triangle& triangle, int x, int y) const {
    const Weights b = weights(triangle, x + 0.5, y + 0.5).value();
    const auto value = [&](auto get) { return mix(triangle, b, get); };
    const lm::vec3 position = position_at(triangle, b);
    const double water_depth = value([](const Vertex& v) { return v.water_depth; });

    Pixel pixel;
    pixel.covered = true;
    pixel.on_shore = std::abs(water_depth) < shore_margin_m &&
                     std::any_of(triangle.corner.begin(), triangle.corner.end(),
                                 [&](std::size_t k) { return vertices_[k].water_depth > 0.0; });

    const lm::SunDirection sun = lm::sun_direction(lm::hillshade_default_azimuth_deg,
                                                   lm::hillshade_default_altitude_deg);
    const lm::vec3 to_sun{sun.east, sun.north, sun.up};
    const auto lit = [&](lm::vec3 normal) {
        return lm::terrain_ambient +
               (1.0 - lm::terrain_ambient) * std::max(lm::dot(normal, to_sun), 0.0);
    };
    const lm::vec3 flat{0.0, 0.0, 1.0};
    Rgb albedo = lm::terrain_water_colour;
    lm::vec3 normal = flat;
    double river = 0.0;
    if (!(water_depth > 0.0)) {
        const double p = value([](const Vertex& v) { return v.slope_x; });
        const double q = value([](const Vertex& v) { return v.slope_y; });
        const double cos_slope = 1.0 / std::sqrt(p * p + q * q + 1.0);
        const double s = std::clamp(
            (cos_slope - lm::all_rock_cos) / (lm::rock_starts_cos - lm::all_rock_cos), 0.0, 1.0);
        const double bare = 1.0 - s * s * (3.0 - 2.0 * s);
        const double elevation = value([](const Vertex& v) { return v.elevation; });
        const Rgb ground =
            lm::ramp_colour((elevation - lm::sea_level_m) * inverse_land_height_);
        const Rgb rock = lm::ramp_colour(0.8);  // the ramp's grey, its fifth stop
        const double sand = value([](const Vertex& v) { return v.sand; });
        for (std::size_t c = 0; c < 3; ++c) {
            albedo[c] = std::lerp(std::lerp(ground[c], rock[c], bare), lm::sand_colour[c], sand);
        }
        normal = lm::normalize(
            lm::vec3{-view_.exaggeration * p, -view_.exaggeration * q, 1.0});
        river = river_share(triangle, x, y, pixel.shows);
        mark(pixel.shows, Branch::land);
        if (bare > 0.0) {
            mark(pixel.shows, Branch::rock);
        }
        if (sand > 0.999) {
            mark(pixel.shows, Branch::sand);
        } else if (sand > 0.001) {
            mark(pixel.shows, Branch::part_sand);
        }
        if (lm::dot(normal, to_sun) <= 0.0) {
            mark(pixel.shows, Branch::unlit);
        }
    } else {
        mark(pixel.shows, Branch::water);
    }
    if (triangle.last_band) {
        mark(pixel.shows, Branch::last_band);
    }

    const double haze = lm::haze_amount(lm::length(eye_ - position), eye_.z, position.z);
    const double ground_light = lit(normal);
    const double flat_light = lit(flat);
    for (std::size_t c = 0; c < 3; ++c) {
        const double colour = std::lerp(albedo[c] * ground_light,
                                        lm::terrain_water_colour[c] * flat_light, river);
        const double hazed =
            std::lerp(colour, lm::sky_horizon_colour[c], haze);
        pixel.rgb[c] =
            static_cast<std::uint8_t>(std::lround(std::clamp(hazed, 0.0, 1.0) * 255.0));
    }
    return pixel;
}

std::vector<Reference::Pixel> Reference::picture() const {
    const std::vector<Seen> seen = visible();
    std::vector<Pixel> pixels(seen.size());
    const auto width = static_cast<std::size_t>(view_.viewport.width);
    for (std::size_t k = 0; k < seen.size(); ++k) {
        if (seen[k].triangle) {
            pixels[k] = shade(triangles_[*seen[k].triangle], static_cast<int>(k % width),
                              static_cast<int>(k / width));
        }
        pixels[k].on_edge = seen[k].on_edge();
    }
    return pixels;
}

struct SceneResult {
    int largest = 0;           // channel difference
    std::size_t compared = 0;  // terrain pixels
    std::size_t over_limit = 0;  // of those, differing by more than channel_limit
    std::size_t left_out = 0;  // on a shore, an edge or the mesh's outline
    std::size_t stray = 0;     // mesh in one picture only, away from the outline
    Branches branches{};
};

void compare(const std::vector<Reference::Pixel>& cpu, const lm::OffscreenImage& gpu,
             lm::ViewportPx viewport, SceneResult& result) {
    const auto width = static_cast<std::size_t>(viewport.width);
    // Whether the CPU's coverage changes beside pixel k.
    const auto on_outline = [&](std::size_t k) {
        const bool here = cpu[k].covered;
        return (k % width > 0 && cpu[k - 1].covered != here) ||
               (k % width + 1 < width && cpu[k + 1].covered != here) ||
               (k >= width && cpu[k - width].covered != here) ||
               (k + width < cpu.size() && cpu[k + width].covered != here);
    };
    for (std::size_t k = 0; k < cpu.size(); ++k) {
        const bool drawn = gpu.depth[k] < 1.0f;  // the sky leaves the depth as cleared
        if (cpu[k].on_edge) {
            ++result.left_out;
        } else if (drawn != cpu[k].covered) {
            ++(on_outline(k) ? result.left_out : result.stray);
        } else if (drawn && cpu[k].on_shore) {
            ++result.left_out;
        } else if (drawn) {
            const int worst = channel_difference(cpu[k].rgb.data(), &gpu.rgb[3 * k]);
            ++result.compared;
            for (std::size_t b = 0; b < branch_count; ++b) {
                result.branches[b] += cpu[k].shows[b] ? 1u : 0u;
            }
            result.over_limit += worst > channel_limit ? 1u : 0u;
            result.largest = std::max(result.largest, worst);
        }
    }
}

SceneResult draw_scene(const Scene& scene, lm::MapRenderer& map,
                       const lm::TerrainRenderer& terrain) {
    map.upload(scene.z, scene.fill, scene.area_m2, scene.receiver, {}, scene.sediment, {});
    map.set_river_threshold_m2(scene_river_threshold_m2);
    map.set_overlay(scene.rivers ? lm::Overlay::rivers : lm::Overlay::off);
    SceneResult result;
    for (const SceneView& view : scene.views) {
        const lm::OffscreenImage gpu =
            lm::draw_offscreen(view.viewport.width, view.viewport.height, true, [&] {
                lm::clear_framebuffer(view.viewport.width, view.viewport.height, 0.0f, 0.0f,
                                      0.0f);
                terrain.draw(map, view.camera, view.viewport, view.exaggeration);
            });
        const Reference reference(scene, view, map);
        compare(reference.picture(), gpu, view.viewport, result);
    }
    return result;
}

bool report(const Scene& scene, const SceneResult& result) {
    bool passed = result.largest <= channel_limit && result.stray == 0 && result.compared > 0;
    std::printf("  %-22s largest %3d (limit %d), over it: %zu of %zu, left out %zu, stray %zu\n",
                scene.name, result.largest, channel_limit, result.over_limit, result.compared,
                result.left_out, result.stray);
    std::printf("  %-22s pixels:", "");
    for (const Branch branch : scene.needs) {
        const auto b = static_cast<std::size_t>(branch);
        std::printf(" %s %zu", branch_names[b], result.branches[b]);
        passed = passed && result.branches[b] > 0;
    }
    std::printf("  %s\n", passed ? "OK" : "FAILED");
    return passed;
}

}  // namespace

int check_shading(const lm::MapRenderer& map, const lm::Field2D<double>& z,
                  const lm::TerrainRenderer& terrain) {
    bool passed = check_map(map, z);
    std::printf("shading check, 3D scenes, shader against CPU (bytes, 0..255):\n");
    // Its own, so that the loaded map stays as it is.
    lm::MapRenderer scene_map(LM_SHADER_DIR);
    for (const Scene& scene : shading_scenes()) {
        passed = report(scene, draw_scene(scene, scene_map, terrain)) && passed;
    }
    std::printf("%s\n", passed ? "OK" : "FAILED");
    return passed ? 0 : 1;
}
