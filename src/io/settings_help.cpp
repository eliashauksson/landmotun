#include "io/settings_help.hpp"

#include <array>
#include <limits>

#include "core/config.hpp"
#include "core/number_text.hpp"

namespace lm {

namespace {

constexpr AllowedValues positive = RealRange{0.0, true, {}};
constexpr AllowedValues non_negative = RealRange{0.0, false, {}};
constexpr AllowedValues positive_up_to_one = RealRange{0.0, true, 1.0};
constexpr AllowedValues cells = IntegerRange{2, 16384};
constexpr AllowedValues edge = EdgeChoice{};
constexpr AllowedValues control = std::monostate{};  // not a config key

constexpr std::array table = {
    SettingHelp{"map", "width_m", "m", positive,
                "West-east extent of the map. Cells are square, so the cell size is "
                "dx = width_m / nx and the map is ny * dx from south to north. For a "
                "new map.",
                "map width"},
    SettingHelp{"map", "nx", "cells", cells,
                "Cells from west to east. More of them over the same width make dx smaller, "
                "so raise ny in proportion to keep the same area. Finer detail appears only "
                "as far as octaves provides it. More cells take more time and memory. For a "
                "new map.",
                "cells west to east"},
    SettingHelp{"map", "ny", "cells", cells,
                "Cells from south to north. The map is ny * dx tall. For a new map.",
                "cells south to north"},

    SettingHelp{"terrain", "seed", "", IntegerRange{0, std::numeric_limits<std::int64_t>::max()},
                "Picks the landscape. The same settings and seed give the same terrain. For a "
                "new map.",
                "seed"},
    SettingHelp{"terrain", "base_wavelength_m", "m", positive,
                "Wavelength of the first, largest noise octave, and so the size of the "
                "largest landforms. Below 2 dx no octave is kept and the map is flat. For a "
                "new map.",
                "size of the hills"},
    SettingHelp{"terrain", "relief_m", "m", non_negative,
                "Scales all heights. It is a bound: heights lie within plus or minus this "
                "value, not usually near it. With the default settings maps typically "
                "reach about half of it. 0 gives a flat map. For a new map.",
                "height of the land"},
    SettingHelp{"terrain", "octaves", "", IntegerRange{1, 32},
                "How many scales of noise are added up, each of a shorter wavelength than "
                "the one before. Octaves with a wavelength below 2 dx are left out. The "
                "count also rescales all heights, left-out octaves included: slightly at a "
                "small gain, strongly at a gain near 1. For a new map.",
                "layers of detail"},
    SettingHelp{"terrain", "lacunarity", "", RealRange{1.0, true, {}},
                "Wavelength ratio between octaves: each octave's wavelength is that of the "
                "one before divided by this. For a new map.",
                "their size ratio"},
    SettingHelp{"terrain", "gain", "", positive_up_to_one,
                "Amplitude ratio between octaves: each octave's height is that of the one "
                "before times this. Higher is rougher. For a new map.",
                "their strength ratio"},

    SettingHelp{"boundary", "west", "", edge,
                "The west edge. outlet: water leaves the map there, and the edge cells keep "
                "their height. closed: nothing crosses it. At least one of the four edges "
                "must be an outlet. For a new map, and for Load if the edges stored in a "
                "snapshot cannot be used. Play and Step keep the edges of the map on "
                "screen.",
                "west edge"},
    SettingHelp{"boundary", "east", "", edge, "The east edge; see west.",
                "east edge"},
    SettingHelp{"boundary", "south", "", edge, "The south edge; see west.",
                "south edge"},
    SettingHelp{"boundary", "north", "", edge, "The north edge; see west.",
                "north edge"},

    SettingHelp{"climate", "rain_m_per_yr", "m/yr", non_negative,
                "Rain as depth of water per year, the same everywhere. All of it runs off. A new "
                "map starts with it; the bar changes it later. A version 1 snapshot stores none "
                "and takes what the world before it began with.",
                "rain"},

    SettingHelp{"time", "dt_yr", "years", positive,
                "Sets the starting step size in the bar, in years. Changes in the bar count "
                "from the next step, even while playing."},

    SettingHelp{"uplift", "rate_m_per_yr", "m/yr", non_negative,
                "How fast all ground except sea and outlet cells rises. A new map starts with it; "
                "the bar changes it later. A version 1 snapshot stores none and takes what the "
                "world before it began with.",
                "uplift"},

    SettingHelp{"uplift", "fade_inland_m", "m", non_negative,
                "How far inland of the coast the uplift map reaches its full rate. The map is "
                "made when a world is generated, from its starting coast: 1 this far inland and "
                "beyond, 0 at fade_offshore_m out to sea and beyond, straight in between by "
                "distance. Sea cells rise by their factor, so the coast slowly moves out. 0 and 0 "
                "gives land 1 and sea 0. A new uplift rate, set in the bar, does not change the "
                "map.",
                "full uplift inland"},

    SettingHelp{"uplift", "fade_offshore_m", "m", non_negative,
                "How far out to sea the uplift map reaches 0. See fade_inland_m. A map "
                "loaded from a file keeps the map it was saved with; one saved before "
                "this setting existed has none, and rises as before: land at the rate, "
                "sea and outlet cells fixed.",
                "no uplift at sea"},

    SettingHelp{"erosion", "k", "m^(1 - 2m) per year", non_negative,
                "Erodibility of bedrock in the stream power law E = k * A^m * S^n: E is the "
                "erosion rate, A the drainage area in m^2 and S the slope. Erosion is off when "
                "this and k_sediment are 0. At m = 0.5 the unit is 1/yr, whatever n is. Sea, "
                "outlet and lake cells do not erode. Counts from the next step.",
                "cut rock"},
    SettingHelp{"erosion", "m", "", RealRange{0.0, false, 2.0},
                "Exponent of the drainage area in E = k * A^m * S^n. It also sets the unit of k. "
                "Counts from the next step.",
                "power of drainage area"},
    SettingHelp{"erosion", "n", "", RealRange{0.5, false, 4.0},
                "Exponent of the slope in E = k * A^m * S^n. Exactly 1 uses a direct formula. Any "
                "other value is solved by iteration, which is slower: the erosion stage takes "
                "about 4 times as long at n = 2. Counts from the next step.",
                "power of slope"},
    SettingHelp{"erosion", "g", "", RealRange{0.0, false, max_deposition_g},
                "How readily rivers drop the sediment they carry, on bare bedrock (g_sediment on "
                "covered ground): the deposition term (g / N) * Q, with Q the net erosion of the "
                "N cells upstream, the cell included, and what creep and landslides brought to "
                "the rivers there. It makes steady slopes (1 + g)^(1/n) times as steep (less with "
                "gravel on river beds, gravel_scale_m). Deposition is off with g and g_sediment "
                "both 0. It is solved in passes, which take longer; a step that does not settle "
                "in 100 passes is refused (likelier with a large g and a long step). Lakes keep "
                "what reaches them, up to their volume; what reaches the sea builds deltas "
                "([delta]); what reaches an outlet is gone. Counts from the next step.",
                "drop load on rock"},
    SettingHelp{"erosion", "k_sediment", "m^(1 - 2m) per year", non_negative,
                "How easily a river cuts sediment. Without gravel cover, it cuts through the "
                "cell's sediment at k_sediment before cutting bedrock at k, even within one step. "
                "With gravel cover it cuts both at once. The default gravel_scale_m is 1 m. At "
                "0.01 m or more, k_sediment must be above 0. Counts from the next step.",
                "cut sediment"},
    SettingHelp{"erosion", "g_sediment", "", RealRange{0.0, false, max_deposition_g},
                "g on sediment: used from 1 m of cover, g on bare rock, in proportion between, by "
                "the sediment at the start of each step. 0 for both switches deposition off. "
                "Counts from the next step.",
                "drop load on sediment"},
    SettingHelp{"erosion", "channel_area_m2", "m^2", non_negative,
                "The drainage area from which a dry cell is a river cell. Rivers then cut river "
                "cells only, creep and landslides act on the other dry cells only (hillside "
                "cells), and what they bring to a river goes down it within the step. 0 is off: "
                "rivers, creep and landslides all act on every dry cell. It should be several "
                "cells' area: below one cell's, every dry cell is a river cell. Published values "
                "are 0.01 to 5 km^2 (10,000 to 5 million m^2). The default erosion, hillslope and "
                "landslide values were set with it at 0.05 km^2 (50,000 m^2). Counts from the "
                "next step.",
                "a river starts at"},
    SettingHelp{"erosion", "gravel_scale_m", "m", RealRange{0.0, false, max_gravel_scale_m},
                "At this gravel thickness, 1/e (37 %) of the river's power reaches the rock. The "
                "river can keep a thin layer of gravel while cutting the rock beneath it. The "
                "default is 1 m, as in published tests. No measured value is known. Below 0.01 m, "
                "including 0, the river must remove all sediment before cutting rock. At 0.01 m "
                "or more, k_sediment must be positive. Keep it at least as high as k or a long "
                "step may be refused. Gravel cover only works with river cells (channel_area_m2 "
                "above 0) and at least one of g or g_sediment above 0. Counts from the next step.",
                "gravel shield"},

    SettingHelp{"valley_floors", "soft_rate_per_yr", "1/yr",
                RealRange{0.0, false, max_floor_rate_per_yr},
                "How fast a river wears back valley walls in soft rock or thick sediment, "
                "widening the floor. Multiply this rate by drainage area in m^2 to get the rock "
                "moved sideways in m^2 a year per metre of valley. Fits to measured valleys give "
                "1.2e-10 to 3.4e-10. The default of 3.0e-10 was chosen together with the defaults "
                "for k and k_sediment. Fast downcutting narrows the floor. With one height per "
                "cell, simulated ground shows floors about two cells wide or wider. 2D shows only "
                "this ground. With detail on, 3D draws every floor between cells, even narrow "
                "ones. The pinned card shows a floor's stored width. Only river cells draining at "
                "least 1 km^2 qualify. This requires channel_area_m2 above 0, erosion on and g or "
                "g_sediment above 0. Both rates at 0 switch floors off: under Processes a 0 for "
                "one sets the other to 0 too, and a config file with just one at 0 is refused. "
                "Counts from the next step.",
                "wear soft walls"},
    SettingHelp{"valley_floors", "hard_rate_per_yr", "1/yr",
                RealRange{0.0, false, max_floor_rate_per_yr},
                "How fast a river wears back valley walls where hard bedrock ([geology]) has "
                "little or no sediment cover. The default, 1.2e-10, is the low end of fits to "
                "measured valleys. Both rates at 0 switch floors off, see soft_rate_per_yr. "
                "Counts from the next step.",
                "wear hard walls"},
    SettingHelp{"valley_floors", "belt_depths", "", RealRange{0.0, true, max_belt_depths},
                "How wide a floor gets on open ground, where the river does not cut down: this "
                "many times the depth of the full river, in any rock. A flume experiment gives "
                "321, the theory of meanders about 500. It does nothing with the two rates at 0. "
                "Counts from the next step.",
                "widest, in river depths"},

    SettingHelp{"hillslope", "diffusivity_m2_per_yr", "m^2/yr", non_negative,
                "How fast soil creeps downhill: linear diffusion, which rounds hilltops and fills "
                "hollows. 0 switches it off. On temperate, soil-covered slopes values of about "
                "0.001 to 0.01 are common; the default is larger, to stand for gullies and small "
                "slides that the cells cannot hold. Sea, outlet and lake cells do not change by "
                "creep; what creeps into the sea joins its deltas, and into a lake fills it. A "
                "large value with a long step and small cells is split into substeps, which take "
                "longer, and a step needing more than 1000 is refused. Counts from the next step.",
                "soil creeps downhill"},

    SettingHelp{"delta", "topset_slope", "", RealRange{min_delta_slope, false, max_topset_slope},
                "What rivers, creep and slides bring to the sea is laid down as a delta around "
                "each mouth, as far as kept_share lets it. This is the slope of its top, rising "
                "inland from the new shoreline. A sea cell filled above sea level is land from "
                "the next step. What a delta puts on the cells of an outlet edge leaves the map, "
                "and so does what it has no sea left for. Counts from the next step.",
                "slope of the top"},
    SettingHelp{"delta", "foreset_slope", "", RealRange{min_delta_slope, false, max_foreset_slope},
                "Slope of a delta's front, falling from the shoreline to the sea floor. A smaller "
                "value spreads the same volume wider. Counts from the next step.",
                "slope of the front"},
    SettingHelp{"delta", "roughness", "", RealRange{0.0, false, max_delta_roughness},
                "How uneven deltas are laid down. Each sea cell gets a fixed height offset of up "
                "to this many times the top's drop across one cell, so rivers on the new land "
                "wind instead of running straight. 0 gives smooth cones. Counts from the next "
                "step.",
                "unevenness"},
    SettingHelp{"delta", "kept_share", "", RealRange{0.0, false, 1.0},
                "The share of what reaches a river mouth that stays there as a delta. The rest "
                "leaves the map, as the mud that a real sea carries away. Real coasts keep a "
                "quarter to four fifths. A lower value makes the sea last longer; the full share "
                "keeps all that the deltas have room for. Counts from the next step.",
                "sediment that stays"},
    SettingHelp{"delta", "lake_topset_slope", "", RealRange{0.0, false, max_topset_slope},
                "Rivers that enter a lake build fans into it, as deltas in the sea. This is the "
                "slope of their top; the front takes foreset_slope. 0, and anything below 1e-6, "
                "fills lakes level. Only with river cells (channel_area_m2 above 0) and g or "
                "g_sediment above 0; without them lakes fill level at any value. Counts from the "
                "next step.",
                "slope in lakes"},

    SettingHelp{"landslides", "sediment_slope", "", RealRange{0.0, false, max_landslide_slope},
                "The steepest slope (height over distance between neighbouring cells) that "
                "sediment stands at. Steeper ground slides in the same step, and the debris runs "
                "downhill, settling where it is gentler than this. 0 switches all landslides off. "
                "Counts from the next step.",
                "steepest sediment"},
    SettingHelp{"landslides", "soft_rock_slope", "", RealRange{0.0, false, max_landslide_slope},
                "The steepest slope bare soft rock stands at; on uniform rock, all rock. A value "
                "below sediment_slope counts as sediment_slope. A slope measured over wide cells "
                "is gentler than the faces within them. Counts from the next step.",
                "steepest soft rock"},
    SettingHelp{"landslides", "hard_rock_slope", "", RealRange{0.0, false, max_landslide_slope},
                "The steepest slope bare hard rock stands at ([geology]). Higher than the soft "
                "rock's, it lets hard layers stand as cliffs. A value below sediment_slope counts "
                "as sediment_slope. Counts from the next step.",
                "steepest hard rock"},

    SettingHelp{"geology", "layer_thickness_m", "m", positive,
                "The rock is layered: bins this thick, each hard or not on its own, so that "
                "several like ones make a thicker layer. For a new map.",
                "layer thickness"},
    SettingHelp{"geology", "hard_fraction", "", RealRange{0.0, false, 1.0},
                "The share of the layers that are hard rock. 0 gives uniform rock, and the "
                "other settings here then do nothing. For a new map.",
                "hard rock"},
    SettingHelp{"geology", "hard_k_factor", "", positive_up_to_one,
                "Erodibility of hard rock as a share of [erosion] k: 0.1 erodes ten times "
                "more slowly, and 1 gives uniform rock. Sediment is not changed. For a "
                "new map.",
                "hard rock erodes at"},
    SettingHelp{"geology", "dip_deg", "degrees", RealRange{0.0, false, max_dip_deg},
                "How steeply the layers tilt. Level layers tend to leave flat-topped "
                "heights, tilted ones ridges with one gentle side, steep ones narrow "
                "bands. For a new map.",
                "layers tilt by"},
    SettingHelp{"geology", "dip_direction_deg", "degrees", RealRange{0.0, false, 360.0},
                "The compass direction the layers go down towards: 0 north, 90 east. For a "
                "new map.",
                "they go down towards"},
    SettingHelp{"geology", "fold_amplitude_m", "m", non_negative,
                "Bends the layers up and down by smooth noise; a bend reaches at most about "
                "0.7 of this. 0 leaves them flat planes. For a new map.",
                "height of folds"},
    SettingHelp{"geology", "fold_wavelength_m", "m", positive,
                "The horizontal size of the folds. For a new map.",
                "space between folds"},

    SettingHelp{"view", "north up", "", control,
                "Turns the 3D view so that you look north. Place, height and distance stay. The "
                "needle's red half points north. The 2D map always has north up."},
    SettingHelp{"view", "2D and 3D", "", control,
                "Both views show the same place at the same size. Drag to move the 2D map or to "
                "turn the 3D view, which a right drag moves. The wheel zooms to the mouse in "
                "both."},
    SettingHelp{"view", "whole map", "", control,
                "Shows all of the map in the window. In 3D this also turns north up. The Home "
                "key does the same."},
    SettingHelp{"view", "vertical exaggeration", "times", control,
                "3D view only: heights are drawn this many times taller. 1 is true scale. "
                "It changes the picture, not the world.",
                "heights"},
    SettingHelp{"view", "detail", "", control,
                "3D view only: draw made-up ground between the cells, down to about 1 m. The "
                "simulation knows one height a cell; hills, rivers, lakes and sediment "
                "come from it. The shapes smaller than a cell are invented to fit those "
                "heights, rougher on hard rock and smooth on sediment, and nothing is "
                "computed from them. Along rivers draining at least 1 km^2, "
                "the ground between cells forms a flat floor at the simulated river bed, with a "
                "channel cut into it. Floors take their simulated width up to 10 cells. How the "
                "floor shifts slowly from side to side around the fixed river line is made up, "
                "as are the channel's curves and shape, the floor's edge, the walls rising from "
                "it and the gravel pattern. Shores run where that ground meets the water, at most "
                "half a cell from the simulation's lake and sea cells. A run makes it anew for "
                "each picture, so close to the ground its pictures come less often. Off "
                "draws the cells alone, and gives the fastest run. The pinned card always reads "
                "the cells.",
                "detail between cells"},
    SettingHelp{"view", "look", "", control,
                "3D view only: how wide rivers are drawn. true: as wide as rivers of "
                "their discharge are (7.2 m at 1 m^3/s, growing with its square root; below "
                "about 1 m^3/s that is an extrapolation), so from afar most fade out. "
                "wider from afar: the same close up, up to 10 times wider from afar, and a river "
                "thinner than a line of 1.5 to 3 pixels is drawn as that line. None is drawn "
                "wider than 3.6 cells. It changes the picture, not the world.",
                "river width"},
    SettingHelp{"view", "natural", "", control,
                "The ground coloured by its height, from sea level up, or in 2D with sea and "
                "lakes hidden from the lowest ground. In 3D, bare rock turns to sand under "
                "sediment, fully from 1 m. Valley floors have patches of pale gravel, fully from "
                "0.3 m of sediment. From afar or with detail off the whole floor is tinted, the "
                "more the wider it is, fully from one cell."},
    SettingHelp{"view", "sediment", "", control,
                "How much loose material lies on the solid rock. Purple means 1 cm or less, "
                "yellow 100 m or more. Each step on the scale means ten times as much. Sea and "
                "lakes hide the colours where they are shown."},
    SettingHelp{"view", "hardness", "", control,
                "Yellow is hard rock and purple soft rock, at the top of the solid rock, also "
                "under loose material. As the ground wears away, other layers come through. "
                "Not there if all the rock is alike. Sea and lakes hide the colours where they "
                "are shown.",
                "rock hardness"},
    SettingHelp{"view", "uplift", "", control,
                "How fast each cell rises, from zero (purple) to the world's uplift rate "
                "(yellow). Not there for files from before uplift maps existed. Sea and lakes "
                "hide the colours where they are shown."},
    SettingHelp{"view", "area", "", control,
                "How much land drains through each cell, from one cell (purple) to the largest "
                "area (yellow). Each step on the scale multiplies the area by the same number. "
                "The sea has no colour. No rivers are drawn over it, since yellow already "
                "shows them.",
                "drainage area"},
    SettingHelp{"view", "rivers", "", control,
                "The slider sets the smallest area that drains through a river cell. Below it "
                "is the water from that area with this world's rain. It changes only the "
                "picture. 2D colours cells; 3D draws smooth lines downstream on dry ground, "
                "also out of lakes, wider the more water they carry. Below about 1 m^3/s the "
                "widths are guesses beyond what was measured. There are no rivers on the sea, "
                "nor over the drainage area."},
    SettingHelp{"view", "sea and lakes", "", control,
                "Switch them off in 2D to see the ground beneath. The colours of the heights "
                "then start at the lowest ground instead of sea level. The 3D view always "
                "shows sea and lakes."},
    SettingHelp{"view", "card", "", control,
                "What the simulation holds at one place. Click the land in 2D or 3D to pin the card "
                "there, and click elsewhere to move it. Its values follow the run. Esc or its x "
                "closes it. A ring without a red dot means that a hill hides the place.",
                "pinned card"},
    SettingHelp{"view", "copy exact values", "", control,
                "Copies every value of this cell, with all digits, to paste into a text or a "
                "script."},
    SettingHelp{"view", "numbers", "", control,
                "How fast the app draws, how fine the ground is, how long steps and pictures take, "
                "the map's size and the last three messages. F3 shows and hides them. They make "
                "way when there is too little room.",
                "technical numbers"},

    SettingHelp{"run", "play", "", control,
                "Starts or pauses play. Steps follow one another at the chosen pace. When you "
                "pause, the current step finishes first."},
    SettingHelp{"run", "step", "", control,
                "Takes one time step, as long as the step size says. You can only step while "
                "paused."},
    SettingHelp{"run", "pace", "yr a second", control,
                "How many years pass on the map in a second while it plays. If the computer "
                "falls behind, the time display shows the pace it reaches."},
    SettingHelp{"run", "step size", "yr", control,
                "How many years one step covers. Short steps are more exact. Long steps get "
                "further in the same time. Changes count from the next step, even while "
                "playing. Yellow means a size other than the usual 1,000 yr."},
    SettingHelp{"run", "forcing", "", control,
                "How fast the land rises and how much rain falls, in the world on screen. "
                "Changes count from the next step, even while playing, and are yellow until "
                "then. Save does not keep a change still waiting, and a new map drops it.",
                "uplift and rain"},
    SettingHelp{"run", "look", "", control,
                "Says what is not to scale in 3D. Click to change the heights, the rivers' width "
                "and the detail between the cells.",
                "3D look"},
    SettingHelp{"run", "help", "", control,
                "What every control and setting does, with a search."},
    SettingHelp{"run", "processes", "", control,
                "How rivers, valley floors, hillsides, landslides and deltas shape the land: "
                "20 values. Changes count from the next step, even while playing. Yellow "
                "means a value other than the default."},
    SettingHelp{"run", "worlds", "", control,
                "The world on screen: its file's name or, until it is saved, its seed. Click "
                "to save it, open another one, make a new map or export files."},
    SettingHelp{"run", "save", "", control,
                "Saves the world on screen with a small picture under this name in out/worlds. "
                "If the name is taken, the app adds a number. Your existing files are safe."},
    SettingHelp{"run", "open", "", control,
                "Opens a saved world in place of the one on screen. If you haven't saved the "
                "current world, the app asks first. Press Tab to complete a path as you type."},
    SettingHelp{"run", "export heights", "", control,
                "Saves the land's heights, the sediment's thickness, two pictures and the "
                "world's settings in a new folder in out/export. You can use these files in "
                "other programs."},
    SettingHelp{"run", "picture", "", control,
                "Saves a picture of the land as it was last seen, without the controls, in "
                "out/screenshots."},
    SettingHelp{"run", "new map", "", control,
                "Opens a page to choose the size, land, rock and edges of a new map, with a "
                "picture of the land it starts with. The world on screen stays until you press "
                "Create."},
    SettingHelp{"run", "new seed", "", control,
                "Picks a random whole number from 1 to 999,999. You get different land with the "
                "same settings."},
    SettingHelp{"run", "cells", "", control,
                "How many cells the longer side of the map has. The map keeps its shape. More "
                "cells show smaller valleys and take more time and memory.",
                "detail"},
    SettingHelp{"run", "more settings", "", control,
                "Shows or hides the other settings of a new map. They count either way."},
    SettingHelp{"run", "default values", "", control,
                "Sets everything on this page back to its default, the seed too. The settings "
                "under Processes stay as they are."},
    SettingHelp{"run", "back", "", control,
                "Closes this page and keeps the world on screen."},
    SettingHelp{"run", "create", "", control,
                "Makes a map with these settings and replaces the world on screen. If you "
                "haven't saved the current world, the app asks first. The values under "
                "Processes stay as they are."},
};

struct Describe {
    std::string operator()(std::monostate) const { return ""; }

    std::string operator()(const RealRange& range) const {
        if (range.hi && !range.above_lo) {
            return number_text(range.lo) + " to " + number_text(*range.hi);
        }
        std::string text = (range.above_lo ? "greater than " : "at least ") + number_text(range.lo);
        if (range.hi) {
            text += ", at most " + number_text(*range.hi);
        }
        return text;
    }

    std::string operator()(const IntegerRange& range) const {
        return "a whole number, " + std::to_string(range.lo) + " to " + std::to_string(range.hi);
    }

    std::string operator()(EdgeChoice) const {
        return std::string(edge_kind_name(EdgeKind::outlet)) + " or " +
               edge_kind_name(EdgeKind::closed);
    }
};

}  // namespace

std::span<const SettingHelp> settings_help() {
    return table;
}

const SettingHelp* find_setting_help(std::string_view section, std::string_view key) {
    for (const SettingHelp& entry : table) {
        if (entry.section == section && entry.key == key) {
            return &entry;
        }
    }
    return nullptr;
}

std::string describe(const AllowedValues& allowed) {
    return std::visit(Describe{}, allowed);
}

}  // namespace lm
