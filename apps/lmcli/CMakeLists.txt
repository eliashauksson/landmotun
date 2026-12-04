# Headless tool. Links only engine libraries (core, sim, io), never
# SDL or GL, which keeps the engine boundary enforced by the build.
add_executable(lmcli main.cpp report.cpp run_command.cpp)
target_link_libraries(lmcli PRIVATE lm_core lm_sim lm_io lm_options)
