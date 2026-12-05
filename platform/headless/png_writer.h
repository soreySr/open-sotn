#pragma once
#include <string>
#include "requiem/framebuffer.h"

namespace rq {

// Writes an uncompressed (stored-deflate) RGB PNG. No zlib dependency; files
// are larger than usual but that doesn't matter for test output.
bool write_png(const std::string& path, const Framebuffer& fb, int scale = 1);

}  // namespace rq
