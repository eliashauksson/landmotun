# lm_sim: the simulation processes (noise, terrain and depression filling now;
# flow routing later). Depends on lm_core only, never io, SDL or GL.
add_library(lm_sim STATIC
    depressions.cpp
    depressions.hpp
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
