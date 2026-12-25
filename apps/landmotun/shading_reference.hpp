// The CPU's picture of a 3D scene, for `landmotun --check-shading`: what the terrain
// shaders should have drawn, worked out in double from the rules of core/ and
// detail/ (shading_check.hpp says how).
#pragma once

#include <array>
#include <bitset>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "core/field2d.hpp"
#include "core/math.hpp"
#include "core/terrain_lod.hpp"
#include "core/view2d.hpp"
#include "core/view3d.hpp"
#include "detail/ground.hpp"
#include "render/map_view.hpp"
#include "shading_scenes.hpp"

inline constexpr std::size_t branch_count = static_cast<std::size_t>(Branch::count);
using Shows = std::bitset<branch_count>;  // what one pixel shows

// The value of a cell on the scale of a ground colour other than natural, from its drainage
// area, uplift factor, sediment thickness or k factor.
double scale_value(lm::GroundColour ground, double of_cell, double cell_area_m2,
                   double largest_area_m2);
// The same of every cell of a scene whose ground has this colour.
lm::Field2D<double> scale_values(const Scene& scene, lm::GroundColour ground);

// What the 2D map should show with these layers at one pixel per cell: what is drawn over what
// (shaders/map.frag; change both together).
struct FlatPicture {
    std::vector<std::uint8_t> rgb;  // north-up, as MapRenderer::render_one_pixel_per_cell
    // The cells that show each of the four cases.
    std::size_t water = 0;
    std::size_t rivers = 0;
    std::size_t scale = 0;
    std::size_t natural = 0;
};
FlatPicture flat_picture(const Scene& scene, lm::Layers layers);

// What the vertex shader gives one mesh vertex, and where it lands.
struct Vertex {
    lm::vec4 clip{};
    lm::vec3 position{};  // as drawn, relative to the anchor
    lm::PatchVertex ground;
    // What forced it (FORCED), if its distance alone would not have slid it fully.
    enum class Held { no, by_side, by_corner } held = Held::no;
};

// One view of one scene on the CPU: the mesh and what the shading reads.
class Reference {
public:
    // detail: as TerrainRenderer::draw's. patches: what is drawn (core/terrain_lod.hpp).
    Reference(const Scene& scene, const SceneView& view, const lm::MapRenderer& map,
              const lm::DetailSource* detail, std::span<const lm::ChosenPatch> patches);

    struct Pixel {
        bool covered = false;  // by the mesh; else sky
        bool on_shore = false;  // too close to a shoreline to compare
        bool on_edge = false;   // too close to a triangle's edge to compare
        // Too close to where the ground's colour jumps to compare: between two cells of the
        // drainage area, or where a river turns from light to dark.
        bool on_jump = false;
        bool on_hard_edge = false;  // where hard rock ends: a wider limit
        std::array<std::uint8_t, 3> rgb{};
        Shows shows;
    };
    // Every pixel, bottom row first.
    std::vector<Pixel> picture() const;

private:
    struct Triangle {
        std::array<std::size_t, 3> corner;
        int level = 0;  // of its patch
    };
    using Weights = std::array<double, 3>;
    struct Box {
        int x0, x1, y0, y1;  // pixels, inclusive
    };

    // vertex(column, row) gives the Vertex, but for position and clip.
    template <typename GetVertex>
    void add_patch(lm::PatchId patch, const lm::mat4& mvp, GetVertex vertex);
    // The weights of the triangle's corners, for perspective-correct values, at
    // pixel position (px, py) of its plane. Nothing where that is not defined.
    std::optional<Weights> weights(const Triangle& triangle, double px, double py) const;
    // The pixels the triangle can cover.
    Box screen_box(const Triangle& triangle) const;
    // At each pixel's centre: the nearest triangle, if any, and whether an edge
    // of it, or of one that would be nearer, passes within edge_margin_px. Depths
    // are reversed NDC z (core/math.hpp): nearer is greater, and 0 is nothing.
    struct Seen {
        std::optional<std::size_t> triangle;
        double depth = 0.0;
        double edge_depth = 0.0;
        bool on_edge() const { return edge_depth > 0.0 && edge_depth >= depth; }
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
    // How that changes from pixel (x, y) to the next.
    struct Steps {
        lm::vec2 across;
        lm::vec2 up;
    };
    Steps steps_at(const Triangle& triangle, int x, int y) const;
    // The scale's values of the cells around a point in cells from the anchor's centre, and
    // its place between them (THE GROUND'S COLOUR, core/view3d.hpp).
    struct Around {
        std::array<double, 4> corners;
        lm::vec2 within;
    };
    Around around(lm::vec2 at) const;
    lm::CellIndex nearest_cell(lm::vec2 at) const;
    lm::RiverPaint river_share(const Triangle& triangle, int x, int y, Shows& shows) const;

    const Scene& scene_;
    SceneView view_;
    double dx_;
    lm::CellIndex anchor_;
    lm::vec3 eye_;  // relative to the anchor
    lm::vec3 shown_south_west_;  // THE CUT (core/view3d.hpp), relative to the anchor
    lm::vec3 shown_north_east_;
    double inverse_land_height_ = 0.0;
    int finest_level_ = 0;
    std::optional<lm::DetailGround> cells_;  // the whole map's, for its cells' mesh
    lm::Field2D<double> water_;       // water values
    lm::Field2D<double> scale_;       // the cells' values on the ground's scale, if coloured
    lm::Field2D<std::uint8_t> links_;  // river link bytes
    std::vector<Vertex> vertices_;
    std::vector<Triangle> triangles_;
};
