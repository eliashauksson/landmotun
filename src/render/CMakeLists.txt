# lm_render: OpenGL drawing code. Depends on lm_core, lm_sim, lm_detail and the glad
# loader, never SDL: the app creates the window and context and passes in the function
# lookup. lm_core, lm_sim, lm_io, lmcli and the tests never link this.
add_library(lm_render STATIC
    gl_context.cpp
    gl_context.hpp
    map_view.cpp
    map_view.hpp
    plane_view.cpp
    plane_view.hpp
    shader.cpp
    shader.hpp
    terrain_view.cpp
    terrain_view.hpp)

# lm_sim: the shader uses the CPU hillshade's sun direction. lm_detail: the 3D view's
# tiles below level 0.
target_link_libraries(lm_render
    PUBLIC lm_core lm_detail
    PRIVATE lm_sim lm_options lm_glad)
