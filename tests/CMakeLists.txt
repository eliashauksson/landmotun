# Tests link only engine libraries (core, sim, io, session), never SDL or GL.
add_executable(lm_tests
    test_config.cpp
    test_depressions.cpp
    test_diffusion.cpp
    test_drainage.cpp
    test_evolution.cpp
    test_field2d.cpp
    test_flow.cpp
    test_hash.cpp
    test_hillshade.cpp
    test_ledger.cpp
    test_math.cpp
    test_noise.cpp
    test_parallel.cpp
    test_pgm16.cpp
    test_png.cpp
    test_preview.cpp
    test_rng.cpp
    test_screenshot.cpp
    test_settings_help.cpp
    test_shader_copies.cpp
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
# configs/check-64.toml: the routing of the generated map and of a run, then one step at n = 1 (the direct
# formula), n = 2 (Newton) and n = 0.5 (where some cells bisect), and one at a
# diffusivity large enough to need several diffusion substeps. The config of
# each step is a copy of check-64 with only one line changed.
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
set(before "${lm_py_tmp}/before.lmsnap")
set(test "python: routing snapshot of check-64")
add_test(NAME "${test}"
    COMMAND lmcli route "${check_config}" --save "${before}" --routing)
set_tests_properties("${test}" PROPERTIES FIXTURES_SETUP lm_py_before)
set(test "python: check_routing.py on check-64")
add_test(NAME "${test}"
    COMMAND "${lm_python}" "${PROJECT_SOURCE_DIR}/tools/python/check_routing.py" "${before}")
set_tests_properties("${test}" PROPERTIES FIXTURES_REQUIRED lm_py_before)

# A copy of check-64 with the line of `key` changed to `value`; its path is put in
# the variable named by `out`.
function(write_check_variant key value out)
    string(REGEX MATCHALL "\n${key} = " key_lines "${check_text}")
    list(LENGTH key_lines key_line_count)
    if(NOT key_line_count EQUAL 1)
        message(FATAL_ERROR "${check_config} needs exactly one line starting '${key} = '")
    endif()
    string(REGEX REPLACE "\n${key} = [^\n]*" "\n${key} = ${value}" text "${check_text}")
    set(config "${lm_py_tmp}/check-64-${key}-${value}.toml")
    file(WRITE "${config}" "${text}")
    set(${out} "${config}" PARENT_SCOPE)
endfunction()

# One step of check-64 with the line of `key` changed to `value`, then
# check_step.py on it, with any further arguments of the function.
function(add_step_check key value)
    write_check_variant(${key} ${value} config)
    set(after "${lm_py_tmp}/after-${key}-${value}.lmsnap")

    set(test "python: one step of check-64 at ${key} = ${value}")
    add_test(NAME "${test}"
        COMMAND lmcli run "${config}" --from "${before}" --years "${one_step_yr}" --save "${after}")
    set_tests_properties("${test}" PROPERTIES
        FIXTURES_REQUIRED lm_py_before
        FIXTURES_SETUP lm_py_after_${key}_${value})

    set(test "python: check_step.py at ${key} = ${value}")
    add_test(NAME "${test}"
        COMMAND "${lm_python}" "${PROJECT_SOURCE_DIR}/tools/python/check_step.py" ${ARGN}
            "${before}" "${after}")
    set_tests_properties("${test}" PROPERTIES
        FIXTURES_REQUIRED "lm_py_before;lm_py_after_${key}_${value}")
endfunction()

# The routing of a run's saved ground, with a rain the run's config text does not
# hold: the world comes from `before` (check-64's rain) and is run on with a config
# of 2.5 m/yr, which only the snapshot's rain scalar overrules.
if(check_text MATCHES "\nrain_m_per_yr = 2\\.5")
    message(FATAL_ERROR "${check_config} must not have its rain at 2.5 m/yr")
endif()
write_check_variant(rain_m_per_yr 2.5 rain_config)
set(ran "${lm_py_tmp}/ran.lmsnap")
set(test "python: a run of check-64 with routing")
add_test(NAME "${test}"
    COMMAND lmcli run "${rain_config}" --from "${before}" --years 10000 --save "${ran}" --routing)
set_tests_properties("${test}" PROPERTIES
    FIXTURES_REQUIRED lm_py_before
    FIXTURES_SETUP lm_py_ran)
set(test "python: check_routing.py on a run of check-64")
add_test(NAME "${test}"
    COMMAND "${lm_python}" "${PROJECT_SOURCE_DIR}/tools/python/check_routing.py" "${ran}")
set_tests_properties("${test}" PROPERTIES FIXTURES_REQUIRED lm_py_ran)

add_step_check(n 1.0)
add_step_check(n 2.0)
# n = 0.5 is there to cross-check the bisection, so it fails if no cell bisects.
add_step_check(n 0.5 --expect-bisection)
add_step_check(diffusivity_m2_per_yr 500.0 --expect-substeps)
