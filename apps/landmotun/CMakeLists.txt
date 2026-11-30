# The sandbox app: SDL3 window and input, Dear ImGui controls, lm_render
# drawing. The only target that links SDL.
add_executable(landmotun main.cpp)
target_link_libraries(landmotun PRIVATE
    lm_core lm_render lm_imgui SDL3::SDL3-static lm_options)

if(LM_SANITIZE)
    # main.cpp hands this file to LeakSanitizer, so it applies however the
    # app is started.
    target_compile_definitions(landmotun PRIVATE
        LM_LSAN_SUPPRESSIONS="${PROJECT_SOURCE_DIR}/tools/lsan.supp")
endif()
