# lm_session: a running map and the worker thread that steps it, for the app.
# Depends on lm_core, lm_sim, lm_detail (a picture's tiles) and lm_io, never SDL or GL,
# so the tests use it.
find_package(Threads REQUIRED)

add_library(lm_session STATIC
    cell_card.cpp
    cell_card.hpp
    failure.hpp
    legend.cpp
    legend.hpp
    map_data.cpp
    map_data.hpp
    map_preview.cpp
    map_preview.hpp
    messages.cpp
    messages.hpp
    new_map_settings.cpp
    new_map_settings.hpp
    number_settings.cpp
    number_settings.hpp
    pace.cpp
    pace.hpp
    process_settings.cpp
    process_settings.hpp
    sea_text.cpp
    sea_text.hpp
    sim_thread.cpp
    sim_thread.hpp
    world_files.cpp
    world_files.hpp)

target_link_libraries(lm_session
    PUBLIC lm_core lm_sim lm_detail Threads::Threads
    PRIVATE lm_io lm_options)
