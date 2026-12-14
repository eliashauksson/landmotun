cmake_minimum_required(VERSION 3.28)

project(landmotun
    VERSION 0.1.0
    DESCRIPTION "Terrain sandbox simulation"
    LANGUAGES C CXX) # C is for the generated GL loader in third_party/glad

if(NOT PROJECT_IS_TOP_LEVEL)
    message(FATAL_ERROR "landmotun is meant to be built as the top-level project")
endif()

# --- Language and output ----------------------------------------------------

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# All executables land in build/<preset>/bin.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

option(LM_SANITIZE "Build our targets with AddressSanitizer and UBSan" OFF)
option(LM_WERROR "Treat warnings in our own code as errors" OFF)
option(LM_TSAN "Build our targets with ThreadSanitizer (not with LM_SANITIZE)" OFF)
option(LM_BUILD_TESTS "Build the Catch2 test suite" ON)

# --- Shared option targets (linked PRIVATE to our own targets only) ---------

# Warnings plus floating-point reproducibility. Never put these in
# CMAKE_CXX_FLAGS: third-party code fetched later must not get them.
add_library(lm_warnings INTERFACE)
target_compile_options(lm_warnings INTERFACE
    -Wall -Wextra -Wpedantic -Wshadow -Wconversion
    # No fused multiply-add contraction: results must not depend on
    # whether the compiler chose to fuse a*b+c.
    -ffp-contract=off)
# On in the debug preset, which every step builds and tests. Off in release:
# GCC's optimiser adds flow-based warnings there that can be false alarms.
if(LM_WERROR)
    target_compile_options(lm_warnings INTERFACE -Werror)
endif()

if(LM_SANITIZE AND LM_TSAN)
    message(FATAL_ERROR "LM_SANITIZE and LM_TSAN cannot be combined")
endif()

add_library(lm_sanitize INTERFACE)
if(LM_TSAN)
    target_compile_options(lm_sanitize INTERFACE -fsanitize=thread -fno-omit-frame-pointer)
    target_link_options(lm_sanitize INTERFACE -fsanitize=thread)
endif()
if(LM_SANITIZE)
    # -fno-sanitize-recover makes UBSan findings fail the process instead of
    # printing a warning and exiting 0.
    set(lm_sanitize_flags
        -fsanitize=address,undefined
        -fno-sanitize-recover=undefined
        -fno-omit-frame-pointer)
    target_compile_options(lm_sanitize INTERFACE ${lm_sanitize_flags})
    target_link_options(lm_sanitize INTERFACE ${lm_sanitize_flags})
endif()

# Everything of ours links this one target.
add_library(lm_options INTERFACE)
target_link_libraries(lm_options INTERFACE lm_warnings lm_sanitize)

# --- Git version header ------------------------------------------------------

# Regenerated on every build so the hash never goes stale; configure_file only
# rewrites the header when its content changes, so a no-op build recompiles
# nothing.
find_package(Git QUIET)
set(LM_GENERATED_DIR "${CMAKE_BINARY_DIR}/generated")
add_custom_target(lm_git_version
    COMMAND "${CMAKE_COMMAND}"
        "-DGIT_EXECUTABLE=${GIT_EXECUTABLE}"
        "-DSOURCE_DIR=${PROJECT_SOURCE_DIR}"
        "-DINPUT=${PROJECT_SOURCE_DIR}/cmake/lm_git_version.h.in"
        "-DOUTPUT=${LM_GENERATED_DIR}/lm_git_version.h"
        "-DLM_VERSION=${PROJECT_VERSION}"
        -P "${PROJECT_SOURCE_DIR}/cmake/GitVersion.cmake"
    BYPRODUCTS "${LM_GENERATED_DIR}/lm_git_version.h"
    COMMENT "Checking git version"
    VERBATIM)

# --- Third-party libraries fetched at configure time -------------------------

include(FetchContent)

# Pinned release tarballs with checksums; see THIRD_PARTY.md.
# SYSTEM: their headers do not trigger our warning flags.

# SDL3, static. Only the app links it. SDL silently leaves out a video or
# audio backend whose development headers are missing.
set(SDL_SHARED OFF)
set(SDL_STATIC ON)
set(SDL_TEST_LIBRARY OFF)
set(SDL_TESTS OFF)
set(SDL_EXAMPLES OFF)
FetchContent_Declare(SDL3
    URL https://github.com/libsdl-org/SDL/archive/refs/tags/release-3.4.20.tar.gz
    URL_HASH SHA256=5cb56d4223a41283f3c2baf6f1263fba171692409ae405a50417a7c8e7e28deb
    SYSTEM)
FetchContent_MakeAvailable(SDL3)

# Dear ImGui has no CMake file; third_party/imgui builds it from these sources.
FetchContent_Declare(imgui
    URL https://github.com/ocornut/imgui/archive/refs/tags/v1.93.1.tar.gz
    URL_HASH SHA256=ab054563b427b32d3096a1bd975813d355aaabecfeb537f13cfda9d1dedfe2af)
FetchContent_MakeAvailable(imgui)

# --- Targets -----------------------------------------------------------------

add_subdirectory(third_party/stb)
add_subdirectory(third_party/glad)
add_subdirectory(third_party/imgui)
add_subdirectory(src/core)
add_subdirectory(src/sim)
add_subdirectory(src/detail)
add_subdirectory(src/io)
add_subdirectory(src/session)
add_subdirectory(src/render)
add_subdirectory(apps/lmcli)
add_subdirectory(apps/landmotun)

# --- Tests -------------------------------------------------------------------

if(LM_BUILD_TESTS)
    # Pinned release tarball with checksum; see THIRD_PARTY.md.
    # SYSTEM: Catch2's headers do not trigger our warning flags.
    FetchContent_Declare(Catch2
        URL https://github.com/catchorg/Catch2/archive/refs/tags/v3.16.1.tar.gz
        URL_HASH SHA256=d16bd1b8b2364918bd472cb216394acb93bde6784890df0d91bccfb3f28d777d
        SYSTEM)
    FetchContent_MakeAvailable(Catch2)
    list(APPEND CMAKE_MODULE_PATH "${catch2_SOURCE_DIR}/extras")

    enable_testing()
    add_subdirectory(tests)
endif()
