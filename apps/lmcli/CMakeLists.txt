# Headless tool. Links only engine libraries (core, sim, detail, io), never
# SDL or GL, which keeps the engine boundary enforced by the build.
add_executable(lmcli detail_command.cpp main.cpp report.cpp run_command.cpp)
target_link_libraries(lmcli PRIVATE lm_core lm_sim lm_detail lm_io lm_options)
if(TARGET lm_huge_pages)
    target_link_libraries(lmcli PRIVATE lm_huge_pages)
endif()
