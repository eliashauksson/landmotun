add_library(lm_core STATIC
    config.hpp
    field2d.hpp
    hash.cpp
    hash.hpp
    ledger.hpp
    math.cpp
    math.hpp
    parallel.cpp
    parallel.hpp
    rng.hpp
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

# The programs' operator new on huge pages (HUGE PAGES in the file). An object library
# that each program links itself. The builds with a sanitizer keep the sanitizer's.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT LM_SANITIZE AND NOT LM_TSAN)
    add_library(lm_huge_pages OBJECT huge_pages.cpp)
    target_link_libraries(lm_huge_pages PRIVATE lm_options)
endif()
