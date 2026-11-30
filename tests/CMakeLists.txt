# Tests link only engine libraries (core, later sim and io), never SDL or GL.
add_executable(lm_tests
    test_field2d.cpp
    test_hash.cpp
    test_rng.cpp)
target_link_libraries(lm_tests PRIVATE lm_core lm_options Catch2::Catch2WithMain)

include(Catch)
catch_discover_tests(lm_tests)
