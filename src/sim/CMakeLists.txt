# lm_sim: the simulation processes (noise, terrain, depression filling, flow
# routing, drainage, river erosion, the gravel on river beds, valley floors, river and
# hillside cells, rock layers, hillslope diffusion, landslides, deltas, marshes, and
# stepping through time).
# Depends on lm_core only, never io, SDL or GL.
add_library(lm_sim STATIC
    cell_loops.hpp
    channels.cpp
    channels.hpp
    commands.cpp
    commands.hpp
    deltas.cpp
    deltas.hpp
    depressions.cpp
    depressions.hpp
    diffusion.cpp
    diffusion.hpp
    drainage.cpp
    drainage.hpp
    erosion.cpp
    erosion.hpp
    evolution.cpp
    evolution.hpp
    fan.cpp
    fan.hpp
    fixed_cells.hpp
    floors.cpp
    floors.hpp
    floods.cpp
    floods.hpp
    flow.cpp
    flow.hpp
    flux_walk.hpp
    geology.cpp
    geology.hpp
    gravel.cpp
    gravel.hpp
    hillshade.cpp
    hillshade.hpp
    lakes.cpp
    lakes.hpp
    landslides.cpp
    landslides.hpp
    layers.hpp
    marshes.cpp
    marshes.hpp
    neighbours.hpp
    noise.cpp
    noise.hpp
    river_stack.cpp
    river_stack.hpp
    run.cpp
    slope_exponent.cpp
    slope_exponent.hpp
    step_checks.cpp
    step_checks.hpp
    terrain.cpp
    terrain.hpp
    uplift.cpp
    uplift.hpp
    walk_terms.hpp
    world.cpp
    world.hpp)

target_link_libraries(lm_sim
    PUBLIC lm_core
    PRIVATE lm_options)
