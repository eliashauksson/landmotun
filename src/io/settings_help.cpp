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
                "Takes one step while paused. \"step size\" sets how many years pass.",
                "",
                ". (full stop)"},
    SettingHelp{"run", "pace", "yr a second", control, running, "",
                "How many years pass on the map in a second while it plays.",
                "If the computer falls behind, the time display shows the pace it reaches.",
                "+ and -"},
    SettingHelp{"run", "step size", "yr", control, running, "",
                "Years per step. Shorter steps are more accurate. Longer steps let the world "
                "advance faster.",
                "Changes take effect from the next step, even during play. Yellow marks any step "
                "size other than the usual 1,000 yr."},
    SettingHelp{"time", "dt_yr", "years", positive, running, "first step size",
                "The starting \"step size\" in years on the bar at the bottom.",
                "Changes on the bar take effect from the next step, even during play."},
    SettingHelp{"run", "forcing", "", control, running, "uplift and rain",
                "Shows how fast the land rises and how much rain falls in the world on screen. "
                "Click to change either value.",
                "Changes take effect from the next step, even during play. Until then they appear "
                "in yellow. Saving skips pending changes. A new map drops them."},
    SettingHelp{"run", "help", "", control, running, "",
                "Search the keyboard shortcuts and explanations of every control and setting.",
                "",
                "F1"},
    SettingHelp{"run", "processes", "", control, running, "",
                "Opens 20 settings for how rivers, valley floors, hillsides, landslides and "
                "deltas shape the land.",
                "Changes take effect from the next step, even during play. Yellow marks a value "
                "that differs from the default."},

    SettingHelp{"view", "north up", "", control, looking, "",
                "Turns the 3D view to face north. You keep the same place, height and distance.",
                "The needle's red half points north. The 2D map always has north up.",
                "N"},
    SettingHelp{"view", "2D and 3D", "", control, looking, "",
                "Both views show the same place at the same size.",
                "Drag to move the 2D map or turn the 3D view. In 3D, drag with the right button "
                "to move. In both views the wheel zooms towards the mouse.",
                "V"},
    SettingHelp{"view", "fly", "", control, looking, "",
                "Click the land to choose where to start flying in a small plane. If the world "
                "is playing, it pauses and stays paused after the flight.",
                "You see the small plane from behind as you fly over land. Steer with keys only. "
                "The mouse does nothing. Tap for small changes. Press longer for bigger ones. A "
                "rolls left, D right. Hold for a full roll. The view tilts too. You keep turning "
                "the way you tilt until you roll back. W lowers the nose, S raises it. With "
                "speed, hold S to loop, or W to loop downwards. Q swings the nose left, E right. Let go to centre it. Up "
                "arrow adds motor power, down cuts it back. Nose, tilt, climb and power stay as "
                "set. Tilt past about 60° or fly too slowly and the nose drops. Dive to gain "
                "speed. Climb to slow down. Pull too hard with S when slow and you stall and "
                "drop. Let go of S to fly again. Esc ends the flight.",
                "F"},
    SettingHelp{"view", "planes", "", control, looking, "small plane or jet",
                "The plane for the next flight. The jet starts at 900 km/h, four times as fast as "
                "the small plane.",
                "Choose before you click the land, by a click on its picture. The keys are the same in both. The jet turns "
                "wider, so begin a turn or a climb early. It does not stall.",
                "1 and 2"},
    SettingHelp{"view", "whole map", "", control, looking, "",
                "Shows all of the map in the window. In 3D this also turns north up.",
                "",
                "Home"},
    SettingHelp{"run", "look", "", control, looking, "3D look",
                "Shows what is not to scale in 3D. Click to change heights, river width or detail "
                "between cells."},
    SettingHelp{"view", "vertical exaggeration", "times", control, looking, "heights",
                "Multiplies heights in the 3D picture by this number. Choose 1 for true scale.",
                "The world stays the same."},
    SettingHelp{"view", "look", "", control, looking, "river width",
                "In 3D, choose \"true\" for estimated river widths or \"wider from afar\" to see "
                "distant rivers. This changes only the picture.",
                "With \"true\", a river carrying 1 m³/s is 7.2 m wide. Width grows with the "
                "square root of water flow. Below about 1 m³/s the estimate goes beyond measured "
                "flows. Most rivers fade from sight at a distance. With \"wider from afar\", "
                "rivers look the same up close and up to 10 times wider at a distance. The "
                "thinnest lines are 1.5 to 3 pixels wide. No river appears wider than 3.6 cells."},
    SettingHelp{"view", "detail", "", control, looking, "detail between cells",
                "Adds made-up ground between cells in 3D, down to about 1 m. Turn it off to see "
                "only the cells and get the fastest play.",
                "The world uses one height per cell for hills, rivers, lakes and sediment. The "
                "app invents the smaller shapes to fit those heights. They look rougher on hard "
                "rock and smoother on sediment. The app uses none of them in its calculations. "
                "Where at least 1 km² drains into a river, the picture shows a flat valley floor "
                "at the river bed's height with a channel cut into it. The floor uses the world's "
                "floor width up to 10 cells. The river line stays fixed. The app invents the "
                "floor's slow shifts from side to side, the channel's curves and shape, the "
                "floor's edge, the walls above it and the gravel pattern. Shores follow the "
                "meeting of ground and water within half a cell of the world's lake and sea "
                "cells. The app makes this detail afresh for each picture, so pictures come less "
                "often near the ground. The pinned card always shows cell values."},
    SettingHelp{"view", "natural", "", control, looking, "",
                "Ground colours show height, from the lowest level the sea reaches. To start them "
                "at the lowest ground in 2D, hide \"sea and lakes\".",
                "In 3D, sediment gives bare rock a sandy colour. The full colour appears at 1 m "
                "of sediment. Pale gravel patches on valley floors reach full colour at 0.3 m of "
                "sediment. From afar or with \"detail between cells\" off, the whole floor takes "
                "on more colour as it widens. It reaches full colour at one cell wide."},
    SettingHelp{"view", "sediment", "", control, looking, "",
                "Sediment is loose material on solid rock. Purple means 1 cm or less and yellow "
                "means 100 m or more.",
                "Each step on the scale means ten times as much. Sea and lakes hide the colours "
                "where they are shown."},
    SettingHelp{"view", "hardness", "", control, looking, "rock hardness",
                "Yellow shows hard rock and purple shows soft rock at the top of the solid rock, "
                "even under sediment.",
                "As the ground wears away, deeper rock layers appear. This colour is unavailable "
                "if all rock is alike. Sea and lakes hide the colours wherever water is shown."},
    SettingHelp{"view", "uplift", "", control, looking, "",
                "How fast each cell moves. Purple sinks, light grey stays still and orange "
                "rises. The ends of the scale are the world's uplift rate.",
                "Worlds saved before uplift maps have no uplift colour. Sea and lakes hide "
                "the colours wherever you show water."},
    SettingHelp{"view", "area", "", control, looking, "drainage area",
                "How much land drains through each cell, from one cell (purple) to the largest "
                "area (yellow).",
                "Each step on the scale multiplies the area by the same number. The sea has no "
                "colour. Yellow already shows rivers, so the app leaves out river lines."},
    SettingHelp{"view", "rivers", "", control, looking, "",
                "Choose how much land must drain through a cell for a river to appear there. This "
                "changes only the picture.",
                "Below the slider you see how much water that area supplies with this world's "
                "rain. In 2D the app colours cells. In 3D it draws smooth lines downstream over "
                "dry ground, including streams leaving lakes. Rivers widen as they carry more "
                "water. Below about 1 m³/s the widths go beyond measured flows. River lines "
                "disappear over the sea and when you choose \"drainage area\"."},
    SettingHelp{"view", "sea and lakes", "", control, looking, "",
                "Switch them off in 2D to see the ground beneath. The 3D view always shows sea "
                "and lakes.",
                "Without them the colours of the heights start at the lowest ground instead of "
                "the lowest level the sea reaches."},
    SettingHelp{"view", "card", "", control, looking, "pinned card",
                "Click the land in 2D or 3D to pin a card showing that cell's values. Click "
                "another spot to move it.",
                "The values update as the world changes. Press Esc or click x on the card to "
                "close it. A ring without a red dot means a hill hides the spot."},
    SettingHelp{"view", "copy exact values", "", control, looking, "",
                "Copies all the cell's values with every digit so you can paste them into a "
                "document or a script."},
    SettingHelp{"view", "numbers", "", control, looking, "technical numbers",
                "Shows drawing speed, ground detail, time per step and picture, map size and the "
                "last three messages.",
                "The numbers disappear when space is tight.",
                "F3"},

    SettingHelp{"run", "reset", "", control, processes, "",
                "Sets this value back to its default. The button is there while the value "
                "differs from it.",
                "Counts from the next step, even during play."},
    SettingHelp{"run", "all defaults", "", control, processes, "",
                "Sets every value under Processes back to its default. The button is there while "
                "any of them differs.",
                "Counts from the next step, even during play. Uplift and rain, the step size and "
                "the settings of a new map stay as they are."},
    SettingHelp{"erosion", "k", "m^(1 - 2m) per year", non_negative, processes, "cut rock",
                "How easily a river cuts solid rock. Set both this and \"cut sediment\" to 0 to "
                "stop river erosion.",
                "This is k in the stream power law E = k * A^m * S^n. E is how fast the river "
                "cuts down, A is the area draining through the cell in m² and S is the slope. The "
                "unit is m^(1 - 2m) per year, which is 1/yr at m = 0.5. Rivers leave sea, outlet "
                "and lake cells intact. Counts from the next step."},
    SettingHelp{"erosion", "k_sediment", "m^(1 - 2m) per year",
                non_negative, processes, "cut sediment",
                "How easily a river cuts through loose material on the rock. Use a value above 0 "
                "if \"gravel shield\" is at least 0.01 m.",
                "Without a gravel shield, the river cuts through the cell's sediment at this rate "
                "before cutting rock, even within one step. With a shield it cuts both at once. "
                "\"gravel shield\" is 1 m by default. The unit is that of \"cut rock\". Counts "
                "from the next step."},
    SettingHelp{"erosion", "m", "", RealRange{0.0, false, 2.0}, processes, "power of drainage area",
                "How much faster a river cuts as more land drains through it. This is m in E = k "
                "* A^m * S^n.",
                "It also sets the unit of \"cut rock\". Counts from the next step."},
    SettingHelp{"erosion", "n", "", RealRange{0.5, false, 4.0}, processes, "power of slope",
                "How much faster a river cuts as the slope gets steeper. This is n in E = k * A^m "
                "* S^n.",
                "At exactly 1 the app uses a direct formula. For other values it repeats the "
                "calculation to find the answer. At n = 2 the erosion part of a step takes about "
                "4 times as long. Counts from the next step."},
    SettingHelp{"erosion", "g", "",
                RealRange{0.0, false, max_deposition_g}, processes, "drop load on rock",
                "How readily rivers leave sediment on bare rock. Set both this and \"drop load on "
                "sediment\" to 0 to stop rivers laying down sediment.",
                "The amount laid down per unit of time is (g / N) * Q. Here g is this setting. N "
                "counts upstream cells including this one. Q includes the net amount worn away "
                "there and what soil creep and landslides brought to rivers there per unit of "
                "time. Once slopes settle, they are (1 + g)^(1/n) times as steep, or less with a "
                "gravel shield on river beds. Each pass through the calculation takes time. The "
                "app refuses a step if the result still changes after 100 passes. This is more "
                "likely with a high value and a long step. Lakes keep sediment until they fill. "
                "Sediment reaching the sea builds deltas. Sediment reaching an outlet leaves the "
                "map. Counts from the next step."},
    SettingHelp{"erosion", "g_sediment", "",
                RealRange{0.0, false, max_deposition_g}, processes, "drop load on sediment",
                "How readily rivers leave sediment on ground with at least 1 m of sediment. On "
                "bare rock they use \"drop load on rock\".",
                "Between 0 and 1 m the app blends the two values in proportion to the sediment "
                "thickness at the start of the step. Set both to 0 to stop rivers laying down "
                "sediment. Counts from the next step."},
    SettingHelp{"erosion", "gravel_scale_m", "m",
                RealRange{0.0, false, max_gravel_scale_m}, processes, "gravel shield",
                "At this thickness of gravel, 1/e (37 %) of the river's cutting power reaches the "
                "rock. Below 0.01 m the shield is off.",
                "A river can keep a thin gravel layer while cutting rock beneath it. The default "
                "is 1 m, as in published tests. No measured value is known. Below 0.01 m, "
                "including 0, the river must clear all sediment before cutting rock. At 0.01 m or "
                "more, \"cut sediment\" must be above 0. Keep \"cut sediment\" at least as high "
                "as \"cut rock\" or the app may refuse a long step. The shield needs \"a river "
                "starts at\" above 0 and either \"drop load on rock\" or \"drop load on "
                "sediment\" above 0. Counts from the next step."},
    SettingHelp{"erosion", "channel_area_m2", "m^2", non_negative, processes, "a river starts at",
                "How much land must drain through a dry cell for it to count as a river. At 0, "
                "rivers, soil creep and landslides act on every dry cell.",
                "Above 0, rivers cut only river cells. Soil creep and landslides act only on the "
                "other dry cells, called hillside cells. Material they bring to a river travels "
                "downstream in the same step. Choose an area of several cells. Below one cell's "
                "area every dry cell counts as a river. Published values range from 0.01 to 5 km² "
                "(10,000 to 5 million m²). The default settings for erosion, hillsides and "
                "landslides were chosen at 0.05 km² (50,000 m²). Counts from the next step."},
    SettingHelp{"valley_floors", "soft_rate_per_yr", "1/yr",
                RealRange{0.0, false, max_floor_rate_per_yr}, processes, "wear soft walls",
                "How fast a river widens its valley floor by wearing away soft rock or thick "
                "sediment in the walls. Set to 0 to switch floors off.",
                "Multiply this rate by the area draining through the cell in m² to get the rock "
                "moved sideways in m² a year per metre of valley. Measured valleys give rates of "
                "1.2e-10 to 3.4e-10. The default of 7.0e-10 is higher. By default the sea falls "
                "for 80,000 years at a time. Rivers cut down faster then, narrowing floors. Rates "
                "in that range left too few wide floors. With one height per cell, the ground "
                "shows floors about two cells wide or wider. 2D shows only this ground. With "
                "\"detail between cells\" on, 3D draws even narrow floors. The pinned card shows "
                "stored width. Floors require river cells draining at least 1 km², \"a river "
                "starts at\" above 0, river erosion on and \"drop load on rock\" or \"drop load "
                "on sediment\" above 0. Both rates must be 0 to disable floors. In Processes, "
                "zeroing either sets both to 0. The app rejects settings files with only one at "
                "0. Counts from the next step."},
    SettingHelp{"valley_floors", "hard_rate_per_yr", "1/yr",
                RealRange{0.0, false, max_floor_rate_per_yr}, processes, "wear hard walls",
                "How fast a river wears away valley walls of hard rock with little or no "
                "sediment. Set to 0 to switch floors off.",
                "The default of 2.8e-10 falls within the measured range of 1.2e-10 to 3.4e-10. "
                "Both wall rates must be 0 to switch floors off. See \"wear soft walls\". Counts "
                "from the next step."},
    SettingHelp{"valley_floors", "belt_depths", "",
                RealRange{0.0, true, max_belt_depths}, processes, "widest, in river depths",
                "On open ground, where the river does not cut down, the floor can grow this many "
                "times as wide as the full river is deep, in any rock.",
                "A test in an artificial channel gave 321. The theory of river bends gives about "
                "500. This setting has no effect when \"wear soft walls\" and \"wear hard walls\" "
                "are both 0. Counts from the next step."},
    SettingHelp{"hillslope", "diffusivity_m2_per_yr", "m^2/yr",
                non_negative, processes, "soil creeps downhill",
                "How fast soil creeps downhill, which rounds hilltops and fills hollows. 0 "
                "switches it off.",
                "Soil moves in proportion to slope. This is called linear diffusion. Values "
                "around 0.001 to 0.01 are common on slopes with soil in temperate climates. The "
                "higher default includes small gullies and slides too small for the cells to "
                "show. Creep leaves sea, outlet and lake cells unchanged. Soil reaching the sea "
                "builds deltas and soil reaching a lake fills it. With a high value, long step "
                "and small cells, the app splits the step into shorter parts. This takes longer. "
                "The app refuses a step needing more than 1000 parts. Counts from the next step."},
    SettingHelp{"landslides", "sediment_slope", "",
                RealRange{0.0, false, max_landslide_slope}, processes, "steepest sediment",
                "The steepest slope sediment can hold. Divide the height difference between "
                "neighbouring cells by their distance. Set to 0 to stop all landslides.",
                "Steeper ground slides in the same step. The loose material moves downhill until "
                "the slope falls below this value. Counts from the next step."},
    SettingHelp{"landslides", "soft_rock_slope", "",
                RealRange{0.0, false, max_landslide_slope}, processes, "steepest soft rock",
                "The steepest slope bare soft rock can hold. If all rock is alike, this applies "
                "to all rock.",
                "The app raises any lower value to \"steepest sediment\". A slope measured across "
                "wide cells is gentler than the steep faces inside them. Counts from the next "
                "step."},
    SettingHelp{"landslides", "hard_rock_slope", "",
                RealRange{0.0, false, max_landslide_slope}, processes, "steepest hard rock",
                "The steepest slope bare hard rock can hold. Hard rock layers form cliffs if it "
                "is above \"steepest soft rock\".",
                "The app raises any lower value to \"steepest sediment\". Counts from the next "
                "step."},
    SettingHelp{"delta", "kept_share", "",
                RealRange{0.0, false, 1.0}, processes, "sediment that stays",
                "How much sediment stays at a river mouth to build a delta. The rest leaves "
                "the map as mud, but for what builds marshes where ground sinks.",
                "Real coasts keep a quarter to four fifths. Lower values keep the sea open "
                "longer. At the full share, deltas keep all the sediment they have room for. "
                "Where \"fastest sinking\" makes ground sink, some mud that would leave the map "
                "builds marshes that keep low land by the sea above water. At the full share, "
                "no mud is left for marshes. Counts from the next step."},
    SettingHelp{"delta", "topset_slope", "",
                RealRange{min_delta_slope, false, max_topset_slope}, processes, "slope of the top",
                "The slope of a delta's top, rising inland from the new shoreline.",
                "Sediment from rivers, soil creep and landslides builds a delta around each river "
                "mouth according to \"sediment that stays\". Sea cells filled above sea level "
                "become land next step. Sediment placed on an outlet edge leaves the map. So does "
                "any excess when the delta runs out of sea. Counts from the next step."},
    SettingHelp{"delta", "foreset_slope", "",
                RealRange{min_delta_slope, false, max_foreset_slope}, processes,
                "slope of the front",
                "The slope of a delta's front, falling from the shoreline to the sea floor.",
                "A smaller value spreads the same volume wider. Counts from the next step."},
    SettingHelp{"delta", "roughness", "",
                RealRange{0.0, false, max_delta_roughness}, processes, "unevenness",
                "How unevenly sediment settles on deltas. Uneven ground makes rivers wind across "
                "the new land. Set to 0 for smooth cones.",
                "Each sea cell gets a fixed shift in height of up to this many times the drop "
                "across one cell on the delta's top. Counts from the next step."},
    SettingHelp{"delta", "lake_topset_slope", "",
                RealRange{0.0, false, max_topset_slope}, processes, "slope in lakes",
                "Rivers build fans of sediment in lakes much like deltas in the sea. This sets "
                "the slope on top of each fan. At 0 lakes fill level.",
                "The front uses \"slope of the front\". Values below 1e-6 fill lakes level too. "
                "Fans need \"a river starts at\" above 0 and either \"drop load on rock\" or "
                "\"drop load on sediment\" above 0. Otherwise lakes fill level at any value. "
                "Counts from the next step."},

    SettingHelp{"run", "new map", "", control, new_map, "",
                "Opens a page to choose the size, land, rock and edges of a new map, with a "
                "picture of the land it starts with.",
                "The world on screen stays until you press Create."},
    SettingHelp{"terrain", "seed", "",
                IntegerRange{0, std::numeric_limits<std::int64_t>::max()}, new_map, "seed",
                "Picks the starting land for a new map. The same seed and settings give the same "
                "land."},
    SettingHelp{"run", "new seed", "", control, new_map, "",
                "Picks a random whole number from 1 to 999,999. You get different land with the "
                "same settings."},
    SettingHelp{"terrain", "octaves", "", IntegerRange{1, 32}, new_map, "layers of detail",
                "How many layers of detail shape the land on a new map. Each adds smaller hills "
                "and hollows than the one before.",
                "The app skips layers of detail with features less than 2 cells across. It still "
                "counts them when scaling all heights. The effect is small at a low \"layer "
                "strength ratio\" and large near 1."},
    SettingHelp{"run", "cells", "", control, new_map, "detail",
                "How many cells the longer side of the map has. The map keeps its shape.",
                "More cells show smaller valleys and take more time and memory."},
    SettingHelp{"map", "nx", "cells", cells, new_map, "cells west to east",
                "Cells from west to east. More of them over the same width make the cells "
                "smaller.",
                "Increase \"cells south to north\" in the same proportion to keep the same area. "
                "\"layers of detail\" limits how much finer detail can appear. More cells take "
                "more time and memory. For a new map."},
    SettingHelp{"map", "ny", "cells", cells, new_map, "cells south to north",
                "Cells from south to north. The map is this many cells tall.",
                "For a new map."},
    SettingHelp{"boundary", "west", "", edge, new_map, "west edge",
                "Choose \"water leaves\" to let water out. Dry cells on that edge never rise but "
                "can sink. Choose \"closed\" to let nothing cross.",
                "At least one edge must let water leave. These choices apply to new maps and "
                "saved worlds whose stored edges cannot be used. Play and Step keep the edges of "
                "the world on screen. In a config file \"water leaves\" is \"outlet\"."},
    SettingHelp{"boundary", "east", "", edge, new_map, "east edge",
                "Choose whether water leaves at the east edge. See \"west edge\"."},
    SettingHelp{"boundary", "south", "", edge, new_map, "south edge",
                "Choose whether water leaves at the south edge. See \"west edge\"."},
    SettingHelp{"boundary", "north", "", edge, new_map, "north edge",
                "Choose whether water leaves at the north edge. See \"west edge\"."},
    SettingHelp{"run", "more settings", "", control, new_map, "",
                "Shows or hides the other settings of a new map. They count either way."},
    SettingHelp{"run", "default values", "", control, new_map, "",
                "Sets everything on this page back to its default, the seed too. The settings "
                "under Processes stay as they are."},
    SettingHelp{"run", "create", "", control, new_map, "",
                "Makes a map with these settings and replaces the world on screen.",
                "The app asks first if the world on screen is unsaved. It keeps the settings "
                "under Processes."},
    SettingHelp{"run", "back", "", control, new_map, "",
                "Closes this page and keeps the world on screen.",
                "",
                "Esc"},
    SettingHelp{"terrain", "relief_m", "m", non_negative, new_map, "height of the land",
                "The land lies at most this far above or below sea level, and rarely comes near "
                "it. Set to 0 for flat land.",
                "With the default settings, heights usually reach about half this value in either "
                "direction. For a new map."},
    SettingHelp{"terrain", "base_wavelength_m", "m", positive, new_map, "size of the hills",
                "How wide the broadest hills and hollows are, those of the first layer of detail.",
                "Below 2 cells the app skips every layer of detail and the new map is flat."},
    SettingHelp{"map", "width_m", "m", positive, new_map, "map width",
                "The map's width from west to east. Divide by \"cells west to east\" to get the "
                "width of each square cell.",
                "From south to north the map is as many cells tall as \"cells south to north\" "
                "says. For a new map."},
    SettingHelp{"geology", "hard_fraction", "", RealRange{0.0, false, 1.0}, new_map, "hard rock",
                "The share of rock layers made of hard rock. At 0 all rock is alike and the other "
                "rock settings have no effect.",
                "For a new map."},
    SettingHelp{"uplift", "rate_m_per_yr", "m/yr", non_negative, new_map, "uplift",
                "How fast ground rises at full uplift when the world starts. Sinking "
                "follows this rate too. Change it later on the bar.",
                "The uplift map gives each cell a share of this rate, even at sea. Dry "
                "cells where water leaves the map never rise but can sink. A world saved "
                "in version 1 has no uplift rate. It uses the starting rate of the world "
                "you had open before it."},
    SettingHelp{"climate", "rain_m_per_yr", "m/yr", non_negative, new_map, "rain",
                "The depth of rain each year, the same everywhere. All of it runs off. This is "
                "the rain at the start. Change it later on the bar.",
                "A version 1 saved world has no rain value and uses the starting rain of the "
                "previous world."},
    SettingHelp{"terrain", "lacunarity", "", RealRange{1.0, true, {}}, new_map, "layer size ratio",
                "Divide the size of hills in one layer of detail by this number to get their size "
                "in the next layer.",
                "For a new map."},
    SettingHelp{"terrain", "gain", "", positive_up_to_one, new_map, "layer strength ratio",
                "Multiply the height added by one layer of detail by this number to get the "
                "height added by the next. Higher values give rougher land.",
                "For a new map."},
    SettingHelp{"geology", "layer_thickness_m", "m", positive, new_map, "rock layer thickness",
                "Each rock layer this thick can be hard or soft independently. Neighbouring "
                "layers of the same kind form a thicker band.",
                "For a new map."},
    SettingHelp{"geology", "hard_k_factor", "", positive_up_to_one, new_map, "hard rock erodes at",
                "How fast rivers cut hard rock as a share of \"cut rock\". At 0.1 they cut ten "
                "times more slowly. At 1 all rock is alike.",
                "Sediment is not changed. For a new map."},
    SettingHelp{"geology", "dip_deg", "degrees",
                RealRange{0.0, false, max_dip_deg}, new_map, "rock layers tilt by",
                "How steeply the rock layers tilt.",
                "Level rock layers often leave flat hilltops. Tilted layers form ridges with one "
                "gentle side. Steep layers form narrow bands. For a new map."},
    SettingHelp{"geology", "dip_direction_deg", "degrees",
                RealRange{0.0, false, 360.0}, new_map, "rock layers go down to",
                "The direction in which rock layers slope downhill. At 0 they slope north and at "
                "90 they slope east.",
                "For a new map."},
    SettingHelp{"geology", "fold_amplitude_m", "m", non_negative, new_map, "height of folds",
                "How far rock layers bend smoothly up and down in an irregular pattern. At 0 each "
                "layer stays in a flat plane.",
                "A bend reaches at most about 0.7 of this. For a new map."},
    SettingHelp{"geology", "fold_wavelength_m", "m", positive, new_map, "space between folds",
                "How far apart the folds in the rock are.",
                "For a new map."},
    SettingHelp{"sea", "fall_m", "m", non_negative, new_map, "sea falls by",
                "How far the sea falls before it rises again. At 0 m the sea stays at 0 m. You "
                "can set this only when making a new map.",
                "The sea falls, rises, stays high for a while and starts over. Heights are "
                "measured from its highest level, 0 m. During the ice ages of the last 800 000 "
                "years, the sea fell by about 120 m."},
    SettingHelp{"sea", "fall_yr", "years", positive, new_map, "the fall takes",
                "How many years the sea takes to fall. Set this only on a new map. It matters "
                "only if \"sea falls by\" is above 0 m.",
                "The sea falls at a steady pace."},
    SettingHelp{"sea", "rise_yr", "years", positive, new_map, "the rise takes",
                "How many years the sea takes to rise again. Set this only on a new map. It "
                "matters only if \"sea falls by\" is above 0 m.",
                "The sea rises at a steady pace."},
    SettingHelp{"sea", "high_yr", "years", non_negative, new_map, "high sea lasts",
                "How many years the sea stays high before it falls again. Set this only on a new "
                "map. It matters only if \"sea falls by\" is above 0 m.",
                "After each rise, the sea stays at 0 m for this long. Then it falls again."},
    SettingHelp{"uplift", "fade_inland_m", "m", non_negative, new_map, "full uplift inland",
                "How far inland from the starting coast the ground first rises at the full "
                "rate. Used only when \"fastest sinking\" is 0%.",
                "The starting coast fixes the uplift map. From this distance inland, cells "
                "get the full rate. Towards the sea their share falls evenly to 0 at \"no "
                "uplift at sea\" and stays 0 farther out. As the seabed rises by its "
                "share, the coast slowly moves outwards. If both distances are 0, land "
                "gets the full rate and sea gets 0. Changing \"Uplift\" on the bar keeps "
                "the same map."},
    SettingHelp{"uplift", "fade_offshore_m", "m", non_negative, new_map, "no uplift at sea",
                "How far out from the starting coast uplift falls to 0. Used only when "
                "\"fastest sinking\" is 0%. See \"full uplift inland\".",
                "A saved world keeps its uplift map. In older worlds saved without one, "
                "land rises at the full rate. Sea cells and cells where water leaves the "
                "map stay fixed."},
    SettingHelp{"uplift", "sinking_share", "", RealRange{0.0, false, 1.0}, new_map,
                "fastest sinking",
                "How fast the deepest ground sinks as a percentage of \"Uplift\". At 0% "
                "nothing sinks. Set this only on the New map page.",
                "Above 0%, low ground sinks and high ground rises. Some inland hollows don't "
                "sink: see \"smooth ground over\". The map uses the starting ground in place "
                "of \"full uplift inland\" and \"no uplift at sea\". At 50% with \"Uplift\" "
                "at 1 mm a year, the deepest ground sinks 0.5 mm a year."},
    SettingHelp{"uplift", "smoothing_m", "m", non_negative, new_map, "smooth ground over",
                "How wide an area to look at when deciding where ground rises or sinks. "
                "Used on new maps when \"fastest sinking\" is above 0%.",
                "The map smooths the starting ground over roughly this distance. Where the "
                "smoothed ground lies below sea level, it sinks. Inland hollows that start at "
                "or below sea level don't sink, so rivers can fill them. The pattern stays "
                "fixed as the world changes."},
    SettingHelp{"uplift", "full_rise_height_m", "m", positive, new_map, "full uplift from",
                "Smoothed ground this high above sea level or higher rises at the full "
                "rate. Used on new maps when \"fastest sinking\" is above 0%.",
                "Below this height the rate falls evenly to 0 at sea level."},
    SettingHelp{"uplift", "full_sinking_depth_m", "m", positive, new_map, "full sinking from",
                "Smoothed ground this far below sea level or deeper sinks fastest. Used on "
                "new maps when \"fastest sinking\" is above 0%.",
                "From this depth up to sea level, the sinking rate falls evenly to 0."},

    SettingHelp{"run", "worlds", "", control, worlds, "",
                "Shows the name of the saved world on screen or its seed until you save it.",
                "Click to open Worlds and pause play. You can save, open another world, make a "
                "new map or export files."},
    SettingHelp{"run", "save", "", control, worlds, "",
                "Saves the world on screen with a small picture under this name in out/worlds.",
                "If the name is taken, the app adds a number. Your existing files are safe.",
                "Ctrl+S"},
    SettingHelp{"run", "open", "", control, worlds, "",
                "Opens a saved world in place of the world on screen. The app asks first if the "
                "world on screen is unsaved.",
                "Press Tab to complete a path as you type."},
    SettingHelp{"run", "export heights", "", control, worlds, "",
                "Saves the land's heights, the sediment's thickness, two pictures and the world's "
                "settings in a new folder in out/export.",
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
    KeyHelp{"F", "fly: click the land to start"},
    KeyHelp{"1 and 2", "before a flight: small plane or jet"},
    KeyHelp{"Ctrl+S", "save the world"},
    KeyHelp{"F12", "save a picture without the controls"},
    KeyHelp{"F1", "open or close the help"},
    KeyHelp{"F3", "show or hide the numbers"},
    KeyHelp{"H", "hide or show the controls"},
    KeyHelp{"Esc", "close one item at a time"},
    KeyHelp{"2D: drag, wheel", "move, zoom", true},
    KeyHelp{"3D: drag, right drag, wheel", "turn, move, zoom", true},
    KeyHelp{"click", "pin a spot and read its values", true},
    KeyHelp{"in flight: A, D", "roll left or right", true},
    KeyHelp{"in flight: W, S", "push the nose down or pull it up", true},
    KeyHelp{"in flight: Q, E", "swing the nose left or right (rudder)", true},
    KeyHelp{"in flight: up, down arrow", "more or less motor power", true},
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

std::string config_key(std::string_view section, std::string_view key) {
    return std::string(section) + "." + std::string(key);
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
