# lm_sim: the simulation processes (noise now; terrain, boundaries and routing
# later). Depends on lm_core only, never io, SDL or GL.
add_library(lm_sim STATIC
    noise.cpp
    noise.hpp)

target_link_libraries(lm_sim
    PUBLIC lm_core
    PRIVATE lm_options)
