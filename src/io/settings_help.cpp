#include "io/settings_help.hpp"

#include <algorithm>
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

using enum HelpTopic;

constexpr std::array table = {
    SettingHelp{"run", "play", "", control, running, "",
                "Starts or pauses play. Steps follow one another at the chosen pace.",
                "When you pause, the current step finishes first.",
                "Space"},
    SettingHelp{"run", "step", "", control, running, "",
                "Takes one time step, as long as the step size says. You can only step while "
                "paused.",
                "",
                ". (full stop)"},
    SettingHelp{"run", "pace", "yr a second", control, running, "",
                "How many years pass on the map in a second while it plays.",
                "If the computer falls behind, the time display shows the pace it reaches.",
                "+ and -"},
    SettingHelp{"run", "step size", "yr", control, running, "",
                "How many years one step covers. Short steps are more exact. Long steps get "
                "further in the same time.",
                "Changes count from the next step, even while playing. Yellow means a size other "
                "than the usual 1,000 yr."},
    SettingHelp{"time", "dt_yr", "years", positive, running, "first step size",
                "The step size that the bar begins with, in years.",
                "Changes in the bar count from the next step, even while playing."},
    SettingHelp{"run", "forcing", "", control, running, "uplift and rain",
                "How fast the land rises and how much rain falls, in the world on screen.",
                "Changes count from the next step, even while playing, and are yellow until "
                "then. Save does not keep a change still waiting, and a new map drops it."},
    SettingHelp{"run", "help", "", control, running, "",
                "The keys, and what every control and setting does, with a search.",
                "",
                "F1"},
    SettingHelp{"run", "processes", "", control, running, "",
                "How rivers, valley floors, hillsides, landslides and deltas shape the land: 20 "
                "values.",
                "Changes count from the next step, even while playing. Yellow means a value "
                "other than the default."},

    SettingHelp{"view", "north up", "", control, looking, "",
                "Turns the 3D view so that you look north. Place, height and distance stay.",
                "The needle's red half points north. The 2D map always has north up.",
                "N"},
    SettingHelp{"view", "2D and 3D", "", control, looking, "",
                "Both views show the same place at the same size.",
                "Drag to move the 2D map or to turn the 3D view, which a right drag moves. The "
                "wheel zooms to the mouse in both.",
                "V"},
    SettingHelp{"view", "whole map", "", control, looking, "",
                "Shows all of the map in the window. In 3D this also turns north up.",
                "",
                "Home"},
    SettingHelp{"run", "look", "", control, looking, "3D look",
                "Says what is not to scale in 3D. Click to change the heights, the rivers' width "
                "and the detail between the cells."},
    SettingHelp{"view", "vertical exaggeration", "times", control, looking, "heights",
                "3D view only: heights are drawn this many times taller. 1 is true scale.",
                "It changes the picture, not the world."},
    SettingHelp{"view", "look", "", control, looking, "river width",
                "3D view only: how wide rivers are drawn, true or wider from afar. It changes "
                "the picture, not the world.",
                "true: as wide as rivers of their discharge are (7.2 m at 1 m^3/s, growing with "
                "its square root; below about 1 m^3/s that is an extrapolation), so from afar "
                "most fade out. wider from afar: the same close up, up to 10 times wider from "
                "afar, and a river thinner than a line of 1.5 to 3 pixels is drawn as that line. "
                "None is drawn wider than 3.6 cells."},
    SettingHelp{"view", "detail", "", control, looking, "detail between cells",
                "3D view only: draw made-up ground between the cells, down to about 1 m. Off "
                "draws the cells alone, and gives the fastest run.",
                "The simulation knows one height a cell; hills, rivers, lakes and sediment come "
                "from it. The shapes smaller than a cell are invented to fit those heights, "
                "rougher on hard rock and smooth on sediment, and nothing is computed from them. "
                "Along rivers draining at least 1 km^2, the ground between cells forms a flat "
                "floor at the simulated river bed, with a channel cut into it. Floors take their "
                "simulated width up to 10 cells. How the floor shifts slowly from side to side "
                "around the fixed river line is made up, as are the channel's curves and shape, "
                "the floor's edge, the walls rising from it and the gravel pattern. Shores run "
                "where that ground meets the water, at most half a cell from the simulation's "
                "lake and sea cells. A run makes it anew for each picture, so close to the "
                "ground its pictures come less often. The pinned card always reads the cells."},
    SettingHelp{"view", "natural", "", control, looking, "",
                "The ground coloured by its height, from sea level up, or in 2D with sea and "
                "lakes hidden from the lowest ground.",
                "In 3D, bare rock turns to sand under sediment, fully from 1 m. Valley floors "
                "have patches of pale gravel, fully from 0.3 m of sediment. From afar or with "
                "detail off the whole floor is tinted, the more the wider it is, fully from one "
                "cell."},
    SettingHelp{"view", "sediment", "", control, looking, "",
                "How much loose material lies on the solid rock. Purple means 1 cm or less, "
                "yellow 100 m or more.",
                "Each step on the scale means ten times as much. Sea and lakes hide the colours "
                "where they are shown."},
    SettingHelp{"view", "hardness", "", control, looking, "rock hardness",
                "Yellow is hard rock and purple soft rock, at the top of the solid rock, also "
                "under loose material.",
                "As the ground wears away, other layers come through. Not there if all the rock "
                "is alike. Sea and lakes hide the colours where they are shown."},
    SettingHelp{"view", "uplift", "", control, looking, "",
                "How fast each cell rises, from zero (purple) to the world's uplift rate "
                "(yellow).",
                "Not there for files from before uplift maps existed. Sea and lakes hide the "
                "colours where they are shown."},
    SettingHelp{"view", "area", "", control, looking, "drainage area",
                "How much land drains through each cell, from one cell (purple) to the largest "
                "area (yellow).",
                "Each step on the scale multiplies the area by the same number. The sea has no "
                "colour. No rivers are drawn over it, since yellow already shows them."},
    SettingHelp{"view", "rivers", "", control, looking, "",
                "The slider sets the smallest area that drains through a river cell. It changes "
                "only the picture.",
                "Below it is the water from that area with this world's rain. 2D colours cells; "
                "3D draws smooth lines downstream on dry ground, also out of lakes, wider the "
                "more water they carry. Below about 1 m^3/s the widths are guesses beyond what "
                "was measured. There are no rivers on the sea, nor over the drainage area."},
    SettingHelp{"view", "sea and lakes", "", control, looking, "",
                "Switch them off in 2D to see the ground beneath. The 3D view always shows sea "
                "and lakes.",
                "Without them the colours of the heights start at the lowest ground instead of "
                "sea level."},
    SettingHelp{"view", "card", "", control, looking, "pinned card",
                "What the simulation holds at one place. Click the land in 2D or 3D to pin the "
                "card there, and click elsewhere to move it.",
                "Its values follow the run. Esc or its x closes it. A ring without a red dot "
                "means that a hill hides the place."},
    SettingHelp{"view", "copy exact values", "", control, looking, "",
                "Copies every value of this cell, with all digits, to paste into a text or a "
                "script."},
    SettingHelp{"view", "numbers", "", control, looking, "technical numbers",
                "How fast the app draws, how fine the ground is, how long steps and pictures "
                "take, the map's size and the last three messages.",
                "They make way when there is too little room.",
                "F3"},

    SettingHelp{"erosion", "k", "m^(1 - 2m) per year", non_negative, processes, "cut rock",
                "How easily a river cuts bedrock. Erosion is off when this and \"cut sediment\" "
                "are 0.",
                "It is k in the stream power law E = k * A^m * S^n: E is the erosion rate, A the "
                "drainage area in m^2 and S the slope. At m = 0.5 the unit is 1/yr, whatever n "
                "is. Sea, outlet and lake cells do not erode. Counts from the next step."},
    SettingHelp{"erosion", "k_sediment", "m^(1 - 2m) per year",
                non_negative, processes, "cut sediment",
                "How easily a river cuts sediment.",
                "Without gravel cover, it cuts through the cell's sediment at this rate before "
                "cutting bedrock, even within one step. With gravel cover it cuts both at once. "
                "The default gravel shield is 1 m. At 0.01 m or more, this value must be above "
                "0. Counts from the next step."},
    SettingHelp{"erosion", "m", "",
                RealRange{0.0, false, 2.0}, processes, "power of drainage area",
                "How strongly erosion grows with the area that drains through a river: m in E = "
                "k * A^m * S^n.",
                "It also sets the unit of \"cut rock\". Counts from the next step."},
    SettingHelp{"erosion", "n", "", RealRange{0.5, false, 4.0}, processes, "power of slope",
                "How strongly erosion grows with the slope: n in E = k * A^m * S^n.",
                "Exactly 1 uses a direct formula. Any other value is solved by iteration, which "
                "is slower: the erosion stage takes about 4 times as long at n = 2. Counts from "
                "the next step."},
    SettingHelp{"erosion", "g", "",
                RealRange{0.0, false, max_deposition_g}, processes, "drop load on rock",
                "How readily rivers drop the sediment they carry, on bare bedrock. Deposition is "
                "off with this and \"drop load on sediment\" both 0.",
                "The deposition term is (g / N) * Q, with g this value and Q the net erosion of "
                "the N cells upstream, the cell included, and what creep and landslides brought "
                "to the rivers there. It makes steady slopes (1 + g)^(1/n) times as steep (less "
                "with a gravel shield on river beds). It is solved in passes, which take longer; "
                "a step that does not settle in 100 passes is refused (likelier with a large "
                "value and a long step). Lakes keep what reaches them, up to their volume; what "
                "reaches the sea builds deltas; what reaches an outlet is gone. Counts from the "
                "next step."},
    SettingHelp{"erosion", "g_sediment", "",
                RealRange{0.0, false, max_deposition_g}, processes, "drop load on sediment",
                "How readily rivers drop their load where sediment covers the rock: this value "
                "from 1 m of cover, \"drop load on rock\" on bare rock.",
                "In proportion between, by the sediment at the start of each step. 0 for both "
                "switches deposition off. Counts from the next step."},
    SettingHelp{"erosion", "gravel_scale_m", "m",
                RealRange{0.0, false, max_gravel_scale_m}, processes, "gravel shield",
                "At this gravel thickness, 1/e (37 %) of the river's power reaches the rock.",
                "The river can keep a thin layer of gravel while cutting the rock beneath it. "
                "The default is 1 m, as in published tests. No measured value is known. Below "
                "0.01 m, including 0, the river must remove all sediment before cutting rock. At "
                "0.01 m or more, \"cut sediment\" must be positive. Keep it at least as high as "
                "\"cut rock\" or a long step may be refused. Gravel cover only works with river "
                "cells (\"a river starts at\" above 0) and at least one of the two values for "
                "dropping load above 0. Counts from the next step."},
    SettingHelp{"erosion", "channel_area_m2", "m^2", non_negative, processes, "a river starts at",
                "The drainage area from which a dry cell is a river cell. 0 is off: rivers, "
                "creep and landslides all act on every dry cell.",
                "Rivers then cut river cells only, creep and landslides act on the other dry "
                "cells only (hillside cells), and what they bring to a river goes down it within "
                "the step. It should be several cells' area: below one cell's, every dry cell is "
                "a river cell. Published values are 0.01 to 5 km^2 (10,000 to 5 million m^2). "
                "The default erosion, hillslope and landslide values were set with it at 0.05 "
                "km^2 (50,000 m^2). Counts from the next step."},
    SettingHelp{"valley_floors", "soft_rate_per_yr", "1/yr",
                RealRange{0.0, false, max_floor_rate_per_yr}, processes, "wear soft walls",
                "How fast a river wears back valley walls in soft rock or thick sediment, "
                "widening the floor. 0 switches floors off.",
                "Multiply this rate by drainage area in m^2 to get the rock moved sideways in "
                "m^2 a year per metre of valley. Fits to measured valleys give 1.2e-10 to "
                "3.4e-10. The default of 3.0e-10 was chosen together with the defaults for \"cut "
                "rock\" and \"cut sediment\". Fast downcutting narrows the floor. With one "
                "height per cell, simulated ground shows floors about two cells wide or wider. "
                "2D shows only this ground. With detail on, 3D draws every floor between cells, "
                "even narrow ones. The pinned card shows a floor's stored width. Only river "
                "cells draining at least 1 km^2 qualify. This requires \"a river starts at\" "
                "above 0, erosion on and one of the two values for dropping load above 0. Both "
                "rates at 0 switch floors off: under Processes a 0 for one sets the other to 0 "
                "too, and a config file with just one at 0 is refused. Counts from the next "
                "step."},
    SettingHelp{"valley_floors", "hard_rate_per_yr", "1/yr",
                RealRange{0.0, false, max_floor_rate_per_yr}, processes, "wear hard walls",
                "How fast a river wears back valley walls where hard bedrock has little or no "
                "sediment cover. 0 switches floors off.",
                "The default, 1.2e-10, is the low end of fits to measured valleys. Both rates at "
                "0 switch floors off, see \"wear soft walls\". Counts from the next step."},
    SettingHelp{"valley_floors", "belt_depths", "",
                RealRange{0.0, true, max_belt_depths}, processes, "widest, in river depths",
                "How wide a floor gets on open ground, where the river does not cut down: this "
                "many times the depth of the full river, in any rock.",
                "A flume experiment gives 321, the theory of meanders about 500. It does nothing "
                "with the two rates at 0. Counts from the next step."},
    SettingHelp{"hillslope", "diffusivity_m2_per_yr", "m^2/yr",
                non_negative, processes, "soil creeps downhill",
                "How fast soil creeps downhill, which rounds hilltops and fills hollows. 0 "
                "switches it off.",
                "It is linear diffusion. On temperate, soil-covered slopes values of about 0.001 "
                "to 0.01 are common; the default is larger, to stand for gullies and small "
                "slides that the cells cannot hold. Sea, outlet and lake cells do not change by "
                "creep; what creeps into the sea joins its deltas, and into a lake fills it. A "
                "large value with a long step and small cells is split into substeps, which take "
                "longer, and a step needing more than 1000 is refused. Counts from the next "
                "step."},
    SettingHelp{"landslides", "sediment_slope", "",
                RealRange{0.0, false, max_landslide_slope}, processes, "steepest sediment",
                "The steepest slope (height over distance between neighbouring cells) that "
                "sediment stands at. 0 switches all landslides off.",
                "Steeper ground slides in the same step, and the debris runs downhill, settling "
                "where it is gentler than this. Counts from the next step."},
    SettingHelp{"landslides", "soft_rock_slope", "",
                RealRange{0.0, false, max_landslide_slope}, processes, "steepest soft rock",
                "The steepest slope bare soft rock stands at; on uniform rock, all rock.",
                "A value below \"steepest sediment\" counts as that one. A slope measured over "
                "wide cells is gentler than the faces within them. Counts from the next step."},
    SettingHelp{"landslides", "hard_rock_slope", "",
                RealRange{0.0, false, max_landslide_slope}, processes, "steepest hard rock",
                "The steepest slope bare hard rock stands at. Higher than the soft rock's, it "
                "lets hard layers stand as cliffs.",
                "A value below \"steepest sediment\" counts as that one. Counts from the next "
                "step."},
    SettingHelp{"delta", "kept_share", "",
                RealRange{0.0, false, 1.0}, processes, "sediment that stays",
                "The share of what reaches a river mouth that stays there as a delta. The rest "
                "leaves the map, as the mud that a real sea carries away.",
                "Real coasts keep a quarter to four fifths. A lower value makes the sea last "
                "longer; the full share keeps all that the deltas have room for. Counts from the "
                "next step."},
    SettingHelp{"delta", "topset_slope", "",
                RealRange{min_delta_slope, false, max_topset_slope}, processes, "slope of the top",
                "The slope of a delta's top, rising inland from the new shoreline.",
                "What rivers, creep and slides bring to the sea is laid down as a delta around "
                "each mouth, as far as \"sediment that stays\" lets it. A sea cell filled above "
                "sea level is land from the next step. What a delta puts on the cells of an "
                "outlet edge leaves the map, and so does what it has no sea left for. Counts "
                "from the next step."},
    SettingHelp{"delta", "foreset_slope", "",
                RealRange{min_delta_slope, false, max_foreset_slope}, processes,
                "slope of the front",
                "The slope of a delta's front, falling from the shoreline to the sea floor.",
                "A smaller value spreads the same volume wider. Counts from the next step."},
    SettingHelp{"delta", "roughness", "",
                RealRange{0.0, false, max_delta_roughness}, processes, "unevenness",
                "How uneven deltas are laid down, so that rivers on the new land wind instead of "
                "running straight. 0 gives smooth cones.",
                "Each sea cell gets a fixed height offset of up to this many times the top's "
                "drop across one cell. Counts from the next step."},
    SettingHelp{"delta", "lake_topset_slope", "",
                RealRange{0.0, false, max_topset_slope}, processes, "slope in lakes",
                "Rivers that enter a lake build fans into it, as deltas in the sea. This is the "
                "slope of their top. 0 fills lakes level.",
                "The front takes \"slope of the front\". Anything below 1e-6 fills lakes level "
                "too. Only with river cells (\"a river starts at\" above 0) and one of the two "
                "values for dropping load above 0; without them lakes fill level at any value. "
                "Counts from the next step."},

    SettingHelp{"run", "new map", "", control, new_map, "",
                "Opens a page to choose the size, land, rock and edges of a new map, with a "
                "picture of the land it starts with.",
                "The world on screen stays until you press Create."},
    SettingHelp{"terrain", "seed", "",
                IntegerRange{0, std::numeric_limits<std::int64_t>::max()}, new_map, "seed",
                "Picks the landscape. The same settings and seed give the same terrain.",
                "For a new map."},
    SettingHelp{"run", "new seed", "", control, new_map, "",
                "Picks a random whole number from 1 to 999,999. You get different land with the "
                "same settings."},
    SettingHelp{"terrain", "octaves", "", IntegerRange{1, 32}, new_map, "layers of detail",
                "How many scales of noise are added up, each of a shorter wavelength than the "
                "one before.",
                "Those with a wavelength below 2 cells are left out. The count also rescales all "
                "heights, left-out ones included: slightly at a small strength ratio, strongly "
                "at one near 1. For a new map."},
    SettingHelp{"run", "cells", "", control, new_map, "detail",
                "How many cells the longer side of the map has. The map keeps its shape.",
                "More cells show smaller valleys and take more time and memory."},
    SettingHelp{"map", "nx", "cells", cells, new_map, "cells west to east",
                "Cells from west to east. More of them over the same width make the cells "
                "smaller.",
                "Raise \"cells south to north\" in proportion to keep the same area. Finer "
                "detail appears only as far as \"layers of detail\" provides it. More cells take "
                "more time and memory. For a new map."},
    SettingHelp{"map", "ny", "cells", cells, new_map, "cells south to north",
                "Cells from south to north. The map is this many cells tall.",
                "For a new map."},
    SettingHelp{"boundary", "west", "", edge, new_map, "west edge",
                "The west edge. outlet: water leaves the map there, and the edge cells keep "
                "their height. closed: nothing crosses it.",
                "At least one of the four edges must be an outlet. For a new map, and for "
                "opening a file whose stored edges cannot be used. Play and Step keep the edges "
                "of the map on screen."},
    SettingHelp{"boundary", "east", "", edge, new_map, "east edge",
                "The east edge; see \"west edge\"."},
    SettingHelp{"boundary", "south", "", edge, new_map, "south edge",
                "The south edge; see \"west edge\"."},
    SettingHelp{"boundary", "north", "", edge, new_map, "north edge",
                "The north edge; see \"west edge\"."},
    SettingHelp{"run", "more settings", "", control, new_map, "",
                "Shows or hides the other settings of a new map. They count either way."},
    SettingHelp{"run", "default values", "", control, new_map, "",
                "Sets everything on this page back to its default, the seed too. The settings "
                "under Processes stay as they are."},
    SettingHelp{"run", "create", "", control, new_map, "",
                "Makes a map with these settings and replaces the world on screen.",
                "If you haven't saved the current world, the app asks first. The values under "
                "Processes stay as they are."},
    SettingHelp{"run", "back", "", control, new_map, "",
                "Closes this page and keeps the world on screen.",
                "",
                "Esc"},
    SettingHelp{"terrain", "relief_m", "m", non_negative, new_map, "height of the land",
                "Scales all heights. They lie within plus or minus this value, not usually near "
                "it. 0 gives a flat map.",
                "With the default settings maps typically reach about half of it. For a new map."},
    SettingHelp{"terrain", "base_wavelength_m", "m", positive, new_map, "size of the hills",
                "The size of the largest landforms: the wavelength of the first, largest noise "
                "octave.",
                "Below 2 cells no octave is kept and the map is flat. For a new map."},
    SettingHelp{"map", "width_m", "m", positive, new_map, "map width",
                "West-east extent of the map. Cells are square: their size is this width over "
                "the cells from west to east.",
                "From south to north the map is as many cells tall as \"cells south to north\" "
                "says. For a new map."},
    SettingHelp{"geology", "hard_fraction", "", RealRange{0.0, false, 1.0}, new_map, "hard rock",
                "The share of the layers that are hard rock. 0 gives uniform rock, and the other "
                "settings of the rock then do nothing.",
                "For a new map."},
    SettingHelp{"uplift", "rate_m_per_yr", "m/yr", non_negative, new_map, "uplift",
                "How fast all ground except sea and outlet cells rises. A new map starts with "
                "it; the bar changes it later.",
                "A version 1 snapshot stores none and takes what the world before it began with."},
    SettingHelp{"climate", "rain_m_per_yr", "m/yr", non_negative, new_map, "rain",
                "Rain as depth of water per year, the same everywhere. All of it runs off. A new "
                "map starts with it; the bar changes it later.",
                "A version 1 snapshot stores none and takes what the world before it began with."},
    SettingHelp{"terrain", "lacunarity", "", RealRange{1.0, true, {}}, new_map, "their size ratio",
                "Wavelength ratio between octaves: each octave's wavelength is that of the one "
                "before divided by this.",
                "For a new map."},
    SettingHelp{"terrain", "gain", "", positive_up_to_one, new_map, "their strength ratio",
                "Amplitude ratio between octaves: each octave's height is that of the one before "
                "times this. Higher is rougher.",
                "For a new map."},
    SettingHelp{"geology", "layer_thickness_m", "m", positive, new_map, "layer thickness",
                "The rock is layered: bins this thick, each hard or not on its own, so that "
                "several like ones make a thicker layer.",
                "For a new map."},
    SettingHelp{"geology", "hard_k_factor", "", positive_up_to_one, new_map, "hard rock erodes at",
                "Erodibility of hard rock as a share of \"cut rock\": 0.1 erodes ten times more "
                "slowly, and 1 gives uniform rock.",
                "Sediment is not changed. For a new map."},
    SettingHelp{"geology", "dip_deg", "degrees",
                RealRange{0.0, false, max_dip_deg}, new_map, "layers tilt by",
                "How steeply the layers tilt.",
                "Level layers tend to leave flat-topped heights, tilted ones ridges with one "
                "gentle side, steep ones narrow bands. For a new map."},
    SettingHelp{"geology", "dip_direction_deg", "degrees",
                RealRange{0.0, false, 360.0}, new_map, "they go down towards",
                "The compass direction the layers go down towards: 0 north, 90 east.",
                "For a new map."},
    SettingHelp{"geology", "fold_amplitude_m", "m", non_negative, new_map, "height of folds",
                "Bends the layers up and down by smooth noise. 0 leaves them flat planes.",
                "A bend reaches at most about 0.7 of this. For a new map."},
    SettingHelp{"geology", "fold_wavelength_m", "m", positive, new_map, "space between folds",
                "The horizontal size of the folds.",
                "For a new map."},
    SettingHelp{"uplift", "fade_inland_m", "m", non_negative, new_map, "full uplift inland",
                "How far inland of the coast the uplift map reaches its full rate.",
                "The map is made with the world, from its starting coast: 1 this far inland and "
                "beyond, 0 at \"no uplift at sea\" out to sea and beyond, straight in between by "
                "distance. Sea cells rise by their factor, so the coast slowly moves out. 0 and "
                "0 gives land 1 and sea 0. A new uplift rate, set in the bar, does not change "
                "the map."},
    SettingHelp{"uplift", "fade_offshore_m", "m", non_negative, new_map, "no uplift at sea",
                "How far out to sea the uplift map reaches 0. See \"full uplift inland\".",
                "A map loaded from a file keeps the map it was saved with; one saved before this "
                "setting existed has none, and rises as before: land at the rate, sea and outlet "
                "cells fixed."},

    SettingHelp{"run", "worlds", "", control, worlds, "",
                "The world on screen: its file's name or, until it is saved, its seed.",
                "Click to save it, open another one, make a new map or export files."},
    SettingHelp{"run", "save", "", control, worlds, "",
                "Saves the world on screen with a small picture under this name in out/worlds.",
                "If the name is taken, the app adds a number. Your existing files are safe.",
                "Ctrl+S"},
    SettingHelp{"run", "open", "", control, worlds, "",
                "Opens a saved world in place of the one on screen. If you haven't saved the "
                "current world, the app asks first.",
                "Press Tab to complete a path as you type."},
    SettingHelp{"run", "export heights", "", control, worlds, "",
                "Saves the land's heights, the sediment's thickness, two pictures and the "
                "world's settings in a new folder in out/export.",
                "You can use these files in other programs."},
    SettingHelp{"run", "picture", "", control, worlds, "",
                "Saves a picture of the land as it was last seen, without the controls, in "
                "out/screenshots.",
                "",
                "F12"},
};

constexpr std::array keys = {
    KeyHelp{"Space", "play or pause"},
    KeyHelp{". (full stop)", "take one step"},
    KeyHelp{"+ and -", "play faster or slower"},
    KeyHelp{"V", "switch between 2D and 3D"},
    KeyHelp{"N", "turn the 3D view north"},
    KeyHelp{"Home", "show the whole map"},
    KeyHelp{"Ctrl+S", "save the world"},
    KeyHelp{"F12", "save a picture without the controls"},
    KeyHelp{"F1", "open or close the help"},
    KeyHelp{"F3", "show or hide the numbers"},
    KeyHelp{"H", "hide or show the controls"},
    KeyHelp{"Esc", "close one thing"},
    KeyHelp{"2D: drag, wheel", "move, zoom", true},
    KeyHelp{"3D: drag, right drag, wheel", "turn, move, zoom", true},
    KeyHelp{"click", "pin a spot and read its values", true},
};

// The letters, digits and underscores that text begins with.
std::string_view first_word(std::string_view text) {
    constexpr std::string_view of_a_key =
        "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_";
    return text.substr(0, text.find_first_not_of(of_a_key));
}

// What follows "[section] " at the start of text and the section, or two empty ones.
struct AfterSection {
    std::string_view section;
    std::string_view rest;
};
AfterSection after_section(std::string_view text) {
    if (!text.starts_with('[')) {
        return {};
    }
    const std::string_view section = first_word(text.substr(1));
    const std::string_view rest = text.substr(1 + section.size());
    return section.empty() || !rest.starts_with("] ") ? AfterSection{}
                                                      : AfterSection{section, rest.substr(2)};
}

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

std::string_view shown_name(const SettingHelp& entry) {
    return entry.name.empty() ? entry.key : entry.name;
}

std::string describe(const AllowedValues& allowed) {
    return std::visit(Describe{}, allowed);
}

std::span<const KeyHelp> key_help() {
    return keys;
}

std::string key_help_text() {
    std::size_t widest = 0;
    for (const KeyHelp& key : keys) {
        widest = std::max(widest, key.keys.size());
    }
    std::string text;
    for (const KeyHelp& key : keys) {
        text += "  " + std::string(key.keys) + std::string(widest - key.keys.size() + 2, ' ') +
                std::string(key.does) + "\n";
    }
    return text;
}

std::string with_names(std::string_view problem) {
    std::string named;
    std::string_view section;  // the last one named in the message so far
    while (!problem.empty()) {
        const AfterSection next = after_section(problem);
        const std::string_view text = next.section.empty() ? problem : next.rest;
        section = next.section.empty() ? section : next.section;
        const std::string_view word = first_word(text);
        const SettingHelp* entry = find_setting_help(section, word);
        const bool is_key = entry != nullptr && (!next.section.empty() || word.find('_') != std::string_view::npos);
        if (is_key) {
            named += shown_name(*entry);
            problem = text.substr(word.size());
            continue;
        }
        const std::size_t plain = std::max<std::size_t>(first_word(problem).size(), 1);
        named += problem.substr(0, plain);
        problem.remove_prefix(plain);
    }
    return named;
}

}  // namespace lm
