add_library(lm_core STATIC
    colour_scales.hpp
    config.hpp
    field2d.hpp
    flight.cpp
    flight.hpp
    hash.cpp
    hash.hpp
    kept_blocks.cpp
    kept_blocks.hpp
    ledger.hpp
    math.cpp
    math.hpp
    model.cpp
    model.hpp
    number_text.cpp
    number_text.hpp
    parallel.cpp
    parallel.hpp
    river_lines.cpp
    river_lines.hpp
    river_shape.cpp
    river_shape.hpp
    rng.hpp
    sea_level.cpp
    sea_level.hpp
    snapshot.hpp
    terrain_lod.cpp
    terrain_lod.hpp
    timer.hpp
    units.hpp
    version.cpp
    version.hpp
    view2d.cpp
    view2d.hpp
    view3d.cpp
    view3d.hpp)

# Include root is src/, so code writes #include "core/version.hpp".
target_include_directories(lm_core PUBLIC "${PROJECT_SOURCE_DIR}/src")

# The generated header is private: only version.cpp sees it, so a new commit
# recompiles one file.
target_include_directories(lm_core PRIVATE "${LM_GENERATED_DIR}")
add_dependencies(lm_core lm_git_version)

find_package(Threads REQUIRED)
target_link_libraries(lm_core
    PUBLIC Threads::Threads
    PRIVATE lm_options)

# The programs' operator new on huge pages (HUGE PAGES in the file). Each program links
# lm_huge_pages itself and so compiles the file. Empty on other systems and in the
# builds with a sanitizer, which keep their own.
add_library(lm_huge_pages INTERFACE)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT LM_SANITIZE AND NOT LM_TSAN)
    target_sources(lm_huge_pages INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/huge_pages.cpp")
    target_compile_definitions(lm_huge_pages INTERFACE LM_HUGE_PAGES=1)
endif()
