# lm_sim: the simulation processes (noise and terrain now; boundaries and
# routing later). Depends on lm_core only, never io, SDL or GL.
add_library(lm_sim STATIC
    hillshade.cpp
    hillshade.hpp
    noise.cpp
    noise.hpp
    terrain.cpp
    terrain.hpp
    world.cpp
    world.hpp)

target_link_libraries(lm_sim
    PUBLIC lm_core
    PRIVATE lm_options)
