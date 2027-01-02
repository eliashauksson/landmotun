# Tests link only engine libraries (core, sim, detail, io, session), never SDL or GL.
add_executable(lm_tests
    test_cell_card.cpp
    test_cell_loops.cpp
    test_channels.cpp
    test_colour_scales.cpp
    test_config.cpp
    test_deltas.cpp
    test_deposition.cpp
    test_river_stack.cpp
    test_materials.cpp
    test_lakes.cpp
    test_depressions.cpp
    test_detail.cpp
    test_detail_cache.cpp
    test_detail_channels.cpp
    test_detail_floors.cpp
    test_detail_shores.cpp
    test_detail_tile.cpp
    test_tile_texels.cpp
    test_diffusion.cpp
    test_drainage.cpp
    test_evolution.cpp
    test_field2d.cpp
    test_flight.cpp
    test_floors.cpp
    test_flow.cpp
    test_landslides.cpp
    test_geology.cpp
    test_gravel.cpp
    test_hash.cpp
    test_heights.cpp
    test_huge_pages.cpp
    test_kept_blocks.cpp
    test_hillshade.cpp
    test_ledger.cpp
    test_legend.cpp
    test_map_preview.cpp
    test_map_texels.cpp
    test_marshes.cpp
    test_math.cpp
    test_messages.cpp
    test_model.cpp
    test_model_file.cpp
    test_new_map_settings.cpp
    test_noise.cpp
    test_number_text.cpp
    test_pace.cpp
    test_parallel.cpp
    test_path_complete.cpp
    test_pgm16.cpp
    test_png.cpp
    test_preview.cpp
    test_process_settings.cpp
    test_rng.cpp
    test_screenshot.cpp
    test_sea_level.cpp
    test_sea_text.cpp
    test_settings_help.cpp
    test_shader_copies.cpp
    test_python_copies.cpp
    test_sim_thread.cpp
    test_snapshot.cpp
    test_terrain.cpp
    test_terrain_lod.cpp
    test_timer.cpp
    test_uplift.cpp
    test_toml_subset.cpp
    test_view2d.cpp
    test_view3d.cpp
    test_world_files.cpp)
target_link_libraries(lm_tests PRIVATE
    lm_core lm_sim lm_detail lm_io lm_session lm_huge_pages lm_options
    Catch2::Catch2WithMain)
# With the address sanitizer and -O1, GCC 13 warns "may be used uninitialized"
# inside its own <regex>, which these files use.
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    set_source_files_properties(test_python_copies.cpp test_shader_copies.cpp PROPERTIES
        COMPILE_OPTIONS -Wno-maybe-uninitialized)
endif()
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
# the fill, routing and drainage, and of one step, written from the
# header comments. They check snapshots that lmcli writes from
# configs/check-64.toml: the routing of the generated map and of a run, then one step at n = 1 (the direct
# formula), n = 2 (Newton) and n = 0.5 (where some cells bisect), one at a
# diffusivity large enough to need several diffusion substeps, and steps with
# deposition, from the generated map and from ground with sediment. The configs
# are copies of check-64 with one or two lines changed.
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

# check-64's own heights, given back with --heights, must give the same file.
set(heights "${lm_py_tmp}/check-64.f64")
set(from_heights "${lm_py_tmp}/from-heights.lmsnap")
set(test "python: heights file of check-64")
add_test(NAME "${test}"
    COMMAND "${lm_python}" "${PROJECT_SOURCE_DIR}/tools/python/snapshot_heights.py"
        "${before}" "${heights}")
set_tests_properties("${test}" PROPERTIES
    FIXTURES_REQUIRED lm_py_before FIXTURES_SETUP lm_py_heights)
set(test "python: routing snapshot of check-64 from its heights file")
add_test(NAME "${test}"
    COMMAND lmcli route "${check_config}" --heights "${heights}"
        --save "${from_heights}" --routing)
set_tests_properties("${test}" PROPERTIES
    FIXTURES_REQUIRED lm_py_heights FIXTURES_SETUP lm_py_from_heights)
set(test "route --heights gives the snapshot of the generated map")
add_test(NAME "${test}"
    COMMAND "${CMAKE_COMMAND}" -E compare_files "${before}" "${from_heights}")
set_tests_properties("${test}" PROPERTIES FIXTURES_REQUIRED "lm_py_before;lm_py_from_heights")

# A copy of check-64 with the line of `key` changed to `value`; its path is put in
# the variable named by `out`. A further argument names a config to copy instead. File
# names hold at most 255 characters, so a long one is a hash of what it would be.
function(write_check_variant key value out)
    set(base "${check_config}")
    if(ARGC GREATER 3)
        set(base "${ARGV3}")
    endif()
    file(READ "${base}" base_text)
    string(REGEX MATCHALL "\n${key} = " key_lines "${base_text}")
    list(LENGTH key_lines key_line_count)
    if(NOT key_line_count EQUAL 1)
        message(FATAL_ERROR "${base} needs exactly one line starting '${key} = '")
    endif()
    string(REGEX REPLACE "\n${key} = [^\n]*" "\n${key} = ${value}" text "${base_text}")
    get_filename_component(stem "${base}" NAME)
    string(REPLACE ".toml" "" stem "${stem}")
    string(APPEND stem "-${key}-${value}")
    string(LENGTH "${stem}" stem_length)
    if(stem_length GREATER 200)
        string(SHA1 stem_hash "${stem}")
        set(stem "check-64-${stem_hash}")
    endif()
    set(config "${lm_py_tmp}/${stem}.toml")
    file(WRITE "${config}" "${text}")
    set(${out} "${config}" PARENT_SCOPE)
endfunction()

# One step of `config` from the snapshot `start`, which the tests of the fixture
# `start_fixture` make, then check_step.py on it, with any further arguments.
function(add_step_check_from name config start start_fixture)
    set(after "${lm_py_tmp}/after-${name}.lmsnap")
    string(MAKE_C_IDENTIFIER "lm_py_after_${name}" fixture)

    set(test "python: one step of check-64 at ${name}")
    add_test(NAME "${test}"
        COMMAND lmcli run "${config}" --from "${start}" --years "${one_step_yr}" --save "${after}")
    set_tests_properties("${test}" PROPERTIES
        FIXTURES_REQUIRED ${start_fixture}
        FIXTURES_SETUP ${fixture})

    set(test "python: check_step.py at ${name}")
    add_test(NAME "${test}"
        COMMAND "${lm_python}" "${PROJECT_SOURCE_DIR}/tools/python/check_step.py" ${ARGN}
            "${start}" "${after}")
    set_tests_properties("${test}" PROPERTIES
        FIXTURES_REQUIRED "${start_fixture};${fixture}")
endfunction()

# One step of a copy of check-64 with the line of `key` changed to `value`.
function(add_step_check key value)
    write_check_variant(${key} ${value} config)
    add_step_check_from("${key} = ${value}" "${config}" "${before}" lm_py_before ${ARGN})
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

# Lakes (S30): the default map has lakes that take river flux, creep and fill, and
# the flags fail the check if none does. No lake of seed 1 spills straight into an
# outlet cell, which keeps its level while uplift raises the lake bed; seed 3 has some.
# Deltas (S32): the same step has sources, an edge floor raised and sea
# cells that end above sea level.
add_step_check(n 1.0 --expect-lake-river --expect-lake-creep --expect-full-lake
    --expect-sea-uplift --expect-lake-rise --expect-delta --expect-delta-land
    --expect-delta-floor)
# Rough deltas (S41b): check-64 has roughness 0, so the same step again at 3.
add_step_check(roughness 3.0 --expect-delta --expect-delta-land --expect-delta-floor)
write_check_variant(seed 3 seed_config)
set(seed_before "${lm_py_tmp}/before-seed-3.lmsnap")
set(test "python: routing snapshot of check-64 at seed = 3")
add_test(NAME "${test}"
    COMMAND lmcli route "${seed_config}" --save "${seed_before}" --routing)
set_tests_properties("${test}" PROPERTIES FIXTURES_SETUP lm_py_before_seed_3)
add_step_check_from("seed = 3" "${seed_config}" "${seed_before}" lm_py_before_seed_3
    --expect-lake-river --expect-full-lake --expect-base-exit-lake)
add_step_check(n 2.0)
# The uplift map (S31): check-64's own map fades over a few cells (the cases above
# use it); this one has none, so that land rises at the rate and sea not at all.
write_check_variant(fade_inland_m 0 fade_inland_config)
write_check_variant(fade_offshore_m 0 no_fade_config "${fade_inland_config}")
set(no_fade_before "${lm_py_tmp}/before-no-fade.lmsnap")
set(test "python: routing snapshot of check-64 without a fade")
add_test(NAME "${test}"
    COMMAND lmcli route "${no_fade_config}" --save "${no_fade_before}" --routing)
set_tests_properties("${test}" PROPERTIES FIXTURES_SETUP lm_py_before_no_fade)
add_step_check_from("no fade" "${no_fade_config}" "${no_fade_before}" lm_py_before_no_fade
    --expect-lake-river)
# A run of `config` from `start`, which start_fixture makes, to ${name}.lmsnap (fixture lm_py_${name}).
function(add_check_run name config start start_fixture)
    set(test "python: a run of check-64 with ${name}")
    add_test(NAME "${test}"
        COMMAND lmcli run "${config}" --from "${start}" --years 20000
            --save "${lm_py_tmp}/${name}.lmsnap")
    set_tests_properties("${test}" PROPERTIES
        FIXTURES_REQUIRED ${start_fixture} FIXTURES_SETUP "lm_py_${name}")
endfunction()
# Ground that sinks (S61): THE BROAD PATTERN (sim/uplift.hpp) of check-64, of a map that is not
# square, and with a smoothing longer than the map, against its second version, the first with
# hollows inland that would sink but for THE HOLLOWS. Then a step
# from the first, whose map lets dry outlet cells sink, and one after 20 kyr; and one on
# ground where a lake spills onto such a cell, which check-64 has not.
write_check_variant(sinking_share 0.5 sinking_config)
write_check_variant(ny 40 sinking_oblong_config "${sinking_config}")
write_check_variant(seed 6 sinking_seed_config "${sinking_config}")
write_check_variant(smoothing_m 100000.0 sinking_smooth_config "${sinking_seed_config}")
# Smoothed in blocks of 3 and of 4 cells (THE BLOCK): 360 and 480 cells are 120 of those.
write_check_variant(nx 360 sinking_wide_config "${sinking_smooth_config}")
write_check_variant(ny 30 sinking_blocks_config "${sinking_wide_config}")
write_check_variant(nx 480 sinking_wider_config "${sinking_smooth_config}")
write_check_variant(ny 40 sinking_even_blocks_config "${sinking_wider_config}")
function(add_uplift_map_check name config snapshot fixture)
    set(test "python: routing snapshot of ${name}")
    add_test(NAME "${test}"
        COMMAND lmcli route "${config}" --save "${snapshot}" --routing)
    set_tests_properties("${test}" PROPERTIES FIXTURES_SETUP ${fixture})
    set(test "python: check_uplift_map.py on ${name}")
    add_test(NAME "${test}"
        COMMAND "${lm_python}" "${PROJECT_SOURCE_DIR}/tools/python/check_uplift_map.py"
            "${snapshot}" ${ARGN})
    set_tests_properties("${test}" PROPERTIES FIXTURES_REQUIRED ${fixture})
endfunction()
set(sinking_before "${lm_py_tmp}/before-sinking.lmsnap")
add_uplift_map_check("sinking ground" "${sinking_config}" "${sinking_before}"
    lm_py_before_sinking --expect-hollow)
add_uplift_map_check("sinking ground, ny = 40" "${sinking_oblong_config}"
    "${lm_py_tmp}/before-sinking-oblong.lmsnap" lm_py_before_sinking_oblong)
add_uplift_map_check("sinking ground, a long smoothing" "${sinking_smooth_config}"
    "${lm_py_tmp}/before-sinking-smooth.lmsnap" lm_py_before_sinking_smooth)
add_uplift_map_check("sinking ground, smoothed in blocks" "${sinking_blocks_config}"
    "${lm_py_tmp}/before-sinking-blocks.lmsnap" lm_py_before_sinking_blocks --expect-blocks)
add_uplift_map_check("sinking ground, smoothed in even blocks" "${sinking_even_blocks_config}"
    "${lm_py_tmp}/before-sinking-even-blocks.lmsnap" lm_py_before_sinking_even_blocks
    --expect-blocks --expect-hollow)
add_step_check_from("sinking ground" "${sinking_config}" "${sinking_before}"
    lm_py_before_sinking --expect-sinking-outlet)
add_check_run(sinking "${sinking_config}" "${sinking_before}" lm_py_before_sinking)
add_step_check_from("sinking ground after 20 kyr" "${sinking_config}"
    "${lm_py_tmp}/sinking.lmsnap" lm_py_sinking --expect-sinking-outlet)
# Marshes (S63a, sim/marshes.hpp) from that run, whose sea kept all: then it lets half go.
write_check_variant(kept_share 0.5 marsh_config "${sinking_config}")
add_step_check_from("marshes" "${marsh_config}" "${lm_py_tmp}/sinking.lmsnap" lm_py_sinking
    --expect-marsh)
# With rock layers, whose offsets rise where their ground sinks.
write_check_variant(hard_fraction 0.5 sinking_layered_config "${sinking_config}")
set(sinking_layered_before "${lm_py_tmp}/before-sinking-layered.lmsnap")
set(test "python: routing snapshot of sinking ground with rock layers")
add_test(NAME "${test}"
    COMMAND lmcli route "${sinking_layered_config}" --save "${sinking_layered_before}" --routing)
set_tests_properties("${test}" PROPERTIES FIXTURES_SETUP lm_py_before_sinking_layered)
add_check_run(sinking-layered "${sinking_layered_config}" "${sinking_layered_before}"
    lm_py_before_sinking_layered)
add_step_check_from("sinking ground with rock layers" "${sinking_layered_config}"
    "${lm_py_tmp}/sinking-layered.lmsnap" lm_py_sinking-layered --expect-sinking-outlet
    --expect-hard-rock --expect-soft-rock)
write_check_variant(g 1.0 sinking_bedrock_g_config "${sinking_config}")
write_check_variant(g_sediment 1.0 sinking_deposit_config "${sinking_bedrock_g_config}")
set(sinking_edge "${lm_py_tmp}/sinking-edge.f64")
set(sinking_edge_before "${lm_py_tmp}/sinking-edge.lmsnap")
set(test "python: heights file of a lake at a sinking edge")
add_test(NAME "${test}"
    COMMAND "${lm_python}" "${PROJECT_SOURCE_DIR}/tools/python/sinking_edge.py"
        "${sinking_edge}")
set_tests_properties("${test}" PROPERTIES FIXTURES_SETUP lm_py_sinking_edge_heights)
set(test "python: routing snapshot of a lake at a sinking edge")
add_test(NAME "${test}"
    COMMAND lmcli route "${sinking_deposit_config}" --heights "${sinking_edge}"
        --save "${sinking_edge_before}" --routing)
set_tests_properties("${test}" PROPERTIES
    FIXTURES_REQUIRED lm_py_sinking_edge_heights FIXTURES_SETUP lm_py_sinking_edge)
add_step_check_from("a lake at a sinking edge" "${sinking_deposit_config}"
    "${sinking_edge_before}" lm_py_sinking_edge --expect-sinking-outlet
    --expect-sinking-exit)
# n = 0.5 is there to cross-check the bisection, so it fails if no cell bisects. Its
# step also has fans that outlet cells keep from spreading on (S32).
add_step_check(n 0.5 --expect-bisection --expect-delta-edge --expect-delta-floor
    --expect-delta-shut-in)
# The share that the sea keeps (AF3): check-64 keeps all. Then with fans that have no
# sea left to spread to, which check-64 has in a step at n = 0.5 (as above, at a share
# of 1), on a rough surface.
add_step_check(kept_share 0.5 --expect-delta --expect-delta-land --expect-delta-floor)
write_check_variant(n 0.5 half_config)
write_check_variant(roughness 3.0 rough_half_config "${half_config}")
write_check_variant(kept_share 0.75 shut_in_config "${rough_half_config}")
add_step_check_from("a share and fans shut in" "${shut_in_config}" "${before}" lm_py_before
    --expect-delta-shut-in --expect-delta-floor)
add_step_check(diffusivity_m2_per_yr 500.0 --expect-substeps)
# Deposition: a first step, with enough passes to count, and one from a run at
# g = 1, which starts on sediment, so that rivers also cut through it into rock;
# then the same ground at n = 0.5, where F and G differ.
foreach(g_value 10.0 2.0 1.0)  # 1.0 last: the runs below use its config
    # At the largest g some loads swing nearly as far back in every pass.
    set(swings --expect-swing)
    if(g_value EQUAL 10)
        list(APPEND swings --expect-swing-limit)
    endif()
    write_check_variant(g ${g_value} rock_g_config)
    write_check_variant(g_sediment ${g_value} deposit_config "${rock_g_config}")
    add_step_check_from("g = ${g_value}" "${deposit_config}" "${before}" lm_py_before
        --expect-deposits ${swings})
endforeach()
# River trees of more than 8192 cells, which the erosion cuts into tasks (sim/river_stack.hpp).
write_check_variant(nx 200 large_nx_config "${deposit_config}")
write_check_variant(ny 180 large_ny_config "${large_nx_config}")
write_check_variant(east "\"closed\"" large_east_config "${large_ny_config}")
write_check_variant(south "\"closed\"" large_tree_config "${large_east_config}")
set(large_before "${lm_py_tmp}/before-large-tree.lmsnap")
set(test "python: routing snapshot of large river trees")
add_test(NAME "${test}"
    COMMAND lmcli route "${large_tree_config}" --save "${large_before}" --routing)
set_tests_properties("${test}" PROPERTIES FIXTURES_SETUP lm_py_before_large_tree)
add_step_check_from("large river trees" "${large_tree_config}" "${large_before}"
    lm_py_before_large_tree --expect-large-tree --expect-deposits --expect-lake-river)
set(deposited "${lm_py_tmp}/deposited.lmsnap")
set(test "python: a run of check-64 with deposition")
add_test(NAME "${test}"
    COMMAND lmcli run "${deposit_config}" --from "${before}" --years 20000 --save "${deposited}")
set_tests_properties("${test}" PROPERTIES
    FIXTURES_REQUIRED lm_py_before
    FIXTURES_SETUP lm_py_deposited)
add_step_check_from("g = 1.0 on sediment" "${deposit_config}" "${deposited}" lm_py_deposited
    --expect-deposits --expect-sediment-cut --expect-lake-river --expect-delta)
write_check_variant(n 0.5 deposit_half_config "${deposit_config}")
add_step_check_from("g = 1.0 on sediment, n = 0.5" "${deposit_half_config}" "${deposited}"
    lm_py_deposited --expect-deposits --expect-sediment-cut)
# Two materials (S33): sediment three times as erodible as rock, with its own g,
# from the ground of the deposition run, which has cells under no, part and full
# cover. At n = 1 and 2; then sediment the harder, with the larger g.
write_check_variant(k_sediment 3.0e-5 soft_config "${deposit_config}")
write_check_variant(g_sediment 0.25 two_config "${soft_config}")
add_step_check_from("two materials" "${two_config}" "${deposited}" lm_py_deposited
    --expect-full-cover --expect-part-cover --expect-sediment-cut --expect-deposits
    --expect-cover-split --expect-split-deposit)
write_check_variant(n 2.0 two_square_config "${two_config}")
write_check_variant(n 0.5 two_half_config "${two_config}")
add_step_check_from("two materials, n = 0.5" "${two_half_config}" "${deposited}"
    lm_py_deposited --expect-cover-split --expect-split-deposit)
add_step_check_from("two materials, n = 2" "${two_square_config}" "${deposited}"
    lm_py_deposited --expect-full-cover --expect-part-cover --expect-sediment-cut
    --expect-cover-split --expect-split-deposit)
write_check_variant(k_sediment 3.0e-6 hard_config "${deposit_config}")
write_check_variant(g_sediment 2.0 harder_config "${hard_config}")
add_step_check_from("harder sediment" "${harder_config}" "${deposited}" lm_py_deposited
    --expect-full-cover --expect-part-cover --expect-deposits --expect-cover-split
    --expect-split-deposit)
# Rock layers (S34): the two materials again on ground with layers, made at
# Generate, from a run long enough that uplift has moved their offsets. At n = 1
# and 2.
write_check_variant(hard_fraction 0.5 layered_config "${two_config}")
write_check_variant(n 2.0 layered_square_config "${layered_config}")
set(layered_before "${lm_py_tmp}/before-layered.lmsnap")
set(test "python: routing snapshot of check-64 with rock layers")
add_test(NAME "${test}"
    COMMAND lmcli route "${layered_config}" --save "${layered_before}" --routing)
set_tests_properties("${test}" PROPERTIES FIXTURES_SETUP lm_py_layered_before)
set(layered "${lm_py_tmp}/layered.lmsnap")
set(test "python: a run of check-64 with rock layers")
add_test(NAME "${test}"
    COMMAND lmcli run "${layered_config}" --from "${layered_before}" --years 20000
        --save "${layered}")
set_tests_properties("${test}" PROPERTIES
    FIXTURES_REQUIRED lm_py_layered_before
    FIXTURES_SETUP lm_py_layered)
add_step_check_from("rock layers" "${layered_config}" "${layered}" lm_py_layered
    --expect-hard-rock --expect-soft-rock --expect-hard-rock-part-cover
    --expect-cover-split --expect-split-into-harder)
add_step_check_from("rock layers, n = 2" "${layered_square_config}" "${layered}" lm_py_layered
    --expect-hard-rock --expect-soft-rock --expect-cover-split --expect-split-into-harder
    --expect-split-twice)
# Layers of 0.5 m, so that one step cuts through several, from hard rock into soft
# and back (THE SPLIT, sim/erosion.hpp). At n = 1 and 0.5.
write_check_variant(layer_thickness_m 0.5 thin_config "${layered_config}")
write_check_variant(n 0.5 thin_half_config "${thin_config}")
set(thin "${lm_py_tmp}/before-thin.lmsnap")
set(test "python: routing snapshot of check-64 with thin rock layers")
add_test(NAME "${test}" COMMAND lmcli route "${thin_config}" --save "${thin}" --routing)
set_tests_properties("${test}" PROPERTIES FIXTURES_SETUP lm_py_thin)
add_step_check_from("thin rock layers" "${thin_config}" "${thin}" lm_py_thin
    --expect-split-into-harder --expect-split-into-softer --expect-split-twice)
add_step_check_from("thin rock layers, n = 0.5" "${thin_half_config}" "${thin}" lm_py_thin
    --expect-split-into-harder --expect-split-into-softer)
# Landslides (S35), with slopes low enough that much fails: on the rock layers'
# ground with the two materials, then with creep too, so that debris joins its
# contacts in the lakes and at the mouths.
write_check_variant(sediment_slope 0.05 slide_a_config "${layered_config}")
write_check_variant(soft_rock_slope 0.1 slide_b_config "${slide_a_config}")
write_check_variant(hard_rock_slope 0.3 slide_config "${slide_b_config}")
add_step_check_from("landslides" "${slide_config}" "${layered}" lm_py_layered
    --expect-slides --expect-slide-hard-rock --expect-slide-lake --expect-slide-sea)
write_check_variant(diffusivity_m2_per_yr 0.5 slide_creep_config "${slide_config}")
add_step_check_from("landslides and creep" "${slide_creep_config}" "${layered_before}"
    lm_py_layered_before --expect-slides --expect-slide-sweeps --expect-slide-lake
    --expect-slide-sea)

# Rivers and hillsides on separate cells (AF1, sim/channels.hpp), from 5 cells' area
# (5 * dx * dx of check-64) up. With creep alone, at two n and in substeps; then at g = 1,
# where the step carries THE LOAD, at two n; then on the rock layers' ground with the two
# materials, and with landslides and creep, each with THE LOAD and at g = 0 without it.
set(channel_area 3204322.3335906854)
write_check_variant(channel_area_m2 ${channel_area} channel_config)
add_step_check_from("river cells" "${channel_config}" "${before}" lm_py_before
    --expect-handover-creep --expect-handover-lake --expect-handover-mouth
    --expect-river-above)
write_check_variant(n 2.0 channel_square_config "${channel_config}")
add_step_check_from("river cells, n = 2" "${channel_square_config}" "${before}" lm_py_before
    --expect-handover-creep)
write_check_variant(diffusivity_m2_per_yr 500.0 channel_creep_config "${channel_config}")
add_step_check_from("river cells, many substeps" "${channel_creep_config}" "${before}"
    lm_py_before --expect-substeps --expect-handover-creep --expect-handover-lake)
write_check_variant(channel_area_m2 ${channel_area} channel_deposit_config "${deposit_config}")
add_step_check_from("river cells, g = 1" "${channel_deposit_config}" "${deposited}"
    lm_py_deposited --expect-deposits --expect-handover-creep --expect-load
    --expect-lake-river --expect-delta)
# A sea that moves (S62, THE CURVE of core/sea_level.hpp and THE LEVEL OF A STEP of
# sim/evolution.hpp): check-64 after 10 kyr of its curve, at -75 m and falling, and after
# 20 kyr, at -60 m and rising; its water at both times, and one step from each.
write_check_variant(fall_m 120.0 sea_config)
write_check_variant(fall_m 120.0 sea_step_config "${channel_deposit_config}")
foreach(kyr 10 20)
    set(sea_moved "${lm_py_tmp}/sea-${kyr}-kyr.lmsnap")
    set(test "python: a run of check-64 with a moving sea to ${kyr} kyr")
    add_test(NAME "${test}"
        COMMAND lmcli run "${sea_config}" --years ${kyr}000 --save "${sea_moved}" --routing)
    set_tests_properties("${test}" PROPERTIES FIXTURES_SETUP "lm_py_sea_${kyr}")
    set(test "python: check_routing.py with a moving sea at ${kyr} kyr")
    add_test(NAME "${test}"
        COMMAND "${lm_python}" "${PROJECT_SOURCE_DIR}/tools/python/check_routing.py"
            --expect-moved-sea "${sea_moved}")
    set_tests_properties("${test}" PROPERTIES FIXTURES_REQUIRED "lm_py_sea_${kyr}")
    add_step_check_from("a moving sea at ${kyr} kyr" "${sea_step_config}" "${sea_moved}"
        "lm_py_sea_${kyr}" --expect-moved-sea --expect-lake-river --expect-delta
        --expect-delta-land)
endforeach()
# Marshes (S63a) after 20 kyr with deposition: two steps whose sea lets go so little that their
# mud runs short, on starts of their own, one with marshes up to the top and one with some in
# lakes (check-64's lie in no lake); one with THE LOAD; and one with it from a run whose sea
# moved, on low ground below 0 m.
write_check_variant(kept_share 0.5 marsh_deposit_config "${sinking_deposit_config}")
write_check_variant(channel_area_m2 ${channel_area} marsh_load_config "${marsh_deposit_config}")
add_check_run(marshes "${marsh_deposit_config}" "${sinking_before}" lm_py_before_sinking)
function(add_short_marsh_check name seed kept_share)
    write_check_variant(seed ${seed} seed_config "${marsh_deposit_config}")
    write_check_variant(kept_share ${kept_share} short_config "${seed_config}")
    set(start "${lm_py_tmp}/marshes-seed-${seed}.lmsnap")
    set(test "python: a run of check-64 with marshes, seed ${seed}")
    add_test(NAME "${test}"
        COMMAND lmcli run "${seed_config}" --years 20000 --save "${start}")
    set_tests_properties("${test}" PROPERTIES FIXTURES_SETUP "lm_py_marshes_seed_${seed}")
    add_step_check_from("${name}" "${short_config}" "${start}" "lm_py_marshes_seed_${seed}"
        --expect-marsh-short ${ARGN})
endfunction()
add_short_marsh_check("marshes short of mud" 17 0.999 --expect-marsh-top)
add_short_marsh_check("marshes short of mud in lakes" 12 0.9999 --expect-marsh-lake)
add_step_check_from("marshes, river cells" "${marsh_load_config}"
    "${lm_py_tmp}/marshes.lmsnap" lm_py_marshes --expect-load --expect-marsh-top)
write_check_variant(fall_m 120.0 marsh_sea_config "${marsh_deposit_config}")
set(marsh_sea "${lm_py_tmp}/marshes-sea.lmsnap")
set(test "python: a run of check-64 with marshes and a moving sea")
add_test(NAME "${test}"
    COMMAND lmcli run "${marsh_sea_config}" --years 20000 --save "${marsh_sea}")
set_tests_properties("${test}" PROPERTIES FIXTURES_SETUP lm_py_marshes_sea)
add_step_check_from("marshes with a moving sea" "${marsh_load_config}" "${marsh_sea}"
    lm_py_marshes_sea --expect-moved-sea --expect-marsh)
# What lmcli says of these worlds, and that it makes their finer ground.
function(add_sea_info_test kyr says)
    set(test "lmcli info says where the sea is at ${kyr} kyr")
    add_test(NAME "${test}" COMMAND lmcli info "${lm_py_tmp}/sea-${kyr}-kyr.lmsnap")
    set_tests_properties("${test}" PROPERTIES
        FIXTURES_REQUIRED "lm_py_sea_${kyr}" PASS_REGULAR_EXPRESSION "${says}")
endfunction()
add_sea_info_test(10 "-75 m, falling for 6000 yr more")
add_sea_info_test(20 "-60 m, rising for 4000 yr more")
set(test "lmcli tile makes a tile of a world whose sea moves")
add_test(NAME "${test}"
    COMMAND lmcli tile "${sea_config}" --from "${lm_py_tmp}/sea-10-kyr.lmsnap" --level -1
        --x 0 --y 0 --out "${lm_py_tmp}/sea-tile.f64")
set_tests_properties("${test}" PROPERTIES FIXTURES_REQUIRED "lm_py_sea_10")
write_check_variant(n 2.0 channel_deposit_square_config "${channel_deposit_config}")
add_step_check_from("river cells, g = 1, n = 2" "${channel_deposit_square_config}"
    "${deposited}" lm_py_deposited --expect-load)
write_check_variant(channel_area_m2 ${channel_area} channel_layered_config
    "${layered_config}")
add_step_check_from("river cells, rock layers" "${channel_layered_config}" "${layered}"
    lm_py_layered --expect-hard-rock --expect-soft-rock --expect-cover-split
    --expect-handover-creep --expect-load)
write_check_variant(g 0.0 channel_layered_a_config "${channel_layered_config}")
write_check_variant(g_sediment 0.0 channel_layered_bare_config "${channel_layered_a_config}")
add_step_check_from("river cells, rock layers, g = 0" "${channel_layered_bare_config}"
    "${layered}" lm_py_layered --expect-hard-rock --expect-soft-rock --expect-cover-split
    --expect-handover-creep)
# A lower sediment slope than above, so that the slides still need sweeps where most of
# the debris goes to a river.
write_check_variant(sediment_slope 0.02 gentle_slide_config "${slide_creep_config}")
write_check_variant(channel_area_m2 ${channel_area} channel_slide_config
    "${gentle_slide_config}")
add_step_check_from("river cells, landslides and creep" "${channel_slide_config}"
    "${layered_before}" lm_py_layered_before --expect-slides --expect-slide-sweeps
    --expect-handover-creep --expect-handover-debris --expect-load)
write_check_variant(g 0.0 channel_slide_a_config "${channel_slide_config}")
write_check_variant(g_sediment 0.0 channel_slide_bare_config "${channel_slide_a_config}")
add_step_check_from("river cells, landslides and creep, g = 0" "${channel_slide_bare_config}"
    "${layered_before}" lm_py_layered_before --expect-slides --expect-slide-sweeps
    --expect-handover-creep --expect-handover-debris --expect-handover-lake
    --expect-handover-mouth)

# Fans in lakes (S54, FANS and LEVEL FILL of sim/lakes.hpp), in steps with THE LOAD: from
# the ground of the deposition run; with landslides and creep, so that debris fills level
# what the fans leave; in two pools that spill at one exit, whose fan in the smaller has no
# room for its rock. Then without THE LOAD, where the same slope fills lakes level.
set(lake_slope 0.001)
write_check_variant(lake_topset_slope ${lake_slope} lake_fan_config "${channel_deposit_config}")
add_step_check_from("river cells, g = 1, lake fans" "${lake_fan_config}" "${deposited}"
    lm_py_deposited --expect-load --expect-lake-fan --expect-lake-fan-land
    --expect-lake-level)
write_check_variant(lake_topset_slope ${lake_slope} lake_fan_slide_config
    "${channel_slide_config}")
add_step_check_from("river cells, landslides and creep, lake fans" "${lake_fan_slide_config}"
    "${layered_before}" lm_py_layered_before --expect-load --expect-lake-fan
    --expect-slide-lake --expect-lake-level)
set(two_pools "${lm_py_tmp}/two-pools.f64")
set(two_pools_before "${lm_py_tmp}/two-pools.lmsnap")
set(test "python: heights file of two pools with one exit")
add_test(NAME "${test}"
    COMMAND "${lm_python}" "${PROJECT_SOURCE_DIR}/tools/python/two_pools.py" "${two_pools}")
set_tests_properties("${test}" PROPERTIES FIXTURES_SETUP lm_py_two_pools_heights)
set(test "python: routing snapshot of two pools with one exit")
add_test(NAME "${test}"
    COMMAND lmcli route "${lake_fan_config}" --heights "${two_pools}"
        --save "${two_pools_before}" --routing)
set_tests_properties("${test}" PROPERTIES
    FIXTURES_REQUIRED lm_py_two_pools_heights FIXTURES_SETUP lm_py_two_pools)
add_step_check_from("two pools with one exit, lake fans" "${lake_fan_config}"
    "${two_pools_before}" lm_py_two_pools --expect-load --expect-lake-fan
    --expect-lake-fan-rest)
write_check_variant(lake_topset_slope ${lake_slope} lake_level_config "${channel_config}")
add_step_check_from("river cells, g = 0, lake fans" "${lake_level_config}" "${before}"
    lm_py_before --expect-handover-lake)

# Gravel on river beds (S55, sim/gravel.hpp), in steps with THE LOAD: from the ground of
# the deposition run, which has thick sediment, at two n and with a scale so small that
# the leak needs its logarithm with and without cover left; on the rock layers' ground with
# the two materials; through thin layers, at two n, where n = 0.5 takes so much more than
# lies on the bed that the leak needs its logarithm; with landslides, creep and fans in lakes.
set(gravel_scale 1.0)
write_check_variant(gravel_scale_m ${gravel_scale} gravel_config "${channel_deposit_config}")
add_step_check_from("gravel" "${gravel_config}" "${deposited}" lm_py_deposited
    --expect-load --expect-gravel)
write_check_variant(gravel_scale_m 0.02 gravel_small_config "${channel_deposit_config}")
add_step_check_from("gravel, small scale" "${gravel_small_config}" "${deposited}"
    lm_py_deposited --expect-gravel --expect-gravel-log --expect-gravel-log-cover)
write_check_variant(gravel_scale_m ${gravel_scale} gravel_square_config
    "${channel_deposit_square_config}")
add_step_check_from("gravel, n = 2" "${gravel_square_config}" "${deposited}" lm_py_deposited
    --expect-gravel)
write_check_variant(gravel_scale_m ${gravel_scale} gravel_layered_config
    "${channel_layered_config}")
add_step_check_from("gravel, rock layers" "${gravel_layered_config}" "${layered}" lm_py_layered
    --expect-gravel --expect-gravel-hard --expect-gravel-layers)
write_check_variant(layer_thickness_m 0.5 gravel_thin_config "${gravel_layered_config}")
add_step_check_from("gravel, thin rock layers" "${gravel_thin_config}" "${thin}" lm_py_thin
    --expect-gravel-hard --expect-gravel-layers)
write_check_variant(n 0.5 gravel_thin_half_config "${gravel_thin_config}")
add_step_check_from("gravel, thin rock layers, n = 0.5" "${gravel_thin_half_config}"
    "${thin}" lm_py_thin --expect-gravel-layers --expect-gravel-log)
write_check_variant(gravel_scale_m ${gravel_scale} gravel_slide_config
    "${lake_fan_slide_config}")
add_step_check_from("gravel, landslides and creep, lake fans" "${gravel_slide_config}"
    "${layered_before}" lm_py_layered_before --expect-gravel-hard --expect-gravel-layers
    --expect-handover-debris --expect-lake-fan)

# Valley floors (S56, sim/floors.hpp), in steps with THE LOAD. A floor shows on the ground
# only where it is wider than a cell, 800 m here, so the rates and the belt are far above
# real ones, and the widths come from a run of 20 steps with them. From the ground of the
# deposition run, with gravel, at two n; on the rock layers' ground with the two materials, at
# two n; with landslides, creep and fans in lakes; and with slower rates than the run had, so
# that floors narrow. Then a run in long steps, which only has to close its ledger.
function(write_floors_variant soft hard out base)
    write_check_variant(soft_rate_per_yr ${soft} soft_floor_config "${base}")
    write_check_variant(hard_rate_per_yr ${hard} both_floor_config "${soft_floor_config}")
    write_check_variant(belt_depths 5000.0 belt_config "${both_floor_config}")
    set(${out} "${belt_config}" PARENT_SCOPE)
endfunction()
write_floors_variant(1.0e-6 3.0e-7 floor_config "${gravel_config}")
add_check_run(floors "${floor_config}" "${deposited}" lm_py_deposited)
add_step_check_from("valley floors" "${floor_config}" "${lm_py_tmp}/floors.lmsnap"
    lm_py_floors --expect-floors --expect-floor-owners --expect-floor-closure --expect-gravel)
write_check_variant(n 2.0 floor_square_config "${floor_config}")
add_step_check_from("valley floors, n = 2" "${floor_square_config}"
    "${lm_py_tmp}/floors.lmsnap" lm_py_floors --expect-floors --expect-floor-closure)
write_floors_variant(1.0e-7 3.0e-8 slow_floor_config "${gravel_config}")
add_step_check_from("valley floors, slower rates" "${slow_floor_config}"
    "${lm_py_tmp}/floors.lmsnap" lm_py_floors --expect-floors --expect-floor-narrowing)
write_floors_variant(1.0e-6 3.0e-7 floor_layered_config "${gravel_layered_config}")
add_check_run(floors-layered "${floor_layered_config}" "${layered}" lm_py_layered)
add_step_check_from("valley floors, rock layers" "${floor_layered_config}"
    "${lm_py_tmp}/floors-layered.lmsnap" lm_py_floors-layered --expect-floors
    --expect-floor-hard --expect-gravel-hard)
write_check_variant(n 2.0 floor_layered_square_config "${floor_layered_config}")
add_step_check_from("valley floors, rock layers, n = 2" "${floor_layered_square_config}"
    "${lm_py_tmp}/floors-layered.lmsnap" lm_py_floors-layered --expect-floors
    --expect-floor-hard)
write_floors_variant(1.0e-6 3.0e-7 floor_slide_config "${gravel_slide_config}")
add_check_run(floors-slides "${floor_slide_config}" "${layered_before}" lm_py_layered_before)
add_step_check_from("valley floors, landslides and creep, lake fans" "${floor_slide_config}"
    "${lm_py_tmp}/floors-slides.lmsnap" lm_py_floors-slides --expect-floors
    --expect-floor-closure --expect-floor-hard --expect-handover-creep
    --expect-handover-debris --expect-lake-fan)
write_check_variant(dt_yr 20000.0 floor_long_config "${floor_slide_config}")
set(test "a run of check-64 with valley floors in steps of 20 000 yr")
add_test(NAME "${test}"
    COMMAND lmcli run "${floor_long_config}" --from "${layered_before}" --years 400000
        --save "${lm_py_tmp}/floors-long.lmsnap")
set_tests_properties("${test}" PROPERTIES FIXTURES_REQUIRED lm_py_layered_before)

# One step of the default itself (S64), on fewer cells of its size: every rule it has on at
# once, while the sea moves (-15 m and falling after 110 kyr). It fails if a later default
# has one of them off, or if the step no longer holds what the flags ask for. A second step
# is one while the sea rises (from -72 to -60 m after 84 kyr), where the deltas go on over
# land (S65a). The first goes on from its world, which changes no bit.
set(default_config "${PROJECT_SOURCE_DIR}/configs/default.toml")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${default_config}")
write_check_variant(width_m 25600.0 default_width_config "${default_config}")
write_check_variant(nx 256 default_nx_config "${default_width_config}")
write_check_variant(ny 256 default_small_config "${default_nx_config}")
function(add_default_step kyr start_options)
    set(ran "${lm_py_tmp}/default-${kyr}-kyr.lmsnap")
    set(after "${lm_py_tmp}/after-default-${kyr}-kyr.lmsnap")
    set(test "python: a run of the default to ${kyr} kyr")
    add_test(NAME "${test}"
        COMMAND lmcli run "${default_small_config}" ${start_options} --save "${ran}")
    set_tests_properties("${test}" PROPERTIES FIXTURES_SETUP lm_py_default_${kyr})
    if(kyr EQUAL 110)
        set_tests_properties("${test}" PROPERTIES FIXTURES_REQUIRED lm_py_default_84)
    endif()
    set(test "python: one step of the default at ${kyr} kyr")
    add_test(NAME "${test}"
        COMMAND lmcli run "${default_small_config}" --from "${ran}" --years 1000
            --save "${after}")
    set_tests_properties("${test}" PROPERTIES
        FIXTURES_REQUIRED lm_py_default_${kyr} FIXTURES_SETUP lm_py_after_default_${kyr})
    set(test "python: check_step.py on the default at ${kyr} kyr")
    add_test(NAME "${test}"
        COMMAND "${lm_python}" "${PROJECT_SOURCE_DIR}/tools/python/check_step.py"
            --expect-load --expect-moved-sea --expect-marsh --expect-hard-rock
            --expect-soft-rock --expect-slides --expect-gravel --expect-lake-fan
            --expect-handover-creep --expect-sinking-outlet ${ARGN} "${ran}" "${after}")
    set_tests_properties("${test}" PROPERTIES
        FIXTURES_REQUIRED "lm_py_default_${kyr};lm_py_after_default_${kyr}")
endfunction()
add_default_step(84 "--years;84000" --expect-delta-backfill --expect-delta-below-land)
add_default_step(110 "--from;${lm_py_tmp}/default-84-kyr.lmsnap;--years;26000" --expect-floors)

# A world driven through lmcli and its files (E1b): segments, each from the file
# before, with forcing commands, give the bytes of one run; and what
# `lmcli run --command` refuses. On the variant with the most state to carry: two
# materials, rock layers, landslides and creep; with river cells, with THE LOAD and fans in
# lakes, at g = 0 without them, with gravel on river beds too, and with valley floors. The script starts lmcli itself, so it
# gets the launcher that lmcli's own tests are given (the tsan preset; none elsewhere),
# which what it starts inherits.
set(test "python: drive_world.py on check-64")
add_test(NAME "${test}"
    COMMAND ${CMAKE_CROSSCOMPILING_EMULATOR} "${lm_python}"
        "${PROJECT_SOURCE_DIR}/tools/python/drive_world.py"
        --lmcli $<TARGET_FILE:lmcli> --config "${slide_creep_config}"
        --out "${lm_py_tmp}/drive")
set(test "python: drive_world.py on check-64 with river cells")
add_test(NAME "${test}"
    COMMAND ${CMAKE_CROSSCOMPILING_EMULATOR} "${lm_python}"
        "${PROJECT_SOURCE_DIR}/tools/python/drive_world.py"
        --lmcli $<TARGET_FILE:lmcli> --config "${lake_fan_slide_config}"
        --out "${lm_py_tmp}/drive-channels")
set(test "python: drive_world.py on check-64 with river cells, g = 0")
add_test(NAME "${test}"
    COMMAND ${CMAKE_CROSSCOMPILING_EMULATOR} "${lm_python}"
        "${PROJECT_SOURCE_DIR}/tools/python/drive_world.py"
        --lmcli $<TARGET_FILE:lmcli> --config "${channel_slide_bare_config}"
        --out "${lm_py_tmp}/drive-channels-bare")
set(test "python: drive_world.py on check-64 with gravel on river beds")
add_test(NAME "${test}"
    COMMAND ${CMAKE_CROSSCOMPILING_EMULATOR} "${lm_python}"
        "${PROJECT_SOURCE_DIR}/tools/python/drive_world.py"
        --lmcli $<TARGET_FILE:lmcli> --config "${gravel_slide_config}"
        --out "${lm_py_tmp}/drive-gravel")
set(test "python: drive_world.py on check-64 with valley floors")
add_test(NAME "${test}"
    COMMAND ${CMAKE_CROSSCOMPILING_EMULATOR} "${lm_python}"
        "${PROJECT_SOURCE_DIR}/tools/python/drive_world.py"
        --lmcli $<TARGET_FILE:lmcli> --config "${floor_slide_config}"
        --out "${lm_py_tmp}/drive-floors")

# The measures of valleys (S52), on hand-made ones that lmcli routes.
set(test "python: check_valleys.py")
add_test(NAME "${test}"
    COMMAND ${CMAKE_CROSSCOMPILING_EMULATOR} "${lm_python}"
        "${PROJECT_SOURCE_DIR}/tools/python/check_valleys.py"
        --lmcli $<TARGET_FILE:lmcli> --out "${lm_py_tmp}/valleys")

# The measures of coasts and M4f's check (S60), on hand-made coasts that lmcli routes.
set(test "python: check_coast.py")
add_test(NAME "${test}"
    COMMAND ${CMAKE_CROSSCOMPILING_EMULATOR} "${lm_python}"
        "${PROJECT_SOURCE_DIR}/tools/python/check_coast.py"
        --lmcli $<TARGET_FILE:lmcli> --out "${lm_py_tmp}/coast")

# The configs that the study scripts make from today's default, and the ledger they read.
# It starts no program.
add_test(NAME "python: check_studies.py"
    COMMAND "${lm_python}" "${PROJECT_SOURCE_DIR}/tools/python/check_studies.py")
