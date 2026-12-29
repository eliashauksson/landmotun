# lm_io: file formats (images, screenshots, config and snapshots).
# Depends on lm_core and vendored stb only, never SDL or GL.
add_library(lm_io STATIC
    config.cpp
    config.hpp
    heights.cpp
    heights.hpp
    model_file.cpp
    model_file.hpp
    path_complete.cpp
    path_complete.hpp
    pgm16.cpp
    pgm16.hpp
    png.cpp
    png.hpp
    preview.cpp
    preview.hpp
    screenshot.cpp
    screenshot.hpp
    settings_help.cpp
    settings_help.hpp
    snapshot.cpp
    snapshot.hpp
    stored_config.cpp
    toml_subset.cpp
    toml_subset.hpp
    toml_write.cpp
    toml_write.hpp)

target_link_libraries(lm_io
    PUBLIC lm_core
    PRIVATE lm_options lm_stb)
