# Vendored stb_image_write (see THIRD_PARTY.md). Only lm_io links this.
#
# lm_sanitize but not lm_warnings: third-party code is not held to our
# -Wconversion etc., but it is still checked by ASan/UBSan in debug builds.
add_library(lm_stb STATIC stb_image_write.cpp)
target_include_directories(lm_stb SYSTEM PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_definitions(lm_stb PUBLIC STBI_WRITE_NO_STDIO)
target_link_libraries(lm_stb PRIVATE lm_sanitize)
