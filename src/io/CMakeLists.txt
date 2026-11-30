# lm_io: file formats (images now; config and snapshots later).
# Depends on lm_core and vendored stb only, never SDL or GL.
add_library(lm_io STATIC
    pgm16.cpp
    pgm16.hpp
    png.cpp
    png.hpp)

target_link_libraries(lm_io
    PUBLIC lm_core
    PRIVATE lm_options lm_stb)
