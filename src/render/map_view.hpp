// The 2D map: elevation coloured by height and hillshaded, drawn by
// shaders/map.frag. At one cell per pixel or closer, each pixel shows its
// cell's colour, which with water and drainage off matches the CPU preview
// colour.png (io/preview.hpp). With water shown, the height colours start at
// the texels' colours_from_m instead of at the lowest ground.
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
// What is drawn over what is said at the top of shaders/map.frag: water, then rivers, then the
// ground's colour. So shown water hides what colours the ground under it, and whoever wants to
// see that switches water off.
//
// DRAINAGE. The drainage area is shown as rivers (cells with at least the threshold's area, in
// one flat colour) or as the ground's colour, by its logarithm from one cell to the map's
// largest area; never on sea. Rivers are not drawn over the area's colour: they are the top end
// of its scale. Over natural ground they are blue, darker the larger; over the other colours
// they are THE RIVER'S COLOUR (core/colour_scales.hpp). Where water is hidden, both run on
// across lake beds. The area takes another 4 bytes per cell. If the GPU cannot hold it, or the
// water texture (which says where the sea is), there is neither (has_drainage_overlay). Zoomed
// out, a river one cell wide is averaged with its surroundings and fades.
//
// THE OTHER GROUND COLOURS lie on every cell, sea included, on the drainage area's colour scale
// from purple to yellow (area_ramp), the uplift on its own (uplift_ramp), and take 4 bytes per
// cell each. All of them, the area too, take only a share of the hillshade
// (ground_light_share). The 3D view reads the same textures (THE GROUND'S COLOUR,
// core/view3d.hpp).
// UPLIFT: the world's uplift map (sim/uplift.hpp) from -1 to 1, on a scale whose middle is 0.
// There is none if the world has no map (a file saved before S31) or the GPU cannot hold it.
// SEDIMENT: the logarithm of the sediment's thickness from sediment_scale_low_m, and anything
// thinner, to sediment_scale_high_m, and anything thicker. If the GPU cannot hold it, there is
// no such colour and no tint in 3D.
// HARDNESS: the rock under every cell, sediment on it or not: yellow where the rock at the
// bedrock's surface is hard (a k factor below 1, sim/geology.hpp), purple where not. There is
// none on uniform rock or if the GPU cannot hold it.
//
// The 3D view draws rivers as lines from cell to receiver (core/river_lines.hpp,
// RIVERS). For that, one more texture holds each cell's link byte, 1 byte per
// cell, and a small one the largest river near each block of cells (NEARBY there). They are
// made only if the area texture is, and both or neither; without them the 3D view has no
// rivers. The 2D map does not read them.
//
// Another holds each cell's share of the gravel tint, for the 3D view too, 1 byte per cell.
//
// SENDING. A large map takes too long to send between two frames. So it is sent in parts
// (begin, send, show): the map on screen stays as it is until show(), and the new one takes
// its place whole. The parts only decide when a row is sent or coloured, never what it holds.
//
// SPARE TEXTURES. The driver clears a new texture's memory when the first row goes into it,
// which for one value per cell of a 4096 x 4096 map takes some 30 ms. So while a world runs
// (keep_textures) the textures of the map before stay, and the next map of the same grid is
// sent into them: the map drawn and the next one then take turns. That needs no more memory
// at the peak, as both are there while a map comes over, but it is not given back in between.
//
// The CPU previews (io/preview.hpp) have neither water nor drainage.
//
// Needs a current context with the GL functions loaded (render/gl_context.hpp).
#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <vector>

#include "core/colour_scales.hpp"
#include "core/view2d.hpp"
#include "detail/map_texels.hpp"
#include "render/shader.hpp"

namespace lm {

// What is drawn over bare natural ground. The 3D view always draws the water.
struct Layers {
    bool water = false;
    bool rivers = false;
    GroundColour ground = GroundColour::natural;
    bool operator==(const Layers&) const = default;
};

// Sets what both views' shaders know of the colour scales (core/colour_scales.hpp) and is the
// same for every map: the sediment's ends, the light's share and the rivers' colours.
void set_colour_scales(unsigned program);
// Sets the ends of the drainage area's scale: one cell and the map's largest.
void set_area_scale(unsigned program, double cell_area_m2, double largest_area_m2);

// Must be destroyed while its GL context is still current.
class MapRenderer {
public:
    // shader_dir holds map.vert and map.frag. Throws std::runtime_error.
    explicit MapRenderer(const std::filesystem::path& shader_dir);
    ~MapRenderer();
    MapRenderer(const MapRenderer&) = delete;
    MapRenderer& operator=(const MapRenderer&) = delete;

    // Puts a map on the GPU, replacing any earlier one, and tries to build the coloured
    // copy and its mipmaps (see above). Leaves the default framebuffer bound. Throws
    // std::runtime_error if the map is too large for the GPU; the earlier map is still there
    // then. A water, drainage or other texture that cannot be made is not an error (see WATER
    // and DRAINAGE).
    void upload(MapTexels&& texels);

    // The same in parts (SENDING). begin() takes the texels, and drops a map that was not yet
    // shown. Throws as upload().
    void begin(MapTexels&& texels);
    // Sends and colours about this many bytes more, at least a row. Returns whether the
    // map is ready to be shown. The memory of what is sent is freed. What is to be drawn may change
    // on the way (set_show_water and the others): the map is then coloured again. Throws as
    // upload(), after which the map is dropped. Call it only between begin() and show().
    bool send(std::size_t most_bytes);
    // Replaces the map drawn by the one that is ready.
    void show();
    // Whether show() keeps the old map's textures for the next (SPARE TEXTURES). At first not.
    // false frees those there are.
    void keep_textures(bool keep);
    // Whether there are any, for tests.
    bool has_spare_textures() const { return spare_.elevation != 0; }

    // Whether the uploaded map's water, and its drainage, can be drawn.
    bool has_water_overlay() const { return shown_.water != 0; }
    bool has_drainage_overlay() const { return shown_.area != 0; }

    // What to show: at first natural ground with water, and rivers from 1 km^2. All four
    // are kept across uploads. A change that alters the picture rebuilds the
    // coloured copy. If that fails, the map is drawn with one cell per pixel at
    // every zoom, so it never shows the old setting. These leave the default
    // framebuffer bound. The threshold must be above 0, else
    // std::invalid_argument.
    void set_show_water(bool show);
    bool show_water() const { return wanted_.water; }
    void set_ground_colour(GroundColour ground);
    GroundColour ground_colour() const { return wanted_.ground; }
    void set_show_rivers(bool show);
    bool show_rivers() const { return wanted_.rivers; }
    void set_river_threshold_m2(double area_m2);
    double river_threshold_m2() const { return river_threshold_m2_; }

    // What of this both views draw: no layer whose texture is missing, a ground colour then
    // being natural, and no rivers over the drainage area (see DRAINAGE).
    Layers drawn_layers() const { return drawn(shown_, wanted_); }
    // The GL name of the texture that this ground colour shows: the drainage area in m^2, the
    // uplift map, the sediment's thickness in metres or 1 on hard rock and else 0. R32F, texel
    // (i, j) = cell (i, j). 0 if it is missing, and for natural ground.
    unsigned ground_texture(GroundColour ground) const {
        return ground_texture(shown_, ground);
    }

    // The uploaded map's largest drainage area, m^2. 0 before upload().
    double max_drainage_area_m2() const { return shown_.area_max; }
    // The texels' own, for the widths of the 3D view's rivers. 0 before it.
    double discharge_per_m2() const { return shown_.discharge_per_m2; }

    // The uploaded map's grid and elevation range. All zero before upload().
    const MapExtent& extent() const { return shown_.extent; }
    double min_elevation_m() const { return shown_.z_min; }
    double max_elevation_m() const { return shown_.z_max; }
    // The level of its sea, and the height its heights' colours start at.
    double sea_level_m() const { return shown_.sea_level_m; }
    double colours_from_m() const { return shown_.colours_from; }

    // Grows with every map shown, so that others can tell that the map has changed. 0
    // before the first.
    std::uint64_t generation() const { return generation_; }

    // The GL name of the R32F elevation texture, texel (i, j) = cell (i, j),
    // for the 3D view (render/terrain_view.hpp). 0 before upload(). A new
    // map replaces it, so ask each time it is used and never keep the value.
    unsigned elevation_texture() const { return shown_.elevation; }
    // The same for the water values (see WATER); also 0 if the GPU could not
    // hold them.
    unsigned water_texture() const { return shown_.water; }
    // The drainage area in m^2, R32F, same layout; 0 if there is none. For the
    // 3D view's rivers.
    unsigned area_texture() const { return shown_.area; }
    // The link bytes, R8UI, same layout; 0 if there is none.
    unsigned flow_texture() const { return shown_.flow; }
    // The largest area of a river near each block of cells (NEARBY in core/river_lines.hpp),
    // R32F, texel (i, j) = block (i, j); there whenever the link bytes are.
    unsigned nearby_area_texture() const { return shown_.nearby; }
    // The sediment thickness in metres, R32F, same layout; 0 if there is none.
    unsigned sediment_texture() const { return shown_.sediment; }
    // The share of the gravel tint, R8, same layout, all 0 on a map without gravel; 0 if
    // the GPU could not hold it.
    unsigned gravel_texture() const { return shown_.gravel; }

    // Draws the map over the whole viewport of the current framebuffer, with
    // background (RGB, each in [0, 1]) outside the map. Draws nothing before
    // upload().
    void draw(const View2D& view, ViewportPx viewport, float background_r, float background_g,
              float background_b) const;

    // For checking the shader: draws into an offscreen RGBA8 buffer with one
    // pixel per cell, always computing each cell's colour from the elevation
    // (never from the coloured copy), with these layers whatever draw() shows, and returns RGB
    // bytes, north-up, laid out like colour_pixels(). Binds the default
    // framebuffer afterwards. Throws
    // std::runtime_error before upload() or if the buffer cannot be made.
    std::vector<std::uint8_t> render_one_pixel_per_cell(Layers layers = {}) const;

private:
    // A map on the GPU. Passed explicitly to what draws, so that a new map can be coloured
    // before it replaces the old one.
    struct Source {
        unsigned elevation = 0;  // R32F, texel (i, j) = cell (i, j)
        unsigned colour = 0;     // RGBA8 with mipmaps, same layout; 0 if none
        unsigned water = 0;      // R32F, same layout; 0 if none
        unsigned area = 0;       // R32F, same layout; 0 if none, and without water
        unsigned flow = 0;       // the link bytes, R8UI, same layout; 0 if none
        unsigned nearby = 0;     // R32F, texel (i, j) = block (i, j); 0 if none
        unsigned uplift = 0;     // R32F, same layout; 0 if none
        unsigned sediment = 0;   // R32F, same layout; 0 if none
        unsigned hardness = 0;   // R32F, 1 on hard rock else 0, same layout; 0 if none
        unsigned gravel = 0;     // R8, same layout; 0 if none
        MapExtent extent;
        double z_min = 0.0;
        double z_max = 0.0;
        double area_max = 0.0;  // largest drainage area, m^2
        double colours_from = 0.0;  // MapTexels::colours_from_m
        double sea_level_m = 0.0;
        double discharge_per_m2 = 0.0;
    };
    struct Sending;  // the map that begin() took
    struct PixelRows {
        int first = 0;  // counted from the bottom
        int count = 0;
    };

    static void delete_textures(Source& source);
    static unsigned ground_texture(const Source& source, GroundColour ground);
    static Layers drawn(const Source& source, Layers wanted);
    // Whether the coloured copy of the map that is being sent is of what is drawn now.
    bool colours_are_wanted() const;

    // Draws into the bound framebuffer, all of it or only these rows. With
    // use_colour_texture false the shader computes each cell's colour and source.colour is
    // not used; only then do layers matter, as the coloured copy has them built in.
    void draw_pass(const Source& source, bool use_colour_texture, Layers layers,
                   const View2D& view, ViewportPx viewport, float background_r,
                   float background_g, float background_b,
                   std::optional<PixelRows> rows = std::nullopt) const;

    // The two halves of send().
    bool send_arrays(std::size_t& left);
    bool colour_sent(std::size_t left);
    // The spare texture of this kind, if the next map has its grid, else 0. It is then the
    // caller's.
    unsigned take_spare(unsigned Source::*kind);

    // The coloured copy of a map: an empty texture, rows of the map in it with the chosen
    // layers, and its smaller copies. Each gives 0 or false if the GPU cannot make it, and the
    // texture is deleted then. They leave the default framebuffer bound.
    static unsigned begin_colour_texture(const MapExtent& extent);
    bool draw_colour_rows(const Source& source, int first, int count) const;
    static bool finish_colour_texture(unsigned colour);
    void set_wanted(Layers wanted);
    // After a change of what is drawn.
    void remake_colour_texture();

    ShaderProgram program_;
    unsigned vao_ = 0;  // empty: the vertex shader needs no vertex data
    Source shown_;
    Source spare_;  // only its textures and extent count
    bool keeps_textures_ = false;
    std::unique_ptr<Sending> sending_;
    Layers wanted_{.water = true, .rivers = true, .ground = GroundColour::natural};
    double river_threshold_m2_ = 1e6;
    std::uint64_t generation_ = 0;
};

}  // namespace lm
