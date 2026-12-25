// The 2D map: elevation coloured by height and hillshaded, drawn by
// shaders/map.frag. At one cell per pixel or closer, each pixel shows its
// cell's colour, which with water and drainage off matches the CPU preview
// colour.png (io/preview.hpp). With water shown, the height colours start at
// sea level instead of at the lowest ground.
// Zoomed out further, each pixel shows an average of the nearby cells'
// colours, taken from downscaled copies of the coloured map (mipmaps). Without
// that, panning changes which single cell a pixel picks, and the map shimmers.
// The copies take about 5.3 bytes per cell of GPU memory. If the GPU cannot
// make them (16384 x 16384 on Intel Iris Xe), the map is still shown, with one
// cell per pixel at every zoom, and can shimmer.
//
// WATER. The water texture holds each cell's water value (core/view3d.hpp): -1
// on sea, the depth on a lake, 0 on dry ground. Where water is shown, sea is a
// flat sea blue and a lake a flat blue, darker the deeper, with no hillshade.
// The 3D view reads the same texture. It takes 4 more bytes per cell of GPU
// memory. If the GPU cannot hold it, the map is shown without water
// (has_water_overlay). A lake shallower than min_drawn_depth_m is drawn as dry
// ground (SHALLOW LAKES in core/view3d.hpp): pits in a filled lake bed come and go.
//
// DRAINAGE. One of two overlays can show the drainage area, never on sea:
// rivers (cells with at least the threshold area in a flat river blue, darker
// the larger) or the log of the area on every cell, on its own colour scale from
// one cell to the map's largest area, hillshaded. Where water is shown it hides
// the overlay on lake cells; where water is hidden, the overlay runs on across
// lake beds. The area takes another 4 bytes per cell. If the GPU cannot hold it,
// or the water texture (which says where the sea is), there is no drainage
// overlay (has_drainage_overlay). Zoomed out, a river one cell wide is averaged
// with its surroundings and fades.
//
// UPLIFT. The overlay `uplift` shows the world's uplift map (sim/uplift.hpp) on
// every cell, sea included, on the log area overlay's colour scale from 0
// (purple) to 1 (yellow), half hillshaded, and over water: the map matters most
// at the coast. It takes another 4 bytes per cell. There is none if the world
// has no map (a file saved before S31) or the GPU cannot hold it
// (has_uplift_overlay).
//
// SEDIMENT. The overlay `sediment` shows the thickness of the sediment on every
// cell, sea and lakes included, where much of it lies: the same colour scale, on
// the log of the thickness from sediment_scale_low_m (purple, and anything
// thinner) to sediment_scale_high_m (yellow, and anything thicker), half
// hillshaded. The 3D view reads the same texture for its tint (core/view3d.hpp).
// It takes another 4 bytes per cell. If the GPU cannot hold it, there is no such
// overlay (has_sediment_overlay) and no tint.
//
// HARDNESS. The overlay `hardness` shows the rock under every cell, sediment or
// water on it or not: the scale's yellow where the rock at the bedrock's surface
// is hard (a k factor below 1, sim/geology.hpp), purple where not, half
// hillshaded. It takes another 4 bytes per cell. There is none on uniform rock
// or if the GPU cannot hold it (has_hardness_overlay).
//
// The 3D view draws rivers as lines from cell to receiver (core/view3d.hpp,
// RIVERS). For that, one more texture holds each cell's link byte, 1 byte per
// cell. It is made only if the area texture is; without it the 3D view has no
// rivers. The 2D map does not read it.
//
// Another holds each cell's share of the gravel tint, for the 3D view too, 1 byte per cell.
//
// The CPU previews (io/preview.hpp) have neither water nor drainage.
//
// Needs a current context with the GL functions loaded (render/gl_context.hpp).
#pragma once

#include <cstdint>
#include <filesystem>
#include <vector>

#include "core/field2d.hpp"
#include "core/view2d.hpp"
#include "render/shader.hpp"
#include "sim/depressions.hpp"

namespace lm {

// What the 2D map can show over the ground: the drainage (rivers, or the log of
// the area), the uplift map (S31), the sediment (S33) or the rock's hardness (S34). Of these the 3D view
// draws only the rivers. shaders/map.frag reads these as numbers (u_overlay), in
// this order from 0.
enum class Overlay { off, rivers, log_area, uplift, sediment, hardness };

// The ends of the sediment overlay's scale (SEDIMENT above), metres.
inline constexpr double sediment_scale_low_m = 0.01;
inline constexpr double sediment_scale_high_m = 100.0;

// Must be destroyed while its GL context is still current.
class MapRenderer {
public:
    // shader_dir holds map.vert and map.frag. Throws std::runtime_error.
    explicit MapRenderer(const std::filesystem::path& shader_dir);
    ~MapRenderer();
    MapRenderer(const MapRenderer&) = delete;
    MapRenderer& operator=(const MapRenderer&) = delete;

    // Copies z (metres), the water values from fill and the drainage area (m^2),
    // all on the same grid, to the GPU as 32-bit floats, and the link bytes made
    // from fill and receiver (FlowRouting::receiver, of that fill), replacing any
    // earlier map, and tries to build the coloured copy and its mipmaps (see
    // above).
    // These are for display only; nothing reads them back into the simulation.
    // Leaves the default framebuffer bound. Throws std::invalid_argument for an
    // empty field, grids of different sizes, a value that is not finite as a
    // float or a receiver that is not the cell or a neighbour (checked only if
    // the area texture is made), and std::runtime_error if the map is too large for the GPU. After a
    // throw the earlier map is still there. A water or drainage texture that
    // cannot be made is not an error (see WATER and DRAINAGE).
    // uplift_factor is the world's map, on the same grid, or empty. sediment is
    // the thickness in metres, on the same grid. k_factor is rock_k_factor of the
    // world (sim/geology.hpp), on the same grid, or empty for uniform rock.
    // discharge_per_m2 is the discharge of a square metre of drainage area at the
    // world's rain (DISCHARGE in sim/drainage.hpp), m^3/s: finite and not negative, else
    // std::invalid_argument. gravel is every cell's share of the gravel tint, 0 to 1
    // (cell_gravels, detail/channels.hpp), on the same grid, or empty for none.
    void upload(const Field2D<double>& z, const DepressionFill& fill,
                const Field2D<double>& drainage_area_m2,
                const Field2D<std::uint32_t>& receiver, const Field2D<double>& uplift_factor,
                const Field2D<double>& sediment, const Field2D<double>& k_factor,
                double discharge_per_m2, const Field2D<double>& gravel);

    // Whether the uploaded map's water, and its drainage, can be drawn.
    bool has_water_overlay() const { return water_texture_ != 0; }
    bool has_drainage_overlay() const { return area_texture_ != 0; }
    bool has_uplift_overlay() const { return uplift_texture_ != 0; }
    bool has_sediment_overlay() const { return sediment_texture_ != 0; }
    bool has_hardness_overlay() const { return hardness_texture_ != 0; }

    // What draw() shows: at first water, and rivers from 1 km^2. All three are
    // kept across uploads. A change that alters the picture rebuilds the
    // coloured copy. If that fails, the map is drawn with one cell per pixel at
    // every zoom, so it never shows the old setting. These leave the default
    // framebuffer bound. The threshold must be above 0, else
    // std::invalid_argument.
    void set_show_water(bool show);
    bool show_water() const { return show_water_; }
    void set_overlay(Overlay overlay);
    Overlay overlay() const { return overlay_; }
    void set_river_threshold_m2(double area_m2);
    double river_threshold_m2() const { return river_threshold_m2_; }

    // The uploaded map's largest drainage area, m^2. 0 before upload().
    double max_drainage_area_m2() const { return area_max_; }
    // As given to upload(), for the widths of the 3D view's rivers. 0 before it.
    double discharge_per_m2() const { return discharge_per_m2_; }

    // The uploaded map's grid and elevation range. All zero before upload().
    const MapExtent& extent() const { return extent_; }
    double min_elevation_m() const { return z_min_; }
    double max_elevation_m() const { return z_max_; }

    // Grows with every upload(), so that others can tell that the map has changed. 0
    // before the first.
    std::uint64_t generation() const { return generation_; }

    // The GL name of the R32F elevation texture, texel (i, j) = cell (i, j),
    // for the 3D view (render/terrain_view.hpp). 0 before upload(). upload()
    // replaces it, so ask each time it is used and never keep the value.
    unsigned elevation_texture() const { return texture_; }
    // The same for the water values (see WATER); also 0 if the GPU could not
    // hold them.
    unsigned water_texture() const { return water_texture_; }
    // The drainage area in m^2, R32F, same layout; 0 if there is none. For the
    // 3D view's rivers.
    unsigned area_texture() const { return area_texture_; }
    // The link bytes, R8UI, same layout; 0 if there is none.
    unsigned flow_texture() const { return flow_texture_; }
    // The sediment thickness in metres, R32F, same layout; 0 if there is none.
    unsigned sediment_texture() const { return sediment_texture_; }
    // The share of the gravel tint, R8, same layout, all 0 on a map without gravel; 0 if
    // the GPU could not hold it.
    unsigned gravel_texture() const { return gravel_texture_; }

    // Draws the map over the whole viewport of the current framebuffer, with
    // background (RGB, each in [0, 1]) outside the map. Draws nothing before
    // upload().
    void draw(const View2D& view, ViewportPx viewport, float background_r, float background_g,
              float background_b) const;

    // For checking the shader: draws into an offscreen RGBA8 buffer with one
    // pixel per cell, always computing each cell's colour from the elevation
    // (never from the coloured copy), showing neither water nor drainage, and returns RGB
    // bytes, north-up, laid out like colour_pixels(). Binds the default
    // framebuffer afterwards. Throws
    // std::runtime_error before upload() or if the buffer cannot be made.
    std::vector<std::uint8_t> render_one_pixel_per_cell() const;

private:
    // What a drawing pass reads. Passed explicitly so that upload() can colour
    // a new map before it replaces the old one.
    struct Source {
        unsigned elevation = 0;  // R32F, texel (i, j) = cell (i, j)
        unsigned colour = 0;     // RGBA8 with mipmaps, same layout; 0 if none
        unsigned water = 0;      // R32F, same layout; 0 if none
        unsigned area = 0;       // R32F, same layout; 0 if none, and without water
        unsigned uplift = 0;     // R32F, same layout; 0 if none
        unsigned sediment = 0;   // R32F, same layout; 0 if none
        unsigned hardness = 0;   // R32F, 1 on hard rock else 0, same layout; 0 if none
        MapExtent extent;
        double z_min = 0.0;
        double z_max = 0.0;
        double area_max = 0.0;  // largest drainage area, m^2
    };

    // What is drawn over the ground.
    struct Layers {
        bool water = false;
        Overlay overlay = Overlay::off;
    };

    // Draws into the bound framebuffer. With use_colour_texture false the
    // shader computes each cell's colour and source.colour is not used; only
    // then do layers matter, as the coloured copy has them built in.
    void draw_pass(const Source& source, bool use_colour_texture, Layers layers,
                   const View2D& view, ViewportPx viewport, float background_r,
                   float background_g, float background_b) const;

    Source current() const;
    Layers layers() const { return {show_water_, overlay_}; }

    // The coloured copy of source's map with the chosen layers, or 0 if the GPU
    // cannot make it. source.colour is not used. Leaves the default framebuffer
    // bound.
    unsigned make_colour_texture(const Source& source) const;
    // After a change of what is shown.
    void remake_colour_texture();

    ShaderProgram program_;
    unsigned vao_ = 0;  // empty: the vertex shader needs no vertex data
    unsigned texture_ = 0;
    unsigned colour_texture_ = 0;  // 0 if the GPU could not make it
    unsigned water_texture_ = 0;   // 0 if the GPU could not make it
    unsigned area_texture_ = 0;    // 0 if the GPU could not make it
    unsigned flow_texture_ = 0;    // 0 if the GPU could not make it
    unsigned uplift_texture_ = 0;  // 0 if there is no map or the GPU could not make it
    unsigned sediment_texture_ = 0;  // 0 if the GPU could not make it
    unsigned hardness_texture_ = 0;  // 0 on uniform rock or if the GPU could not make it
    unsigned gravel_texture_ = 0;    // 0 if the GPU could not make it
    bool show_water_ = true;
    Overlay overlay_ = Overlay::rivers;
    double river_threshold_m2_ = 1e6;
    MapExtent extent_;
    double z_min_ = 0.0;
    double z_max_ = 0.0;
    double area_max_ = 0.0;
    double discharge_per_m2_ = 0.0;
    std::uint64_t generation_ = 0;
};

}  // namespace lm
