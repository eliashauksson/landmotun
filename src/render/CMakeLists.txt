# lm_render: OpenGL drawing code. Depends on lm_core and the glad loader,
# never SDL: the app creates the window and context and passes in the function
# lookup. lm_core, lm_sim, lm_io, lmcli and the tests never link this.
add_library(lm_render STATIC
    gl_context.cpp
    gl_context.hpp)

target_link_libraries(lm_render
    PUBLIC lm_core
    PRIVATE lm_options lm_glad)
