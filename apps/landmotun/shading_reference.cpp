#include "shading_reference.hpp"

#include <algorithm>
#include <cmath>

#include "detail/tile.hpp"
#include "io/preview.hpp"
#include "render/terrain_view.hpp"
#include "sim/geology.hpp"
#include "sim/hillshade.hpp"

namespace {

// A pixel whose water depth is this close to 0 beside a wet corner is not
// compared: float and double may disagree about which side of the shore it is.
// Neither is one whose centre is within edge_margin_px of the shoreline, which on a
// steep shore seen from afar is metres of depth.
constexpr double shore_margin_m = 1e-3;

// A pixel whose centre is this close to an edge of the front-most triangle is not
// compared. A rasteriser snaps vertices to a grid of subpixels, so on the
// outline of a ridge it can show the surface behind where the CPU shows the
// ridge, or the other way round.
constexpr double edge_margin_px = 1.0 / 128.0;

using lm::Rgb;

Rgb between(const Rgb& a, const Rgb& b, double t) {
    return {std::lerp(a[0], b[0], t), std::lerp(a[1], b[1], t), std::lerp(a[2], b[2], t)};
}

void mark(Shows& shows, Branch branch) {
    shows.set(static_cast<std::size_t>(branch));
}

// The value of a cell on the scale of a ground colour other than natural, from its drainage
// area, uplift factor, sediment thickness or k factor.
double scale_value(lm::GroundColour ground, double of_cell, double cell_area_m2,
                   double largest_area_m2) {
    double value = of_cell;
    if (ground == lm::GroundColour::area) {
        value = largest_area_m2 > cell_area_m2
                    ? std::log(of_cell / cell_area_m2) / std::log(largest_area_m2 / cell_area_m2)
                    : 0.0;
    } else if (ground == lm::GroundColour::uplift) {
        value = 0.5 + 0.5 * of_cell;
    } else if (ground == lm::GroundColour::sediment) {
        value = std::log(std::max(of_cell, lm::sediment_scale_low_m) / lm::sediment_scale_low_m) /
                std::log(lm::sediment_scale_high_m / lm::sediment_scale_low_m);
    } else if (ground == lm::GroundColour::hardness) {
        value = lm::is_hard_rock(of_cell) ? 1.0 : 0.0;
    }
    return std::clamp(value, 0.0, 1.0);
}

// The same of every cell of a scene.
lm::Field2D<double> scale_values(const Scene& scene, lm::GroundColour ground) {
    lm::Field2D<double> values = ground == lm::GroundColour::area       ? scene.area_m2
                                 : ground == lm::GroundColour::uplift   ? scene.uplift_factor
                                 : ground == lm::GroundColour::sediment ? scene.sediment
                                                                        : scene.k_factor;
    const double largest = std::ranges::max(scene.area_m2.values());
    for (double& value : values.values()) {
        value = scale_value(ground, value, scene.z.dx() * scene.z.dx(), largest);
    }
    return values;
}

}  // namespace

FlatPicture flat_picture(const Scene& scene, lm::Layers layers) {
    using lm::GroundColour;
    // The 2D map's own blues.
    constexpr Rgb sea_colour = {0.38, 0.60, 0.80};
    constexpr Rgb shallow_colour = {0.55, 0.78, 0.93};
    constexpr Rgb deep_colour = {0.07, 0.22, 0.50};
    constexpr double half_deep_m = 20.0;
    constexpr Rgb small_river_colour = {0.30, 0.62, 0.95};
    constexpr Rgb large_river_colour = {0.02, 0.10, 0.55};
    const bool natural = layers.ground == GroundColour::natural;
    const lm::Field2D<double> shade = lm::hillshade(scene.z);
    // Over natural ground a river's own size gives its colour.
    const lm::Field2D<double> values =
        scale_values(scene, natural ? GroundColour::area : layers.ground);
    const lm::HeightRange heights = lm::height_range(scene.z);
    const double low = layers.water ? scene.colours_from_m : heights.min_m;

    FlatPicture picture;
    for (int j = scene.z.ny() - 1; j >= 0; --j) {
        for (int i = 0; i < scene.z.nx(); ++i) {
            const bool sea = scene.fill.sea(i, j) != 0;
            const double water = lm::drawn_water(scene.fill.lake_depth(i, j), sea);
            Rgb colour{};
            double light = 1.0;
            if (layers.water && water != 0.0) {
                colour = sea ? sea_colour
                             : between(shallow_colour, deep_colour, water / (water + half_deep_m));
                ++picture.cells[FlatPicture::water];
            } else if (layers.rivers && !sea && layers.ground != GroundColour::area &&
                       scene.area_m2(i, j) >= scene_river_threshold_m2) {
                colour = natural ? between(small_river_colour, large_river_colour, values(i, j))
                                 : lm::river_over(layers.ground, values(i, j));
                ++picture.cells[FlatPicture::river];
            } else if (!natural && !(layers.ground == GroundColour::area && sea)) {
                colour = lm::scale_colour(layers.ground, values(i, j));
                light = 1.0 - lm::ground_light_share + lm::ground_light_share * shade(i, j);
                ++picture.cells[FlatPicture::scale];
            } else {
                colour = lm::ramp_colour((scene.z(i, j) - low) / (heights.max_m - low));
                light = shade(i, j);
                ++picture.cells[FlatPicture::natural];
            }
            for (const double channel : colour) {
                picture.rgb.push_back(static_cast<std::uint8_t>(
                    std::lround(std::clamp(channel * light, 0.0, 1.0) * 255.0)));
            }
        }
    }
    return picture;
}

Reference::Reference(const Scene& scene, const SceneView& view, const lm::MapRenderer& map,
                     const lm::DetailSource* detail, std::span<const lm::ChosenPatch> patches)
    : scene_(scene),
      view_(view),
      dx_(map.extent().dx),
      anchor_(lm::anchor_cell(map.extent(), {view.camera.target.x, view.camera.target.y})),
      water_(scene.z),
      links_(map.extent().nx, map.extent().ny, map.extent().dx) {
    const lm::MapExtent& extent = map.extent();
    const lm::vec3 anchor = lm::anchor_position(extent, anchor_);
    eye_ = lm::eye_position(view.camera) - anchor;
    const lm::MapExtent shown = lm::shown_extent(extent);
    shown_south_west_ = lm::anchor_position(shown, {0, 0}) - anchor;
    shown_north_east_ = lm::anchor_position(shown, {shown.nx - 1, shown.ny - 1}) - anchor;
    if (map.max_elevation_m() > scene.colours_from_m) {
        inverse_land_height_ = 1.0 / (map.max_elevation_m() - scene.colours_from_m);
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
    if (scene.ground != lm::GroundColour::natural) {
        scale_ = scale_values(scene, scene.ground);
    }
    const double aspect = static_cast<double>(view.viewport.width) /
                          static_cast<double>(view.viewport.height);
    const lm::mat4 mvp = lm::view_projection(view.camera, aspect, anchor);
    const lm::LodView lod = lm::lod_view(view.camera, extent,
                                         lm::drawn_heights(map, view.exaggeration),
                                         view.viewport);
    if (detail != nullptr) {
        finest_level_ = lm::detail_finest_level(dx_);
        cells_.emplace(*detail, -1, lm::vec2{0.0, 0.0},
                       lm::vec2{extent.nx - 1.0, extent.ny - 1.0});
    }
    std::vector<lm::PatchId> fine;
    std::vector<unsigned> coarser;  // the fine patches' bits
    for (const lm::ChosenPatch& chosen : patches) {
        const lm::PatchId patch = chosen.patch;
        if (patch.level < 0) {
            fine.push_back(patch);
            coarser.push_back(chosen.coarser);
            continue;
        }
        add_patch(patch, mvp, [&](int column, int row) {
            return Vertex{.ground = lm::patch_vertex(scene_.z, water_, scene_.sediment,
                                                     scene_.gravel, lod, patch, column, row,
                                                     scene_.fill.sea_level_m)};
        });
    }
    if (detail == nullptr) {
        return;
    }
    // Its own tiles, not the renderer's.
    const std::vector<lm::Tile> tiles = lm::make_tiles(*detail, fine);
    for (std::size_t k = 0; k < tiles.size(); ++k) {
        add_patch(fine[k], mvp, [&](int column, int row) {
            const auto vertex = [&](unsigned bits) {
                return lm::tile_vertex(tiles[k], lod, extent, bits, column, row);
            };
            Vertex v{.ground = vertex(coarser[k])};
            if (lm::touches_coarser(coarser[k], column, row) && vertex(0).slide < 1.0) {
                constexpr unsigned sides = lm::coarser_bit(-1, 0) | lm::coarser_bit(1, 0) |
                                           lm::coarser_bit(0, -1) | lm::coarser_bit(0, 1);
                v.held = lm::touches_coarser(coarser[k] & sides, column, row)
                             ? Vertex::Held::by_side
                             : Vertex::Held::by_corner;
            }
            return v;
        });
    }
}

template <typename GetVertex>
void Reference::add_patch(lm::PatchId patch, const lm::mat4& mvp, GetVertex vertex) {
    const std::size_t first = vertices_.size();
    for (int row = 0; row <= lm::patch_quads; ++row) {
        for (int column = 0; column <= lm::patch_quads; ++column) {
            Vertex v = vertex(column, row);
            v.position = {(v.ground.cell.x - anchor_.i) * dx_,
                          (v.ground.cell.y - anchor_.j) * dx_,
                          v.ground.level_m * view_.exaggeration};
            v.clip = mvp * lm::vec4{v.position.x, v.position.y, v.position.z, 1.0};
            vertices_.push_back(v);
        }
    }
    constexpr std::size_t width = lm::patch_quads + 1;
    for (std::size_t row = 0; row + 1 < width; ++row) {
        for (std::size_t column = 0; column + 1 < width; ++column) {
            const std::size_t south_west = first + row * width + column;
            const std::size_t north_west = south_west + width;
            // The two triangles share the north-west to south-east edge.
            triangles_.push_back({{south_west, north_west, south_west + 1}, patch.level});
            triangles_.push_back({{north_west, south_west + 1, north_west + 1}, patch.level});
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
    // The part in front of the near plane, where w - z >= 0: its corners are the
    // triangle's own and the points where edges cross the plane.
    for (std::size_t k = 0; k < 3; ++k) {
        const lm::vec4& a = vertices_[triangle.corner[k]].clip;
        const lm::vec4& b = vertices_[triangle.corner[(k + 1) % 3]].clip;
        const double in_a = a.w - a.z;
        const double in_b = b.w - b.z;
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
    if (!(w > 0.0 && z <= w)) {
        return std::nullopt;
    }
    const lm::vec3 at = position_at(triangle, *b);
    if (at.x < shown_south_west_.x || at.y < shown_south_west_.y ||
        at.x > shown_north_east_.x || at.y > shown_north_east_.y) {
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
                if (centre && *centre > pixel.depth) {
                    pixel.depth = *centre;
                    pixel.triangle = t;
                }
                // An edge is near where a point a margin away disagrees with the
                // centre about being inside.
                for (const double dx : {-edge_margin_px, edge_margin_px}) {
                    for (const double dy : {-edge_margin_px, edge_margin_px}) {
                        const auto beside = depth_at(triangle, x + 0.5 + dx, y + 0.5 + dy);
                        if (beside.has_value() != centre.has_value()) {
                            pixel.edge_depth = std::max(pixel.edge_depth,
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

lm::CellIndex Reference::nearest_cell(lm::vec2 at) const {
    return {std::clamp(anchor_.i + static_cast<int>(std::floor(at.x + 0.5)), 0, water_.nx() - 1),
            std::clamp(anchor_.j + static_cast<int>(std::floor(at.y + 0.5)), 0, water_.ny() - 1)};
}

Reference::Steps Reference::steps_at(const Triangle& triangle, int x, int y) const {
    // As dFdxFine and dFdyFine: differences within the pixel's 2 x 2 block.
    const int left = x - x % 2;
    const int low = y - y % 2;
    return {.across = cells_at(triangle, left + 1.5, y + 0.5) -
                      cells_at(triangle, left + 0.5, y + 0.5),
            .up = cells_at(triangle, x + 0.5, low + 1.5) -
                  cells_at(triangle, x + 0.5, low + 0.5)};
}

Reference::Around Reference::around(lm::vec2 at) const {
    const lm::vec2 corner{std::floor(at.x), std::floor(at.y)};
    const auto cell = [&](int east, int north) {
        const int i = anchor_.i + static_cast<int>(corner.x) + east;
        const int j = anchor_.j + static_cast<int>(corner.y) + north;
        return scale_(std::clamp(i, 0, scale_.nx() - 1), std::clamp(j, 0, scale_.ny() - 1));
    };
    return {.corners = {cell(0, 0), cell(1, 0), cell(0, 1), cell(1, 1)}, .within = at - corner};
}

lm::RiverPaint Reference::river_share(const Triangle& triangle, int x, int y,
                                      Shows& shows) const {
    if (!scene_.rivers || scene_.ground == lm::GroundColour::area) {
        return {};
    }
    const lm::vec2 at = cells_at(triangle, x + 0.5, y + 0.5);
    const auto [across, up] = steps_at(triangle, x, y);
    const lm::RiverPaint paint = lm::river_paint(
        {links_, scene_.area_m2, scene_river_threshold_m2, scene_discharge_per_m2, view_.look},
        at + lm::vec2{1.0 * anchor_.i, 1.0 * anchor_.j}, across, up);
    if (paint.coverage > 0.0) {
        mark(shows, Branch::river);
        switch (paint.rule) {
            case lm::RiverWidthRule::line: mark(shows, Branch::river_line); break;
            case lm::RiverWidthRule::law: mark(shows, Branch::river_law); break;
            case lm::RiverWidthRule::widened: mark(shows, Branch::river_widened); break;
            case lm::RiverWidthRule::cap: mark(shows, Branch::river_width_cap); break;
        }
        // Both, so that the cap applies whichever way a segment's edge faces.
        if (std::min(lm::length(across), lm::length(up)) > lm::river_max_cells_per_pixel) {
            mark(shows, Branch::river_capped);
        }
    }
    return paint;
}

Reference::Pixel Reference::shade(const Triangle& triangle, int x, int y) const {
    const Weights b = weights(triangle, x + 0.5, y + 0.5).value();
    const auto value = [&](auto get) { return mix(triangle, b, get); };
    const lm::vec3 position = position_at(triangle, b);
    const auto depth_of = [](const Vertex& v) { return v.ground.water_depth_m; };
    const double water_depth = value(depth_of);
    // Whether is(px, py) holds at one of the four points a margin away.
    const auto any_beside = [&](auto is) {
        for (const double dx : {-edge_margin_px, edge_margin_px}) {
            for (const double dy : {-edge_margin_px, edge_margin_px}) {
                if (is(x + 0.5 + dx, y + 0.5 + dy)) {
                    return true;
                }
            }
        }
        return false;
    };
    const auto beyond_shore = [&](double px, double py) {
        const auto beside = weights(triangle, px, py);
        return beside && (mix(triangle, *beside, depth_of) > 0.0) != (water_depth > 0.0);
    };
    const auto any_corner = [&](auto is) {
        return std::any_of(triangle.corner.begin(), triangle.corner.end(),
                           [&](std::size_t k) { return is(vertices_[k].ground); });
    };

    Pixel pixel;
    pixel.covered = true;
    pixel.on_shore = any_corner([](const lm::PatchVertex& v) { return v.water_depth_m > 0.0; }) &&
                     (std::abs(water_depth) < shore_margin_m || any_beside(beyond_shore));

    const lm::SunDirection sun = lm::sun_direction(lm::hillshade_default_azimuth_deg,
                                                   lm::hillshade_default_altitude_deg);
    const lm::vec3 to_sun{sun.east, sun.north, sun.up};
    const auto lit = [&](lm::vec3 normal) {
        return lm::terrain_ambient +
               (1.0 - lm::terrain_ambient) * std::max(lm::dot(normal, to_sun), 0.0);
    };
    const lm::vec3 flat{0.0, 0.0, 1.0};
    using lm::GroundColour;
    const GroundColour colour_of = scene_.ground;
    const lm::vec2 at = cells_at(triangle, x + 0.5, y + 0.5);
    const lm::CellIndex cell = nearest_cell(at);
    const bool coloured =
        colour_of != GroundColour::natural &&
        !(colour_of == GroundColour::area && water_(cell.i, cell.j) == lm::water_sea);
    // The value, or for the hardness hard rock's share.
    double ground_at = 0.0;
    if (coloured) {
        const auto [corners, within] = around(at);
        ground_at = lm::ground_value(colour_of, corners, within);
        if (colour_of == GroundColour::hardness) {
            const auto [across, up] = steps_at(triangle, x, y);
            ground_at = lm::hard_share(ground_at, lm::value_change(corners, within, across, up));
        }
    }
    // Whether is(point) is not the same a margin away.
    const auto jumps = [&](auto is) {
        const auto here = is(at);
        return any_beside(
            [&](double px, double py) { return is(cells_at(triangle, px, py)) != here; });
    };
    Rgb albedo = lm::terrain_water_colour;
    double light_share = 1.0;
    lm::vec3 normal = flat;
    lm::RiverPaint river;
    if (!(water_depth > 0.0)) {
        const double p = value([](const Vertex& v) { return v.ground.slope_x; });
        const double q = value([](const Vertex& v) { return v.ground.slope_y; });
        const double cos_slope = 1.0 / std::sqrt(p * p + q * q + 1.0);
        const double s = std::clamp(
            (cos_slope - lm::all_rock_cos) / (lm::rock_starts_cos - lm::all_rock_cos), 0.0, 1.0);
        const double bare = 1.0 - s * s * (3.0 - 2.0 * s);
        const double elevation = value([](const Vertex& v) { return v.ground.elevation_m; });
        const Rgb by_height =
            lm::ramp_colour((elevation - scene_.colours_from_m) * inverse_land_height_);
        const Rgb rock = lm::ramp_colour(0.8);  // the ramp's grey, its fifth stop
        const double sand = value([](const Vertex& v) { return v.ground.sand; });
        const double gravel = value([](const Vertex& v) { return v.ground.gravel; });
        if (coloured) {
            albedo = colour_of == GroundColour::hardness
                         ? between(lm::area_ramp.front(), lm::area_ramp.back(), ground_at)
                         : lm::scale_colour(colour_of, ground_at);
            light_share = lm::ground_light_share;
        } else {
            const Rgb sandy = between(between(by_height, rock, bare), lm::sand_colour, sand);
            albedo = between(sandy, lm::gravel_colour, gravel);
        }
        if (colour_of == GroundColour::area) {
            pixel.on_jump = jumps([&](lm::vec2 point) { return nearest_cell(point); });
        }
        normal = lm::normalize(
            lm::vec3{-view_.exaggeration * p, -view_.exaggeration * q, 1.0});
        river = river_share(triangle, x, y, pixel.shows);
        mark(pixel.shows, Branch::land);
        if (coloured) {
            constexpr std::array on = {Branch::on_area, Branch::on_uplift, Branch::on_sediment,
                                       Branch::on_hardness};
            mark(pixel.shows, on[static_cast<std::size_t>(colour_of) - 1]);
            if (colour_of == GroundColour::hardness && ground_at > 0.0 && ground_at < 1.0) {
                mark(pixel.shows, Branch::hard_edge);
            }
        } else if (colour_of == GroundColour::area) {
            mark(pixel.shows, Branch::sea_cell_land);
        }
        if (bare > 0.0) {
            mark(pixel.shows, Branch::rock);
        }
        if (sand > 0.999) {
            mark(pixel.shows, Branch::sand);
        } else if (sand > 0.001) {
            mark(pixel.shows, Branch::part_sand);
        }
        if (gravel > 0.001) {
            mark(pixel.shows, Branch::gravel);
            if (triangle.level < 0 &&
                !any_corner([](const lm::PatchVertex& v) { return v.slide > 0.0; })) {
                mark(pixel.shows, Branch::fine_gravel);
            }
        }
        if (lm::dot(normal, to_sun) <= 0.0) {
            mark(pixel.shows, Branch::unlit);
        }
    } else {
        mark(pixel.shows, Branch::water);
    }
    // Only vertices on the last cell are drawn there: none slides onto it.
    if (any_corner([&](const lm::PatchVertex& v) { return v.cell.x == scene_.z.nx() - 1; })) {
        mark(pixel.shows, Branch::last_band);
    }
    const bool sliding = any_corner(
        [](const lm::PatchVertex& v) { return v.slide > 0.0 && v.slide < 1.0; });
    if (sliding) {
        mark(pixel.shows, Branch::sliding);
    }
    if (triangle.level > 0) {
        mark(pixel.shows, Branch::coarse);
    } else if (triangle.level < 0) {
        mark(pixel.shows, Branch::fine);
        const bool wet = water_depth > 0.0;
        const lm::GroundPoint of_cells = cells_->cells_mesh(anchor_.i + position.x / dx_,
                                                            anchor_.j + position.y / dx_);
        if (wet != (of_cells.water_depth_m > 0.0)) {
            mark(pixel.shows, wet ? Branch::fine_water_beyond : Branch::fine_land_beyond);
        }
        if (sliding) {
            mark(pixel.shows, Branch::fine_sliding);
        }
        if (triangle.level == finest_level_) {
            mark(pixel.shows, Branch::finest);
        }
        if (triangle.level == -1 &&
            any_corner([](const lm::PatchVertex& v) { return v.slide > 0.0; })) {
            mark(pixel.shows, Branch::to_cells);
        }
        for (const std::size_t k : triangle.corner) {
            const Vertex::Held held = vertices_[k].held;
            if (held != Vertex::Held::no) {
                mark(pixel.shows, triangle.level == -1 ? Branch::held_to_cells : Branch::held);
            }
            if (held == Vertex::Held::by_corner) {
                mark(pixel.shows, Branch::held_corner);
            }
        }
    } else if (finest_level_ < 0) {
        mark(pixel.shows, Branch::from_cells);
    }

    const double sea_z = scene_.fill.sea_level_m * view_.exaggeration;
    const double haze =
        lm::haze_amount(lm::length(eye_ - position), eye_.z - sea_z, position.z - sea_z);
    const double ground_light = 1.0 - light_share + light_share * lit(normal);
    Rgb river_colour = between(lm::river_small_colour, lm::river_large_colour, river.shade);
    if (coloured && river.coverage > 0.0) {
        river_colour = lm::river_over(colour_of, ground_at);
        if (colour_of == GroundColour::hardness) {
            mark(pixel.shows, Branch::river_on_rock);
        } else if (colour_of == GroundColour::uplift) {
            mark(pixel.shows, Branch::river_on_light);  // everywhere, so without a jump
        } else {
            const auto light = [](double t) { return t >= lm::river_colour_cut; };
            mark(pixel.shows, light(ground_at) ? Branch::river_on_light : Branch::river_on_dark);
            pixel.on_jump = jumps([&](lm::vec2 point) {
                const auto [corners, within] = around(point);
                return light(lm::ground_value(colour_of, corners, within));
            });
        }
    }
    const double flat_light = lit(flat);
    for (std::size_t c = 0; c < 3; ++c) {
        const double colour =
            std::lerp(albedo[c] * ground_light, river_colour[c] * flat_light,
                      river.coverage);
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
