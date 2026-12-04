# Tests link only engine libraries (core, sim, io, session), never SDL or GL.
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
    test_settings_help.cpp
    test_sim_thread.cpp
    test_snapshot.cpp
    test_terrain.cpp
    test_timer.cpp
    test_toml_subset.cpp
    test_view2d.cpp
    test_view3d.cpp)
target_link_libraries(lm_tests PRIVATE
    lm_core lm_sim lm_io lm_session lm_options Catch2::Catch2WithMain)
# test_sim_thread compares the worker's run with one by lmcli.
add_dependencies(lm_tests lmcli)

# Scratch folder for tests that write files. Each test uses its own file
# names, so parallel ctest runs do not collide.
set(LM_TEST_TMP_DIR "${CMAKE_CURRENT_BINARY_DIR}/tmp")
file(MAKE_DIRECTORY "${LM_TEST_TMP_DIR}")
# LM_SOURCE_DIR lets a test load the shipped configs/.
target_compile_definitions(lm_tests PRIVATE
    LM_TEST_TMP_DIR="${LM_TEST_TMP_DIR}"
    LM_SOURCE_DIR="${PROJECT_SOURCE_DIR}"
    LM_LMCLI="$<TARGET_FILE:lmcli>")

include(Catch)
catch_discover_tests(lm_tests)

# --- Python second definitions -----------------------------------------------
# tools/python/check_routing.py and check_step.py are second implementations of
# the fill, routing and drainage, and of one erosion step, written from the
# header comments. They check snapshots that lmcli writes from
# configs/check-64.toml: the routing once, then one step at n = 1 (the direct
# formula), n = 2 (Newton) and n = 0.5 (where some cells bisect). The configs
# for each n are copies of check-64 with only the n line changed.
set(lm_python "${PROJECT_SOURCE_DIR}/tools/.venv/bin/python")
if(NOT EXISTS "${lm_python}")
    message(WARNING "No Python venv in tools/.venv, so the python tests will fail. "
        "To make one, see tools/python/requirements.txt.")
endif()
set(lm_py_tmp "${LM_TEST_TMP_DIR}/python")

set(check_config "${PROJECT_SOURCE_DIR}/configs/check-64.toml")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${check_config}")
file(READ "${check_config}" check_text)
if(NOT check_text MATCHES "\ndt_yr = ([0-9eE.+-]+)")
    message(FATAL_ERROR "${check_config} has no dt_yr line")
endif()
set(one_step_yr "${CMAKE_MATCH_1}")
string(REGEX MATCHALL "\nn = " n_lines "${check_text}")
list(LENGTH n_lines n_line_count)
if(NOT n_line_count EQUAL 1)
    message(FATAL_ERROR "${check_config} needs exactly one line starting 'n = '")
endif()

set(before "${lm_py_tmp}/before.lmsnap")
set(test "python: routing snapshot of check-64")
add_test(NAME "${test}"
    COMMAND lmcli route "${check_config}" --save "${before}" --routing)
set_tests_properties("${test}" PROPERTIES FIXTURES_SETUP lm_py_before)
set(test "python: check_routing.py on check-64")
add_test(NAME "${test}"
    COMMAND "${lm_python}" "${PROJECT_SOURCE_DIR}/tools/python/check_routing.py" "${before}")
set_tests_properties("${test}" PROPERTIES FIXTURES_REQUIRED lm_py_before)

foreach(n 1.0 2.0 0.5)
    string(REGEX REPLACE "\nn = [^\n]*" "\nn = ${n}" text "${check_text}")
    set(config "${lm_py_tmp}/check-64-n${n}.toml")
    file(WRITE "${config}" "${text}")
    set(after "${lm_py_tmp}/after-n${n}.lmsnap")

    set(test "python: one step of check-64 at n = ${n}")
    add_test(NAME "${test}"
        COMMAND lmcli run "${config}" --from "${before}" --years "${one_step_yr}" --save "${after}")
    set_tests_properties("${test}" PROPERTIES
        FIXTURES_REQUIRED lm_py_before
        FIXTURES_SETUP lm_py_after_n${n})

    # n = 0.5 is there to cross-check the bisection, so it fails if no cell bisects.
    set(expect "")
    if(n STREQUAL "0.5")
        set(expect --expect-bisection)
    endif()
    set(test "python: check_step.py at n = ${n}")
    add_test(NAME "${test}"
        COMMAND "${lm_python}" "${PROJECT_SOURCE_DIR}/tools/python/check_step.py" ${expect}
            "${before}" "${after}")
    set_tests_properties("${test}" PROPERTIES
        FIXTURES_REQUIRED "lm_py_before;lm_py_after_n${n}")
endforeach()
