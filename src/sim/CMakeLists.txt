# lm_sim: the simulation processes (noise, terrain, depression filling and flow
# routing). Depends on lm_core only, never io, SDL or GL.
add_library(lm_sim STATIC
    depressions.cpp
    depressions.hpp
    flow.cpp
    flow.hpp
    hillshade.cpp
    hillshade.hpp
    neighbours.hpp
    noise.cpp
    noise.hpp
    terrain.cpp
    terrain.hpp
    world.cpp
    world.hpp)

target_link_libraries(lm_sim
    PUBLIC lm_core
    PRIVATE lm_options)
