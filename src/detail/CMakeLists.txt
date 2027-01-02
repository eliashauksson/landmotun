# lm_detail: the ground finer than a cell, made up from a world (M4d), and the arrays that the
# graphics card gets of a map. Depends on
# lm_core and lm_sim, never io, SDL or GL. Outside the stable interface
# (docs/engine-api.md).
add_library(lm_detail STATIC
    channels.cpp
    channels.hpp
    flow_base.cpp
    flow_base.hpp
    ground.cpp
    ground.hpp
    map_texels.cpp
    map_texels.hpp
    near_lists.hpp
    source.cpp
    source.hpp
    tile.cpp
    tile.hpp
    tile_cache.cpp
    tile_cache.hpp
    tile_texels.cpp
    tile_texels.hpp)

target_link_libraries(lm_detail
    PUBLIC lm_core lm_sim
    PRIVATE lm_options)
