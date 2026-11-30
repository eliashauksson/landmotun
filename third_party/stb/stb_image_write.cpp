// The one translation unit that compiles stb_image_write's implementation.
// Built without our warning flags (see CMakeLists.txt next to this file).
//
// STBI_WRITE_NO_STDIO is set by CMake for this file and every user of the
// header: we only use the *_to_func encoders, and lm_io writes the bytes to
// disk itself so all file errors are reported the same way.

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"
