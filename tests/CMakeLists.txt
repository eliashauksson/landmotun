# Tests link only engine libraries (core, sim, io), never SDL or GL.
add_executable(lm_tests
    test_config.cpp
    test_depressions.cpp
    test_drainage.cpp
    test_evolution.cpp
    test_field2d.cpp
    test_flow.cpp
    test_hash.cpp
    test_hillshade.cpp
    test_ledger.cpp
    test_math.cpp
    test_noise.cpp
    test_pgm16.cpp
    test_png.cpp
    test_preview.cpp
    test_rng.cpp
    test_screenshot.cpp
    test_snapshot.cpp
    test_terrain.cpp
    test_timer.cpp
    test_toml_subset.cpp
    test_view2d.cpp
    test_view3d.cpp)
target_link_libraries(lm_tests PRIVATE lm_core lm_sim lm_io lm_options Catch2::Catch2WithMain)

# Scratch folder for tests that write files. Each test uses its own file
# names, so parallel ctest runs do not collide.
set(LM_TEST_TMP_DIR "${CMAKE_CURRENT_BINARY_DIR}/tmp")
file(MAKE_DIRECTORY "${LM_TEST_TMP_DIR}")
# LM_SOURCE_DIR lets a test load the shipped configs/.
target_compile_definitions(lm_tests PRIVATE
    LM_TEST_TMP_DIR="${LM_TEST_TMP_DIR}"
    LM_SOURCE_DIR="${PROJECT_SOURCE_DIR}")

include(Catch)
catch_discover_tests(lm_tests)
