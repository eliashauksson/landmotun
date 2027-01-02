# The sandbox app: SDL3 window and input, Dear ImGui controls, lm_render
# drawing. The only target that links SDL. lm_glad: its own
# small pictures (pictures.hpp).
add_executable(landmotun
    app_window.cpp app_window.hpp bar.cpp bar.hpp
    colours.cpp colours.hpp controls.cpp controls.hpp frame_times.cpp frame_times.hpp
    flight_view.cpp flight_view.hpp forcing_panel.cpp forcing_panel.hpp
    help.cpp help.hpp main.cpp message_box.cpp message_box.hpp
    look_panel.cpp look_panel.hpp
    new_map_page.cpp new_map_page.hpp
    number_field.cpp number_field.hpp numbers.cpp numbers.hpp page.cpp page.hpp
    panels.cpp panels.hpp
    path_field.cpp path_field.hpp pictures.cpp pictures.hpp places.cpp places.hpp
    plane_choice.cpp plane_choice.hpp plane_models.hpp probe_card.cpp probe_card.hpp process_panel.cpp process_panel.hpp
    replace_world.cpp replace_world.hpp
    run_controls.cpp run_controls.hpp run_times.cpp run_times.hpp
    model_check.cpp model_check.hpp
    scene_parts.cpp scene_parts.hpp sending_check.cpp sending_check.hpp shading_check.cpp shading_check.hpp
    shading_fine_scenes.cpp
    shading_reference.cpp shading_reference.hpp
    shading_scenes.cpp shading_scenes.hpp
    smoke.cpp smoke_bar_checks.cpp smoke_checks.cpp smoke_colour_checks.cpp
    smoke_detail_checks.cpp smoke_file_checks.cpp smoke_flight_checks.cpp smoke_help_checks.cpp
    smoke_page_checks.cpp smoke_panel_checks.cpp smoke_place_checks.cpp smoke_probe_checks.cpp
    smoke_steering_checks.cpp smoke_view_checks.cpp smoke_wheel_checks.cpp smoke_worlds_checks.cpp smoke.hpp
    view_camera.cpp view_camera.hpp view_group.cpp view_group.hpp view_input.cpp view_input.hpp
    worlds_page.cpp worlds_page.hpp)
target_link_libraries(landmotun PRIVATE
    lm_core lm_sim lm_detail lm_io lm_session lm_render lm_glad lm_imgui lm_huge_pages
    SDL3::SDL3-static lm_options)

# Shaders and models are read at run time, and the default config lies under the source
# directory, so these paths work from any working directory.
target_compile_definitions(landmotun PRIVATE
    LM_SHADER_DIR="${PROJECT_SOURCE_DIR}/shaders"
    LM_MODEL_DIR="${PROJECT_SOURCE_DIR}/models"
    LM_SOURCE_DIR="${PROJECT_SOURCE_DIR}")

if(LM_SANITIZE)
    # main.cpp hands this file to LeakSanitizer, so it applies however the
    # app is started.
    target_compile_definitions(landmotun PRIVATE
        LM_LSAN_SUPPRESSIONS="${PROJECT_SOURCE_DIR}/tools/lsan.supp")
endif()
