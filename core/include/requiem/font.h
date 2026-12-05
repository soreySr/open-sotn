#pragma once
#include <string_view>
#include "requiem/framebuffer.h"

namespace rq {

// Tiny built-in 3x5 debug font (digits, A-Z, a few symbols). Lowercase is
// drawn as uppercase. Each glyph advances 4 * scale pixels.
void draw_text(Framebuffer& fb, int x, int y, std::string_view text, uint32_t color, int scale = 1);
void draw_text_shadowed(Framebuffer& fb, int x, int y, std::string_view text, uint32_t color, int scale = 1);
int text_width(std::string_view text, int scale = 1);

}  // namespace rq
