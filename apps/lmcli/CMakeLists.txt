# Headless tool. Links only engine libraries (core, later sim and io), never
# SDL or GL, which keeps the engine boundary enforced by the build.
add_executable(lmcli main.cpp)
target_link_libraries(lmcli PRIVATE lm_core lm_options)
